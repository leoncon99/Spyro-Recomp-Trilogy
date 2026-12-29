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
 * Unlocks and the sign-in show as a card at the top right of the window, the
 * achievement's (or the game's) picture beside its title, one after another;
 * the runtime's own messages stay at the top left. The card is painted by
 * spyro_savestate_ui.cpp and drawn through the runtime's HUD hook (OpenGL,
 * which every Spyro kit uses). Everything is also written to the log file.
 */
#include "mod_plugins.h"
#include "host_overlay.h"

#include "rc_client.h"

#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>
#else
#include <dlfcn.h>
#endif

extern "C" int psx_peek_word(uint32_t addr, uint32_t *out);     // psx_memory.h
extern "C" const uint32_t *spyro_notice_paint(const char *kicker, const char *title, const char *line,
                                              const uint32_t *icon, int icon_w, int icon_h, float scale,
                                              int *out_w, int *out_h);   // spyro_savestate_ui.cpp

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
    std::function<void(const HttpResult &)> done;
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
        job.done(http_post(job.url, job.post, job.content_type));
    }
}

void queue_job(Job job) {
    Jobs &q = jobs();
    {
        std::lock_guard<std::mutex> lock(q.mutex);
        q.queue.push_back(std::move(job));
    }
    q.cv.notify_one();
}

void server_call(const rc_api_request_t *request, rc_client_server_callback_t callback, void *callback_data,
                 rc_client_t *) {
    Job job;
    job.url = request->url ? request->url : "";
    job.post = request->post_data ? request->post_data : "";
    job.content_type = request->content_type ? request->content_type : "";
    job.done = [callback, callback_data](const HttpResult &r) {
        rc_api_server_response_t response = {};
        response.body = r.body.data();
        response.body_length = r.body.size();
        response.http_status_code = r.status;
        callback(&response, callback_data);
    };
    queue_job(std::move(job));
}

/* ------------------------------------------------------------------ cards */

bool german() {
    const char *l = std::getenv("SPYRO_LANG");
    return l && std::strncmp(l, "de", 2) == 0;
}
const char *tr(const char *en, const char *de) { return german() ? de : en; }

struct Notice {
    std::string kicker, title, line, icon_url;
    std::vector<uint32_t> icon;          // ARGB, once downloaded
    int icon_w = 0, icon_h = 0;
    bool icon_done = false;               // downloaded, failed or none
};

std::mutex g_nt_mutex;                    // the queue and the icons
std::deque<std::shared_ptr<Notice>> g_nt_queue;

/* The picture comes from RetroAchievements' media server, in the worker. */
void fetch_icon(const std::shared_ptr<Notice> &n) {
    Job job;
    job.url = n->icon_url;
    job.done = [n](const HttpResult &r) {
        int w = 0, h = 0, comp = 0;
        unsigned char *rgba = nullptr;
        if (r.status == 200 && !r.body.empty())
            rgba = stbi_load_from_memory((const stbi_uc *)r.body.data(), (int)r.body.size(), &w, &h, &comp, 4);
        std::lock_guard<std::mutex> lock(g_nt_mutex);
        if (rgba && w > 0 && h > 0 && w <= 512 && h <= 512) {
            n->icon.resize((size_t)w * h);
            for (size_t i = 0; i < n->icon.size(); ++i) {
                const unsigned char *p = rgba + i * 4;
                n->icon[i] = ((uint32_t)p[3] << 24) | ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
            }
            n->icon_w = w;
            n->icon_h = h;
        } else {
            log_line("No picture from %s (HTTP %d)", n->icon_url.c_str(), r.status);
        }
        n->icon_done = true;
        if (rgba) stbi_image_free(rgba);
    };
    queue_job(std::move(job));
}

