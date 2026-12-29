/* Spyro Recomp Trilogy - RetroAchievements (mods/preloaded/packages/
 * spyro.retroachievements).
 *
 * RetroAchievements accepts recompiled games in casual mode, with the
 * original game's achievement set unchanged and a User-Agent that names the
 * port. The sets check values at the PlayStation's RAM addresses, which the
 * recompiled game keeps, so rcheevos (MIT, kits/common/rcheevos) runs them
 * as it would in an emulator:
 *
 *   - the app signs in once and starts the game with the account name and
 *     its token (never the password) and the disc's RetroAchievements hash,
 *     known per pressing (catalog.py), in the environment:
 *     PSX_SPYRO_RA_USER, PSX_SPYRO_RA_TOKEN, PSX_SPYRO_RA_HASH,
 *     PSX_SPYRO_RA_AGENT (the User-Agent product part) and PSX_SPYRO_RA_LOG;
 *   - every VBlank runs rc_client_do_frame on the emulation thread, reading
 *     guest memory side-effect free (main RAM 0x000000-0x1FFFFF, scratchpad
 *     0x200000-0x2003FF, as rcheevos maps the PlayStation);
 *   - server calls go to one worker thread (WinHTTP on Windows, the system's
 *     libcurl on Linux, loaded at run time);
 *   - a loaded save state or rewind resets the achievement runtime, so a
 *     jump in memory cannot unlock anything by itself.
 *
 * Unlocks and the sign-in show as on-screen messages and are written to the
 * log file.
 */
#include "mod_plugins.h"

#include "rc_client.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <thread>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#else
#include <dlfcn.h>
#endif

extern "C" int psx_peek_word(uint32_t addr, uint32_t *out);     // psx_memory.h
extern "C" void host_osd_push(const char *msg, int duration_ms);  // host_osd.h

namespace {

rc_client_t *g_client = nullptr;
std::string g_user, g_token, g_hash, g_agent;
std::FILE *g_log = nullptr;
std::mutex g_log_mutex;

void log_line(const char *fmt, ...) {
    std::lock_guard<std::mutex> lock(g_log_mutex);
    if (!g_log) return;
    va_list ap;
    va_start(ap, fmt);
    std::vfprintf(g_log, fmt, ap);
    va_end(ap);
    std::fputc('\n', g_log);
    std::fflush(g_log);
}

/* ------------------------------------------------------------------ memory */

uint32_t read_memory(uint32_t address, uint8_t *buffer, uint32_t num_bytes, rc_client_t *) {
    uint32_t done = 0;
    while (done < num_bytes) {
        const uint32_t a = address + done;
        uint32_t guest;
        if (a < 0x200000u) guest = 0x80000000u | a;                      // main RAM
        else if (a < 0x200400u) guest = 0x1F800000u + (a - 0x200000u);   // scratchpad
        else break;
        uint32_t word = 0;
        if (!psx_peek_word(guest & ~3u, &word)) break;
        buffer[done] = (uint8_t)(word >> ((guest & 3u) * 8u));
        ++done;
    }
    return done;
}

/* ------------------------------------------------------------------ HTTP */

struct HttpResult {
    int status = 0;          // HTTP status, or a negative RC_API_SERVER_RESPONSE_* code
    std::string body;
};

#ifdef _WIN32
std::wstring widen(const std::string &s) {
    std::wstring w(s.size(), L'\0');
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], (int)w.size());
    w.resize(n > 0 ? (size_t)n : 0);
    return w;
}