void notice(const std::string &kicker, const std::string &title, const std::string &line,
            const char *icon_url) {
    log_line("%s: %s%s%s", kicker.c_str(), title.c_str(), line.empty() ? "" : " - ", line.c_str());
    auto n = std::make_shared<Notice>();
    n->kicker = kicker;
    n->title = title;
    n->line = line;
    n->icon_url = icon_url ? icon_url : "";
    n->icon_done = n->icon_url.empty();
    {
        std::lock_guard<std::mutex> lock(g_nt_mutex);
        g_nt_queue.push_back(n);
    }
    if (!n->icon_url.empty()) fetch_icon(n);
}

/* ------------------------------------------------------------------ drawing
 * One card at a time at the top right: it slides in, stays five seconds and
 * slides out; the next waits for its picture up to two seconds. Drawn in the
 * runtime's HUD hook (render thread, OpenGL 3.3 core, window framebuffer
 * bound); every GL state it touches is put back. */
using Clock = std::chrono::steady_clock;
constexpr float kSlide = 0.25f, kHold = 5.0f, kIconWait = 2.0f;

struct Gl {
    bool tried = false, ok = false;
    GLuint prog = 0, vao = 0, vbo = 0, tex = 0;
    GLint u_screen = -1, u_alpha = -1, u_tex = -1;
} g_gl;

#define GLFN(type, name) type name = nullptr;
struct GlFns {
    GLFN(decltype(&glGetIntegerv), GetIntegerv)
    GLFN(decltype(&glIsEnabled), IsEnabled)
    GLFN(decltype(&glEnable), Enable)
    GLFN(decltype(&glDisable), Disable)
    GLFN(decltype(&glViewport), Viewport)
    GLFN(decltype(&glGenTextures), GenTextures)
    GLFN(decltype(&glBindTexture), BindTexture)
    GLFN(decltype(&glTexParameteri), TexParameteri)
    GLFN(decltype(&glTexImage2D), TexImage2D)
    GLFN(decltype(&glPixelStorei), PixelStorei)
    GLFN(decltype(&glDrawArrays), DrawArrays)
    GLFN(PFNGLACTIVETEXTUREPROC, ActiveTexture)
    GLFN(PFNGLBLENDFUNCSEPARATEPROC, BlendFuncSeparate)
    GLFN(PFNGLBLENDEQUATIONSEPARATEPROC, BlendEquationSeparate)
    GLFN(PFNGLCREATESHADERPROC, CreateShader)
    GLFN(PFNGLSHADERSOURCEPROC, ShaderSource)
    GLFN(PFNGLCOMPILESHADERPROC, CompileShader)
    GLFN(PFNGLGETSHADERIVPROC, GetShaderiv)
    GLFN(PFNGLCREATEPROGRAMPROC, CreateProgram)
    GLFN(PFNGLATTACHSHADERPROC, AttachShader)
    GLFN(PFNGLLINKPROGRAMPROC, LinkProgram)
    GLFN(PFNGLGETPROGRAMIVPROC, GetProgramiv)
    GLFN(PFNGLDELETESHADERPROC, DeleteShader)
    GLFN(PFNGLUSEPROGRAMPROC, UseProgram)
    GLFN(PFNGLGETUNIFORMLOCATIONPROC, GetUniformLocation)
    GLFN(PFNGLUNIFORM2FPROC, Uniform2f)
    GLFN(PFNGLUNIFORM1FPROC, Uniform1f)
    GLFN(PFNGLUNIFORM1IPROC, Uniform1i)
    GLFN(PFNGLGENVERTEXARRAYSPROC, GenVertexArrays)
    GLFN(PFNGLBINDVERTEXARRAYPROC, BindVertexArray)
    GLFN(PFNGLGENBUFFERSPROC, GenBuffers)
    GLFN(PFNGLBINDBUFFERPROC, BindBuffer)
    GLFN(PFNGLBUFFERDATAPROC, BufferData)
    GLFN(PFNGLVERTEXATTRIBPOINTERPROC, VertexAttribPointer)
    GLFN(PFNGLENABLEVERTEXATTRIBARRAYPROC, EnableVertexAttribArray)
} gl;
#undef GLFN

template <typename T> bool load_fn(T &fn, const char *name) {
    fn = reinterpret_cast<T>(SDL_GL_GetProcAddress(name));
    return fn != nullptr;
}

bool gl_init() {
    if (g_gl.tried) return g_gl.ok;
    g_gl.tried = true;
    bool ok = load_fn(gl.GetIntegerv, "glGetIntegerv") & load_fn(gl.IsEnabled, "glIsEnabled") &
              load_fn(gl.Enable, "glEnable") & load_fn(gl.Disable, "glDisable") &
              load_fn(gl.Viewport, "glViewport") & load_fn(gl.GenTextures, "glGenTextures") &
              load_fn(gl.BindTexture, "glBindTexture") & load_fn(gl.TexParameteri, "glTexParameteri") &
              load_fn(gl.TexImage2D, "glTexImage2D") & load_fn(gl.PixelStorei, "glPixelStorei") &
              load_fn(gl.DrawArrays, "glDrawArrays") & load_fn(gl.ActiveTexture, "glActiveTexture") &
              load_fn(gl.BlendFuncSeparate, "glBlendFuncSeparate") &
              load_fn(gl.BlendEquationSeparate, "glBlendEquationSeparate") &
              load_fn(gl.CreateShader, "glCreateShader") & load_fn(gl.ShaderSource, "glShaderSource") &
              load_fn(gl.CompileShader, "glCompileShader") & load_fn(gl.GetShaderiv, "glGetShaderiv") &
              load_fn(gl.CreateProgram, "glCreateProgram") & load_fn(gl.AttachShader, "glAttachShader") &
              load_fn(gl.LinkProgram, "glLinkProgram") & load_fn(gl.GetProgramiv, "glGetProgramiv") &
              load_fn(gl.DeleteShader, "glDeleteShader") & load_fn(gl.UseProgram, "glUseProgram") &
              load_fn(gl.GetUniformLocation, "glGetUniformLocation") & load_fn(gl.Uniform2f, "glUniform2f") &
              load_fn(gl.Uniform1f, "glUniform1f") & load_fn(gl.Uniform1i, "glUniform1i") &
              load_fn(gl.GenVertexArrays, "glGenVertexArrays") & load_fn(gl.BindVertexArray, "glBindVertexArray") &
              load_fn(gl.GenBuffers, "glGenBuffers") & load_fn(gl.BindBuffer, "glBindBuffer") &
              load_fn(gl.BufferData, "glBufferData") & load_fn(gl.VertexAttribPointer, "glVertexAttribPointer") &
              load_fn(gl.EnableVertexAttribArray, "glEnableVertexAttribArray");
    if (!ok) { log_line("OpenGL functions missing: no cards"); return false; }
    static const char *vs =
        "#version 330\n"
        "layout(location=0) in vec2 p; layout(location=1) in vec2 t; out vec2 v;\n"
        "uniform vec2 screen;\n"
        "void main(){ v=t; gl_Position=vec4(p.x/screen.x*2.0-1.0, 1.0-p.y/screen.y*2.0, 0.0, 1.0); }\n";
    static const char *fs =
        "#version 330\n"
        "in vec2 v; out vec4 o; uniform sampler2D tex; uniform float alpha;\n"
        "void main(){ vec4 c=texture(tex,v); o=vec4(c.rgb, c.a*alpha); }\n";
    auto compile = [](GLenum type, const char *src) {
        GLuint sh = gl.CreateShader(type);
        gl.ShaderSource(sh, 1, &src, nullptr);
        gl.CompileShader(sh);
        GLint okc = 0;
        gl.GetShaderiv(sh, GL_COMPILE_STATUS, &okc);
        return okc ? sh : 0u;
    };
    const GLuint v = compile(GL_VERTEX_SHADER, vs), f = compile(GL_FRAGMENT_SHADER, fs);
    if (!v || !f) { log_line("Card shader did not compile"); return false; }
    g_gl.prog = gl.CreateProgram();
    gl.AttachShader(g_gl.prog, v);
    gl.AttachShader(g_gl.prog, f);
    gl.LinkProgram(g_gl.prog);
    gl.DeleteShader(v);
    gl.DeleteShader(f);
    GLint linked = 0;
    gl.GetProgramiv(g_gl.prog, GL_LINK_STATUS, &linked);
    if (!linked) { log_line("Card shader did not link"); return false; }
    g_gl.u_screen = gl.GetUniformLocation(g_gl.prog, "screen");
    g_gl.u_alpha = gl.GetUniformLocation(g_gl.prog, "alpha");
    g_gl.u_tex = gl.GetUniformLocation(g_gl.prog, "tex");
    GLint old_vao = 0, old_vbo = 0;
    gl.GetIntegerv(GL_VERTEX_ARRAY_BINDING, &old_vao);
    gl.GetIntegerv(GL_ARRAY_BUFFER_BINDING, &old_vbo);
    gl.GenVertexArrays(1, &g_gl.vao);
    gl.GenBuffers(1, &g_gl.vbo);
    gl.BindVertexArray(g_gl.vao);
    gl.BindBuffer(GL_ARRAY_BUFFER, g_gl.vbo);
    gl.BufferData(GL_ARRAY_BUFFER, sizeof(float) * 16, nullptr, GL_DYNAMIC_DRAW);
    gl.VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void *)0);
    gl.VertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void *)(2 * sizeof(float)));
    gl.EnableVertexAttribArray(0);
    gl.EnableVertexAttribArray(1);
    gl.BindVertexArray((GLuint)old_vao);
    gl.BindBuffer(GL_ARRAY_BUFFER, (GLuint)old_vbo);
    g_gl.ok = true;
    return true;
}