HttpResult http_post(const std::string &url, const std::string &post, const std::string &content_type) {
    HttpResult r;
    r.status = RC_API_SERVER_RESPONSE_CLIENT_ERROR;
    const std::wstring wurl = widen(url);
    URL_COMPONENTS uc = {};
    uc.dwStructSize = sizeof uc;
    wchar_t host[256] = {}, path[2048] = {}, extra[2048] = {};
    uc.lpszHostName = host;
    uc.dwHostNameLength = 255;
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = 2047;
    uc.lpszExtraInfo = extra;          // the query string, if any
    uc.dwExtraInfoLength = 2047;
    if (!WinHttpCrackUrl(wurl.c_str(), 0, 0, &uc)) return r;
    const std::wstring target = std::wstring(path, uc.dwUrlPathLength) + std::wstring(extra, uc.dwExtraInfoLength);

    HINTERNET session = WinHttpOpen(widen(g_agent).c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return r;
    WinHttpSetTimeouts(session, 10000, 10000, 30000, 30000);
    HINTERNET conn = WinHttpConnect(session, host, uc.nPort, 0);
    HINTERNET req = conn ? WinHttpOpenRequest(conn, post.empty() ? L"GET" : L"POST", target.c_str(), nullptr,
                                              WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                              uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)
                         : nullptr;
    if (req) {
        std::wstring headers;
        if (!post.empty()) headers = L"Content-Type: " + widen(content_type.empty() ? "application/x-www-form-urlencoded" : content_type);
        BOOL ok = WinHttpSendRequest(req, headers.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : headers.c_str(),
                                     headers.empty() ? 0 : (DWORD)-1L, (LPVOID)post.data(), (DWORD)post.size(),
                                     (DWORD)post.size(), 0);
        if (ok) ok = WinHttpReceiveResponse(req, nullptr);
        if (ok) {
            DWORD code = 0, size = sizeof code;
            WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &code, &size, WINHTTP_NO_HEADER_INDEX);
            r.status = (int)code;
            for (;;) {
                DWORD avail = 0;
                if (!WinHttpQueryDataAvailable(req, &avail) || avail == 0) break;
                std::string chunk(avail, '\0');
                DWORD got = 0;
                if (!WinHttpReadData(req, &chunk[0], avail, &got) || got == 0) break;
                r.body.append(chunk.data(), got);
            }
        } else {
            r.status = RC_API_SERVER_RESPONSE_RETRYABLE_CLIENT_ERROR;
        }
        WinHttpCloseHandle(req);
    }
    if (conn) WinHttpCloseHandle(conn);
    WinHttpCloseHandle(session);
    return r;
}
#else
/* libcurl from the system (the Flatpak runtime has it), loaded at run time so
 * building needs no curl headers. Only the few calls used here. */
using CURL = void;
using curl_easy_init_t = CURL *(*)();
using curl_easy_setopt_t = int (*)(CURL *, int, ...);
using curl_easy_perform_t = int (*)(CURL *);
using curl_easy_getinfo_t = int (*)(CURL *, int, ...);
using curl_easy_cleanup_t = void (*)(CURL *);
using curl_slist_append_t = void *(*)(void *, const char *);
using curl_slist_free_all_t = void (*)(void *);
struct Curl {
    void *lib = nullptr;
    curl_easy_init_t init;
    curl_easy_setopt_t setopt;
    curl_easy_perform_t perform;
    curl_easy_getinfo_t getinfo;
    curl_easy_cleanup_t cleanup;
    curl_slist_append_t slist_append;
    curl_slist_free_all_t slist_free;
} g_curl;
enum { CURLOPT_URL = 10002, CURLOPT_POSTFIELDS = 10015, CURLOPT_POSTFIELDSIZE = 60, CURLOPT_USERAGENT = 10018,
       CURLOPT_HTTPHEADER = 10023, CURLOPT_WRITEFUNCTION = 20011, CURLOPT_WRITEDATA = 10001,
       CURLOPT_TIMEOUT = 13, CURLOPT_CONNECTTIMEOUT = 78, CURLOPT_FOLLOWLOCATION = 52, CURLOPT_NOSIGNAL = 99,
       CURLINFO_RESPONSE_CODE = 0x200002 };

bool load_curl() {
    if (g_curl.lib) return true;
    for (const char *name : {"libcurl.so.4", "libcurl.so", "libcurl-gnutls.so.4"}) {
        g_curl.lib = dlopen(name, RTLD_NOW);
        if (g_curl.lib) break;
    }
    if (!g_curl.lib) return false;
    g_curl.init = (curl_easy_init_t)dlsym(g_curl.lib, "curl_easy_init");
    g_curl.setopt = (curl_easy_setopt_t)dlsym(g_curl.lib, "curl_easy_setopt");
    g_curl.perform = (curl_easy_perform_t)dlsym(g_curl.lib, "curl_easy_perform");
    g_curl.getinfo = (curl_easy_getinfo_t)dlsym(g_curl.lib, "curl_easy_getinfo");
    g_curl.cleanup = (curl_easy_cleanup_t)dlsym(g_curl.lib, "curl_easy_cleanup");
    g_curl.slist_append = (curl_slist_append_t)dlsym(g_curl.lib, "curl_slist_append");
    g_curl.slist_free = (curl_slist_free_all_t)dlsym(g_curl.lib, "curl_slist_free_all");
    if (!g_curl.init || !g_curl.setopt || !g_curl.perform || !g_curl.getinfo || !g_curl.cleanup ||
        !g_curl.slist_append || !g_curl.slist_free) {
        dlclose(g_curl.lib);
        g_curl.lib = nullptr;
        return false;
    }
    return true;
}

size_t curl_write(char *data, size_t size, size_t count, void *user) {
    static_cast<std::string *>(user)->append(data, size * count);
    return size * count;
}