/* Render-thread state of the card shown. */
std::shared_ptr<Notice> g_cur;
Clock::time_point g_cur_start, g_wait_start;
int g_tex_w = 0, g_tex_h = 0, g_painted_for_h = 0;

void hud_draw(int width, int height, void *) {
    const Clock::time_point now = Clock::now();
    if (g_cur) {
        const float t = std::chrono::duration<float>(now - g_cur_start).count();
        if (t > kSlide * 2 + kHold) g_cur.reset();
    }
    if (!g_cur) {
        std::lock_guard<std::mutex> lock(g_nt_mutex);
        if (g_nt_queue.empty()) { g_wait_start = Clock::time_point(); return; }
        if (g_wait_start == Clock::time_point()) g_wait_start = now;
        const bool waited = std::chrono::duration<float>(now - g_wait_start).count() > kIconWait;
        if (!g_nt_queue.front()->icon_done && !waited) return;
        g_cur = g_nt_queue.front();
        g_nt_queue.pop_front();
        g_wait_start = Clock::time_point();
        g_cur_start = now;
        g_painted_for_h = 0;
    }
    if (!gl_init()) return;

    GLint old_tex = 0, old_active = 0, old_unpack_align = 0, old_unpack_row = 0;
    gl.GetIntegerv(GL_ACTIVE_TEXTURE, &old_active);
    gl.ActiveTexture(GL_TEXTURE0);
    gl.GetIntegerv(GL_TEXTURE_BINDING_2D, &old_tex);
    if (!g_gl.tex) gl.GenTextures(1, &g_gl.tex);
    gl.BindTexture(GL_TEXTURE_2D, g_gl.tex);
    if (g_painted_for_h != height) {   // paint once per card (and window height)
        std::vector<uint32_t> icon;
        int iw = 0, ih = 0;
        {
            std::lock_guard<std::mutex> lock(g_nt_mutex);
            icon = g_cur->icon;
            iw = g_cur->icon_w;
            ih = g_cur->icon_h;
        }
        int w = 0, h = 0;
        const uint32_t *px = spyro_notice_paint(g_cur->kicker.c_str(), g_cur->title.c_str(), g_cur->line.c_str(),
                                                icon.empty() ? nullptr : icon.data(), iw, ih,
                                                (float)height / 1080.0f, &w, &h);
        if (!px) { g_cur.reset(); gl.BindTexture(GL_TEXTURE_2D, (GLuint)old_tex); gl.ActiveTexture((GLenum)old_active); return; }
        gl.GetIntegerv(GL_UNPACK_ALIGNMENT, &old_unpack_align);
        gl.GetIntegerv(GL_UNPACK_ROW_LENGTH, &old_unpack_row);
        gl.PixelStorei(GL_UNPACK_ALIGNMENT, 4);
        gl.PixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_BYTE, px);
        gl.PixelStorei(GL_UNPACK_ALIGNMENT, old_unpack_align);
        gl.PixelStorei(GL_UNPACK_ROW_LENGTH, old_unpack_row);
        g_tex_w = w;
        g_tex_h = h;
        g_painted_for_h = height;
    }

    /* Slide in from the right edge, out the same way. */
    const float t = std::chrono::duration<float>(now - g_cur_start).count();
    float k = 1.0f;
    if (t < kSlide) k = t / kSlide;
    else if (t > kSlide + kHold) k = 1.0f - (t - kSlide - kHold) / kSlide;
    k = k < 0.0f ? 0.0f : k > 1.0f ? 1.0f : k;
    const float ease = 1.0f - (1.0f - k) * (1.0f - k);
    const float margin = (float)height * 0.022f;
    const float x1 = (float)width - margin + (1.0f - ease) * ((float)g_tex_w + margin);
    const float x0 = x1 - (float)g_tex_w, y0 = margin, y1 = margin + (float)g_tex_h;
    const float quad[16] = {x0, y0, 0, 0, x1, y0, 1, 0, x0, y1, 0, 1, x1, y1, 1, 1};

    GLint old_prog = 0, old_vao = 0, old_vbo = 0, vp[4] = {0, 0, 0, 0};
    GLint bsrc_rgb = 0, bdst_rgb = 0, bsrc_a = 0, bdst_a = 0, beq_rgb = 0, beq_a = 0;
    gl.GetIntegerv(GL_CURRENT_PROGRAM, &old_prog);
    gl.GetIntegerv(GL_VERTEX_ARRAY_BINDING, &old_vao);
    gl.GetIntegerv(GL_ARRAY_BUFFER_BINDING, &old_vbo);
    gl.GetIntegerv(GL_VIEWPORT, vp);
    gl.GetIntegerv(GL_BLEND_SRC_RGB, &bsrc_rgb);
    gl.GetIntegerv(GL_BLEND_DST_RGB, &bdst_rgb);
    gl.GetIntegerv(GL_BLEND_SRC_ALPHA, &bsrc_a);
    gl.GetIntegerv(GL_BLEND_DST_ALPHA, &bdst_a);
    gl.GetIntegerv(GL_BLEND_EQUATION_RGB, &beq_rgb);
    gl.GetIntegerv(GL_BLEND_EQUATION_ALPHA, &beq_a);
    const GLboolean blend = gl.IsEnabled(GL_BLEND), scissor = gl.IsEnabled(GL_SCISSOR_TEST),
                    depth = gl.IsEnabled(GL_DEPTH_TEST), cull = gl.IsEnabled(GL_CULL_FACE),
                    stencil = gl.IsEnabled(GL_STENCIL_TEST);

    gl.Viewport(0, 0, width, height);
    gl.Enable(GL_BLEND);
    gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
    gl.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    gl.Disable(GL_SCISSOR_TEST);
    gl.Disable(GL_DEPTH_TEST);
    gl.Disable(GL_CULL_FACE);
    gl.Disable(GL_STENCIL_TEST);
    gl.UseProgram(g_gl.prog);
    gl.Uniform2f(g_gl.u_screen, (float)width, (float)height);
    gl.Uniform1f(g_gl.u_alpha, 1.0f);
    gl.Uniform1i(g_gl.u_tex, 0);
    gl.BindVertexArray(g_gl.vao);
    gl.BindBuffer(GL_ARRAY_BUFFER, g_gl.vbo);
    gl.BufferData(GL_ARRAY_BUFFER, sizeof quad, quad, GL_DYNAMIC_DRAW);
    gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    gl.BindBuffer(GL_ARRAY_BUFFER, (GLuint)old_vbo);
    gl.BindVertexArray((GLuint)old_vao);
    gl.UseProgram((GLuint)old_prog);
    gl.BlendEquationSeparate((GLenum)beq_rgb, (GLenum)beq_a);
    gl.BlendFuncSeparate((GLenum)bsrc_rgb, (GLenum)bdst_rgb, (GLenum)bsrc_a, (GLenum)bdst_a);
    if (!blend) gl.Disable(GL_BLEND);
    if (scissor) gl.Enable(GL_SCISSOR_TEST);
    if (depth) gl.Enable(GL_DEPTH_TEST);
    if (cull) gl.Enable(GL_CULL_FACE);
    if (stencil) gl.Enable(GL_STENCIL_TEST);
    gl.Viewport(vp[0], vp[1], vp[2], vp[3]);
    gl.BindTexture(GL_TEXTURE_2D, (GLuint)old_tex);
    gl.ActiveTexture((GLenum)old_active);
}

/* ------------------------------------------------------------------ events */
const char *why(int result, const char *error_message) {
    return error_message && *error_message ? error_message : rc_error_str(result);
}

void on_event(const rc_client_event_t *event, rc_client_t *) {
    switch (event->type) {
    case RC_CLIENT_EVENT_ACHIEVEMENT_TRIGGERED: {
        const rc_client_achievement_t *a = event->achievement;
        char kicker[96];
        std::snprintf(kicker, sizeof kicker, tr("Achievement unlocked  \xC2\xB7  %u points", "Erfolg freigeschaltet  \xC2\xB7  %u Punkte"),
                      a->points);
        notice(kicker, a->title ? a->title : "", a->description ? a->description : "", a->badge_url);
        break;
    }
    case RC_CLIENT_EVENT_GAME_COMPLETED: {
        const rc_client_game_t *game = rc_client_get_game_info(g_client);
        notice(tr("Mastered", "Gemeistert"), game && game->title ? game->title : "",
               tr("All achievements unlocked", "Alle Erfolge freigeschaltet"), game ? game->badge_url : nullptr);
        break;
    }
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
        notice("RetroAchievements", tr("Game not loaded", "Spiel nicht geladen"), why(result, error_message), nullptr);
        return;
    }
    const rc_client_game_t *game = rc_client_get_game_info(client);
    rc_client_user_game_summary_t summary = {};
    rc_client_get_user_game_summary(client, &summary);
    char line[128];
    std::snprintf(line, sizeof line, tr("%u of %u achievements unlocked", "%u von %u Erfolgen freigeschaltet"),
                  summary.num_unlocked_achievements, summary.num_core_achievements);
    notice("RetroAchievements", game && game->title ? game->title : "", line, game ? game->badge_url : nullptr);
}

void logged_in(int result, const char *error_message, rc_client_t *client, void *) {
    if (result != RC_OK) {
        notice("RetroAchievements", tr("Sign-in failed", "Anmeldung fehlgeschlagen"), why(result, error_message), nullptr);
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
}

/* The HUD hook is cleared on every activation: register again then. */
void ra_activate() { psx_host_set_hud_draw_cb(hud_draw, nullptr); }

void ra_state_loaded() {
    if (g_client) rc_client_reset(g_client);
}

}  // namespace

PSX_MOD_CONSTRUCTOR(spyro_register_retroachievements) {
    (void)psx_mod_register_vblank_plugin("spyro.retroachievements", ra_vblank);
    (void)psx_mod_register_savestate_plugin("spyro.retroachievements", ra_state_loaded);
    (void)psx_mod_register_activation_plugin("spyro.retroachievements", ra_activate);
}