HttpResult http_post(const std::string &url, const std::string &post, const std::string &content_type) {
    HttpResult r;
    r.status = RC_API_SERVER_RESPONSE_CLIENT_ERROR;
    if (!load_curl()) {
        log_line("libcurl not found; RetroAchievements needs it on Linux");
        return r;
    }
    CURL *c = g_curl.init();
    if (!c) return r;
    void *headers = nullptr;
    g_curl.setopt(c, CURLOPT_URL, url.c_str());
    g_curl.setopt(c, CURLOPT_USERAGENT, g_agent.c_str());
    g_curl.setopt(c, CURLOPT_NOSIGNAL, 1L);
    g_curl.setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    g_curl.setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
    g_curl.setopt(c, CURLOPT_TIMEOUT, 30L);
    if (!post.empty()) {
        headers = g_curl.slist_append(nullptr, ("Content-Type: " + (content_type.empty() ? std::string("application/x-www-form-urlencoded") : content_type)).c_str());
        g_curl.setopt(c, CURLOPT_HTTPHEADER, headers);
        g_curl.setopt(c, CURLOPT_POSTFIELDS, post.c_str());
        g_curl.setopt(c, CURLOPT_POSTFIELDSIZE, (long)post.size());
    }
    g_curl.setopt(c, CURLOPT_WRITEFUNCTION, curl_write);
    g_curl.setopt(c, CURLOPT_WRITEDATA, &r.body);
    if (g_curl.perform(c) == 0) {
        long code = 0;
        g_curl.getinfo(c, CURLINFO_RESPONSE_CODE, &code);
        r.status = (int)code;
    } else {
        r.status = RC_API_SERVER_RESPONSE_RETRYABLE_CLIENT_ERROR;
    }
    if (headers) g_curl.slist_free(headers);
    g_curl.cleanup(c);
    return r;
}
#endif

/* One worker thread runs the server calls in order. */
struct Job {
    std::string url, post, content_type;
    rc_client_server_callback_t callback;
    void *callback_data;
};
/* Never destroyed: the worker still waits on them while the game exits. */
struct Jobs {
    std::mutex mutex;
    std::condition_variable cv;
    std::deque<Job> queue;
};
Jobs &jobs() {
    static Jobs *j = new Jobs;
    return *j;
}

void worker_main() {
    for (;;) {
        Job job;
        {
            Jobs &q = jobs();
            std::unique_lock<std::mutex> lock(q.mutex);
            q.cv.wait(lock, [&q] { return !q.queue.empty(); });
            job = std::move(q.queue.front());
            q.queue.pop_front();
        }
        const HttpResult r = http_post(job.url, job.post, job.content_type);
        rc_api_server_response_t response = {};
        response.body = r.body.data();
        response.body_length = r.body.size();
        response.http_status_code = r.status;
        job.callback(&response, job.callback_data);
    }
}

void server_call(const rc_api_request_t *request, rc_client_server_callback_t callback, void *callback_data,
                 rc_client_t *) {
    Job job;
    job.url = request->url ? request->url : "";
    job.post = request->post_data ? request->post_data : "";
    job.content_type = request->content_type ? request->content_type : "";
    job.callback = callback;
    job.callback_data = callback_data;
    Jobs &q = jobs();
    {
        std::lock_guard<std::mutex> lock(q.mutex);
        q.queue.push_back(std::move(job));
    }
    q.cv.notify_one();
}

/* ------------------------------------------------------------------ events */

/* Server replies arrive on the worker thread; the on-screen messages are
 * shown from the emulation thread (the next VBlank). */
std::mutex g_osd_mutex;
std::deque<std::pair<std::string, int>> g_osd_queue;

void osd(const std::string &text, int ms) {
    log_line("%s", text.c_str());
    std::lock_guard<std::mutex> lock(g_osd_mutex);
    g_osd_queue.emplace_back(text, ms);
}

/* The screen has one message slot. The game shows its own notices right
 * after start (such as the rewind one), so ours begin a few seconds in, and
 * each waits until the one before it has gone. */
using Clock = std::chrono::steady_clock;
Clock::time_point g_osd_free;      // when the slot is ours again

void osd_flush() {
    const Clock::time_point now = Clock::now();
    if (g_osd_free == Clock::time_point()) g_osd_free = now + std::chrono::seconds(4);
    if (now < g_osd_free) return;
    std::pair<std::string, int> next;
    {
        std::lock_guard<std::mutex> lock(g_osd_mutex);
        if (g_osd_queue.empty()) return;
        next = g_osd_queue.front();
        g_osd_queue.pop_front();
    }
    host_osd_push(next.first.c_str(), next.second);
    g_osd_free = now + std::chrono::milliseconds(next.second + 300);
}

const char *why(int result, const char *error_message) {
    return error_message && *error_message ? error_message : rc_error_str(result);
}

void on_event(const rc_client_event_t *event, rc_client_t *) {
    switch (event->type) {
    case RC_CLIENT_EVENT_ACHIEVEMENT_TRIGGERED:
        osd(std::string("Achievement unlocked: ") + event->achievement->title, 5000);
        break;
    case RC_CLIENT_EVENT_GAME_COMPLETED:
        osd("All achievements of this game unlocked", 6000);
        break;
    case RC_CLIENT_EVENT_SERVER_ERROR:
        log_line("Server error (%s): %s", event->server_error->api ? event->server_error->api : "?",
                 event->server_error->error_message ? event->server_error->error_message : "");
        break;
    case RC_CLIENT_EVENT_DISCONNECTED:
        log_line("Connection lost; unlocks are kept and sent later");
        break;
    case RC_CLIENT_EVENT_RECONNECTED:
        log_line("Connected again");
        break;
    default:
        break;
    }
}

void client_log(const char *message, const rc_client_t *) { log_line("rcheevos: %s", message); }

void game_loaded(int result, const char *error_message, rc_client_t *client, void *) {
    if (result != RC_OK) {
        osd(std::string("RetroAchievements: game not loaded (") + why(result, error_message) + ")", 5000);
        return;
    }
    const rc_client_game_t *game = rc_client_get_game_info(client);
    rc_client_user_game_summary_t summary = {};
    rc_client_get_user_game_summary(client, &summary);
    char text[256];
    std::snprintf(text, sizeof text, "RetroAchievements: %s - %u of %u achievements unlocked",
                  game && game->title ? game->title : "game", summary.num_unlocked_achievements,
                  summary.num_core_achievements);
    osd(text, 5000);
}

void logged_in(int result, const char *error_message, rc_client_t *client, void *) {
    if (result != RC_OK) {
        osd(std::string("RetroAchievements: sign-in failed (") + why(result, error_message) + ")", 5000);
        return;
    }
    const rc_client_user_t *user = rc_client_get_user_info(client);
    log_line("Signed in as %s", user && user->display_name ? user->display_name : g_user.c_str());
    rc_client_begin_load_game(client, g_hash.c_str(), game_loaded, nullptr);
}

/* ------------------------------------------------------------------ plugins */

std::atomic<bool> g_started{false};

void start() {
    if (g_started.exchange(true)) return;
    const char *user = std::getenv("PSX_SPYRO_RA_USER");
    const char *token = std::getenv("PSX_SPYRO_RA_TOKEN");
    const char *hash = std::getenv("PSX_SPYRO_RA_HASH");
    const char *agent = std::getenv("PSX_SPYRO_RA_AGENT");
    const char *log = std::getenv("PSX_SPYRO_RA_LOG");
    if (log && *log) g_log = std::fopen(log, "a");
    if (!user || !*user || !token || !*token || !hash || !*hash) {
        log_line("Not signed in, or no RetroAchievements hash for this disc: achievements are off");
        return;
    }
    g_user = user;
    g_token = token;
    g_hash = hash;
    g_client = rc_client_create(read_memory, server_call);
    if (!g_client) return;
    char clause[64] = {};
    rc_client_get_user_agent_clause(g_client, clause, sizeof clause);
    g_agent = std::string(agent && *agent ? agent : "SpyroRecompTrilogy") + " " + clause;
    log_line("Starting (%s), game hash %s", g_agent.c_str(), g_hash.c_str());
    rc_client_enable_logging(g_client, RC_CLIENT_LOG_LEVEL_WARN, client_log);
    rc_client_set_event_handler(g_client, on_event);
    rc_client_set_hardcore_enabled(g_client, 0);   // recompiled games: casual only
    std::thread(worker_main).detach();
    rc_client_begin_login_with_token(g_client, g_user.c_str(), g_token.c_str(), logged_in, nullptr);
}

void ra_vblank() {
    if (!g_started.load()) start();
    if (g_client) rc_client_do_frame(g_client);
    osd_flush();
}

void ra_state_loaded() {
    if (g_client) rc_client_reset(g_client);
}

}  // namespace

PSX_MOD_CONSTRUCTOR(spyro_register_retroachievements) {
    (void)psx_mod_register_vblank_plugin("spyro.retroachievements", ra_vblank);
    (void)psx_mod_register_savestate_plugin("spyro.retroachievements", ra_state_loaded);
}
