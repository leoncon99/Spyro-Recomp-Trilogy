/* spyro_savestate_ui.cpp - Spyro Recomp Trilogy look for the save-state menu
 * (F7 / Select+R1) and the rewind strip (F8 / Select+R3).
 *
 * The runtime keeps input, snapshots and saving. This file only paints the
 * pictures, in the colours and fonts of the app, at the window's own pixel
 * size. Needs the Spyro framework patches (psx_savestate_menu_set_painter,
 * psx_rewind_set_painter).
 */

#include "psx_savestate_menu.h"
#include "savestate.h"
#ifndef SPYRO_SSUI_PREVIEW
#include "host_keymap.h"
#include "gpu.h"
#include <SDL3/SDL.h>
#endif

/* Rewind strip (psx_rewind.h, framework patch level 11). */
extern "C" {
typedef const uint32_t *(*PsxRewindPainter)(int dirty, int selected, int count, int *w, int *h);
void psx_rewind_set_painter(PsxRewindPainter painter);
const uint32_t *psx_rewind_thumb(int i);
uint32_t psx_rewind_tick(int i);
}

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "imstb_truetype.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#if defined(_WIN32) && !defined(SPYRO_SSUI_PREVIEW)
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

/* ------------------------------------------------------------ palette */
/* Same names and values as the app (ui/app.css :root). */
constexpr uint32_t kTwilight = 0x160d2e;
constexpr uint32_t kDusk = 0x24174a;
constexpr uint32_t kDusk2 = 0x2f2160;
constexpr uint32_t kMist = 0xb9aee0;
constexpr uint32_t kText = 0xf4efff;
constexpr uint32_t kGold = 0xf5b82e;
constexpr uint32_t kEmber = 0xff8a4c;
constexpr uint32_t kFaint = 0x7d6fa8;
/* Button colours as in the app's hint line and the in-game menu. */
constexpr uint32_t kPadA = 0x6be38a;
constexpr uint32_t kPadB = 0xff7f8f;
constexpr uint32_t kPadX = 0x6fb6ff;
constexpr uint32_t kPsCross = 0x8fb2ff;
constexpr uint32_t kPsCircle = 0xff7f8f;
constexpr uint32_t kPsSquare = 0xf28ac6;
constexpr uint32_t kWhite = 0xffffff;

/* ------------------------------------------------------------ language */
bool german() {
    static int cached = -1;
    if (cached < 0) {
        cached = 0;
        const char *env = std::getenv("SPYRO_LANG");
        if (env && env[0]) {
            cached = std::strncmp(env, "de", 2) == 0;
        } else {
#if defined(_WIN32) && !defined(SPYRO_SSUI_PREVIEW)
            cached = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_GERMAN;
#else
            const char *l = std::getenv("LANG");
            cached = l && std::strncmp(l, "de", 2) == 0;
#endif
        }
    }
    return cached == 1;
}

const char *tr(const char *en, const char *de) { return german() ? de : en; }

/* Painting shares the glyph cache: one picture at a time (the save-state
 * menu and rewind strip on the emulation thread, the RetroAchievements card
 * on the render thread). */
std::mutex g_paint_mutex;

/* ------------------------------------------------------------ canvas */
struct Canvas {
    int w = 0, h = 0;
    std::vector<uint32_t> px;

    void blend(int x, int y, uint32_t rgb, float a) {
        if (x < 0 || y < 0 || x >= w || y >= h || a <= 0.0f) return;
        if (a > 1.0f) a = 1.0f;
        uint32_t &d = px[(size_t)y * w + x];
        const int ia = (int)(a * 256.0f + 0.5f);
        const int dr = (d >> 16) & 255, dg = (d >> 8) & 255, db = d & 255;
        const int sr = (rgb >> 16) & 255, sg = (rgb >> 8) & 255, sb = rgb & 255;
        const int r = dr + (((sr - dr) * ia) >> 8);
        const int g = dg + (((sg - dg) * ia) >> 8);
        const int b = db + (((sb - db) * ia) >> 8);
        d = 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
    }
};

uint32_t mix(uint32_t a, uint32_t b, float t) {
    auto ch = [&](int s) {
        const float x = (float)((a >> s) & 255), y = (float)((b >> s) & 255);
        return (uint32_t)(x + (y - x) * t + 0.5f) << s;
    };
    return ch(16) | ch(8) | ch(0);
}

/* Signed distance to a rounded box (negative inside). */
float rbox_sdf(float px, float py, float x, float y, float w, float h, float r) {
    const float cx = x + w * 0.5f, cy = y + h * 0.5f;
    const float qx = std::fabs(px - cx) - (w * 0.5f - r);
    const float qy = std::fabs(py - cy) - (h * 0.5f - r);
    const float ox = std::max(qx, 0.0f), oy = std::max(qy, 0.0f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - r;
}

float cover(float d) { return std::clamp(0.5f - d, 0.0f, 1.0f); }

void fill_rrect(Canvas &c, float x, float y, float w, float h, float r, uint32_t rgb,
                float alpha = 1.0f) {
    r = std::min(r, std::min(w, h) * 0.5f);
    const int x0 = std::max(0, (int)std::floor(x) - 1), x1 = std::min(c.w, (int)std::ceil(x + w) + 1);
    const int y0 = std::max(0, (int)std::floor(y) - 1), y1 = std::min(c.h, (int)std::ceil(y + h) + 1);
    for (int j = y0; j < y1; j++)
        for (int i = x0; i < x1; i++) {
            const float a = cover(rbox_sdf(i + 0.5f, j + 0.5f, x, y, w, h, r));
            if (a > 0.0f) c.blend(i, j, rgb, a * alpha);
        }
}

void stroke_rrect(Canvas &c, float x, float y, float w, float h, float r, float t, uint32_t rgb,
                  float alpha = 1.0f) {
    r = std::min(r, std::min(w, h) * 0.5f);
    const int x0 = std::max(0, (int)std::floor(x) - 1), x1 = std::min(c.w, (int)std::ceil(x + w) + 1);
    const int y0 = std::max(0, (int)std::floor(y) - 1), y1 = std::min(c.h, (int)std::ceil(y + h) + 1);
    for (int j = y0; j < y1; j++)
        for (int i = x0; i < x1; i++) {
            const float d = rbox_sdf(i + 0.5f, j + 0.5f, x, y, w, h, r);
            const float a = cover(d) - cover(d + t);
            if (a > 0.0f) c.blend(i, j, rgb, a * alpha);
        }
}

/* Soft glow around a rounded box. */
void glow_rrect(Canvas &c, float x, float y, float w, float h, float r, float spread, uint32_t rgb,
                float alpha) {
    const int x0 = std::max(0, (int)(x - spread)), x1 = std::min(c.w, (int)(x + w + spread) + 1);
    const int y0 = std::max(0, (int)(y - spread)), y1 = std::min(c.h, (int)(y + h + spread) + 1);
    for (int j = y0; j < y1; j++)
        for (int i = x0; i < x1; i++) {
            const float d = rbox_sdf(i + 0.5f, j + 0.5f, x, y, w, h, r);
            if (d <= 0.0f || d >= spread) continue;
            const float t = 1.0f - d / spread;
            c.blend(i, j, rgb, alpha * t * t);
        }
}

void fill_circle(Canvas &c, float cx, float cy, float r, uint32_t rgb, float alpha = 1.0f) {
    fill_rrect(c, cx - r, cy - r, 2 * r, 2 * r, r, rgb, alpha);
}

void stroke_circle(Canvas &c, float cx, float cy, float r, float t, uint32_t rgb) {
    stroke_rrect(c, cx - r, cy - r, 2 * r, 2 * r, r, t, rgb);
}

void line(Canvas &c, float ax, float ay, float bx, float by, float t, uint32_t rgb) {
    const int x0 = std::max(0, (int)(std::min(ax, bx) - t - 1));
    const int x1 = std::min(c.w, (int)(std::max(ax, bx) + t + 2));
    const int y0 = std::max(0, (int)(std::min(ay, by) - t - 1));
    const int y1 = std::min(c.h, (int)(std::max(ay, by) + t + 2));
    const float dx = bx - ax, dy = by - ay, len2 = dx * dx + dy * dy;
    for (int j = y0; j < y1; j++)
        for (int i = x0; i < x1; i++) {
            const float px = i + 0.5f - ax, py = j + 0.5f - ay;
            float k = len2 > 0 ? (px * dx + py * dy) / len2 : 0.0f;
            k = std::clamp(k, 0.0f, 1.0f);
            const float ex = px - dx * k, ey = py - dy * k;
            const float d = std::sqrt(ex * ex + ey * ey) - t * 0.5f;
            const float a = cover(d);
            if (a > 0.0f) c.blend(i, j, rgb, a);
        }
}

void fill_triangle(Canvas &c, float ax, float ay, float bx, float by, float cx, float cy,
                   uint32_t rgb) {
    const int x0 = std::max(0, (int)std::min({ax, bx, cx}) - 1);
    const int x1 = std::min(c.w, (int)std::max({ax, bx, cx}) + 2);
    const int y0 = std::max(0, (int)std::min({ay, by, cy}) - 1);
    const int y1 = std::min(c.h, (int)std::max({ay, by, cy}) + 2);
    auto edge = [](float x0, float y0, float x1, float y1, float px, float py) {
        const float ex = x1 - x0, ey = y1 - y0, l = std::sqrt(ex * ex + ey * ey);
        return ((px - x0) * ey - (py - y0) * ex) / (l > 0 ? l : 1);
    };
    const float sign = edge(ax, ay, bx, by, cx, cy) > 0 ? 1.0f : -1.0f;
    for (int j = y0; j < y1; j++)
        for (int i = x0; i < x1; i++) {
            const float px = i + 0.5f, py = j + 0.5f;
            const float d = -std::min({sign * edge(ax, ay, bx, by, px, py),
                                       sign * edge(bx, by, cx, cy, px, py),
                                       sign * edge(cx, cy, ax, ay, px, py)});
            const float a = cover(d);
            if (a > 0.0f) c.blend(i, j, rgb, a);
        }
}

/* ------------------------------------------------------------ fonts */
struct Font {
    std::vector<unsigned char> data;
    stbtt_fontinfo info{};
    bool ok = false;
};

struct Glyph {
    int w = 0, h = 0, xoff = 0, yoff = 0;
    std::vector<unsigned char> bits;
};

std::string g_asset_dir;
Font g_display, g_body, g_bold;
std::unordered_map<uint64_t, Glyph> g_glyphs;

void load_font(Font &f, const char *file) {
    const std::string path = g_asset_dir + file;
    FILE *fp = std::fopen(path.c_str(), "rb");
    if (!fp) return;
    std::fseek(fp, 0, SEEK_END);
    const long n = std::ftell(fp);
    std::fseek(fp, 0, SEEK_SET);
    if (n > 0) {
        f.data.resize((size_t)n);
        if (std::fread(f.data.data(), 1, (size_t)n, fp) == (size_t)n)
            f.ok = stbtt_InitFont(&f.info, f.data.data(), stbtt_GetFontOffsetForIndex(f.data.data(), 0)) != 0;
    }
    std::fclose(fp);
}

bool g_fonts_tried = false;

void load_fonts() {
    if (g_fonts_tried) return;
    g_fonts_tried = true;
#ifndef SPYRO_SSUI_PREVIEW
    if (g_asset_dir.empty())  /* normally set by spyro_savestate_ui_install */
        if (const char *base = SDL_GetBasePath()) g_asset_dir = std::string(base) + "assets/spyro/";
#else
    if (const char *base = std::getenv("SSUI_ASSETS")) g_asset_dir = base;
#endif
    load_font(g_display, "SpyroMenu-Display.ttf");
    load_font(g_body, "SpyroMenu-Regular.ttf");
    load_font(g_bold, "SpyroMenu-Bold.ttf");
    if (g_display.ok && g_body.ok && g_bold.ok)
        std::fprintf(stdout, "spyro: save-state menu in the app's style\n");
    else
        std::fprintf(stdout, "spyro: save-state menu fonts missing in %s, built-in look\n",
                     g_asset_dir.c_str());
    std::fflush(stdout);
}

uint32_t next_cp(const char *&s) {
    const unsigned char c = (unsigned char)*s++;
    if (c < 0x80) return c;
    int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
    uint32_t cp = c & (0x3F >> extra);
    while (extra-- > 0 && (*s & 0xC0) == 0x80) cp = (cp << 6) | (*s++ & 0x3F);
    return cp;
}

const Glyph &glyph(Font &f, float px, uint32_t cp) {
    const uint64_t key = ((uint64_t)(uintptr_t)&f << 40) ^ ((uint64_t)(px * 4.0f) << 21) ^ cp;
    auto it = g_glyphs.find(key);
    if (it != g_glyphs.end()) return it->second;
    Glyph g;
    const float sc = stbtt_ScaleForPixelHeight(&f.info, px);
    int x0, y0, x1, y1;
    stbtt_GetCodepointBitmapBox(&f.info, (int)cp, sc, sc, &x0, &y0, &x1, &y1);
    g.w = x1 - x0;
    g.h = y1 - y0;
    g.xoff = x0;
    g.yoff = y0;
    if (g.w > 0 && g.h > 0) {
        g.bits.resize((size_t)g.w * g.h);
        stbtt_MakeCodepointBitmap(&f.info, g.bits.data(), g.w, g.h, g.w, sc, sc, (int)cp);
    }
    return g_glyphs.emplace(key, std::move(g)).first->second;
}

float text_width(Font &f, float px, const char *s) {
    if (!f.ok) return 0.0f;
    const float sc = stbtt_ScaleForPixelHeight(&f.info, px);
    float w = 0;
    uint32_t prev = 0;
    while (*s) {
        const uint32_t cp = next_cp(s);
        if (prev) w += sc * stbtt_GetCodepointKernAdvance(&f.info, (int)prev, (int)cp);
        int adv, lsb;
        stbtt_GetCodepointHMetrics(&f.info, (int)cp, &adv, &lsb);
        w += sc * adv;
        prev = cp;
    }
    return w;
}

/* Draws at a baseline; returns the pen position after the text. */
float draw_text(Canvas &c, Font &f, float px, float x, float baseline, const char *s, uint32_t rgb,
                float alpha = 1.0f) {
    if (!f.ok) return x;
    const float sc = stbtt_ScaleForPixelHeight(&f.info, px);
    uint32_t prev = 0;
    while (*s) {
        const uint32_t cp = next_cp(s);
        if (prev) x += sc * stbtt_GetCodepointKernAdvance(&f.info, (int)prev, (int)cp);
        const Glyph &g = glyph(f, px, cp);
        const int gx = (int)std::lround(x) + g.xoff, gy = (int)std::lround(baseline) + g.yoff;
        for (int j = 0; j < g.h; j++)
            for (int i = 0; i < g.w; i++) {
                const unsigned char v = g.bits[(size_t)j * g.w + i];
                if (v) c.blend(gx + i, gy + j, rgb, alpha * (float)v / 255.0f);
            }
        int adv, lsb;
        stbtt_GetCodepointHMetrics(&f.info, (int)cp, &adv, &lsb);
        x += sc * adv;
        prev = cp;
    }
    return x;
}

/* ------------------------------------------------------------ slots */
struct Slot {
    bool used = false;
    bool thumb = false;
    int disc = 0;
    int64_t mtime = 0;
    std::vector<uint32_t> px = std::vector<uint32_t>(SAVESTATE_THUMB_W * SAVESTATE_THUMB_H);
};
Slot g_slots[SAVESTATE_SLOTS];

void refresh_slots() {
    for (int i = 0; i < SAVESTATE_SLOTS; i++) {
        Slot &s = g_slots[i];
        s.used = savestate_slot_mtime(i, &s.mtime) != 0;
        s.thumb = s.used &&
                  savestate_read_thumb(i, s.px.data(), SAVESTATE_THUMB_W, SAVESTATE_THUMB_H) != 0;
        s.disc = s.used ? savestate_slot_disc(i) : 0;
    }
}

std::string format_time(int64_t t64) {
    const time_t t = (time_t)t64;
    struct tm tmv;
#ifdef _WIN32
    localtime_s(&tmv, &t);
#else
    localtime_r(&t, &tmv);
#endif
    char buf[64];
    if (german()) {
        std::strftime(buf, sizeof(buf), "%d.%m.%Y, %H:%M", &tmv);
    } else {
        static const char *mon[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                    "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
        std::snprintf(buf, sizeof(buf), "%d %s %d, %02d:%02d", tmv.tm_mday, mon[tmv.tm_mon % 12],
                      tmv.tm_year + 1900, tmv.tm_hour, tmv.tm_min);
    }
    return buf;
}

/* Bilinear thumbnail inside a rounded box. */
void draw_thumb(Canvas &c, const uint32_t *px, float x, float y, float w, float h, float r,
                float dim = 0.0f) {
    const int x0 = std::max(0, (int)x), x1 = std::min(c.w, (int)std::ceil(x + w));
    const int y0 = std::max(0, (int)y), y1 = std::min(c.h, (int)std::ceil(y + h));
    const int tw = SAVESTATE_THUMB_W, th = SAVESTATE_THUMB_H;
    for (int j = y0; j < y1; j++)
        for (int i = x0; i < x1; i++) {
            const float a = cover(rbox_sdf(i + 0.5f, j + 0.5f, x, y, w, h, r));
            if (a <= 0.0f) continue;
            const float u = std::clamp((i + 0.5f - x) / w * tw - 0.5f, 0.0f, tw - 1.001f);
            const float v = std::clamp((j + 0.5f - y) / h * th - 0.5f, 0.0f, th - 1.001f);
            const int iu = (int)u, iv = (int)v;
            const float fu = u - iu, fv = v - iv;
            const uint32_t p00 = px[iv * tw + iu], p10 = px[iv * tw + iu + 1];
            const uint32_t p01 = px[(iv + 1) * tw + iu], p11 = px[(iv + 1) * tw + iu + 1];
            const uint32_t top = mix(p00 & 0xFFFFFF, p10 & 0xFFFFFF, fu);
            const uint32_t bot = mix(p01 & 0xFFFFFF, p11 & 0xFFFFFF, fu);
            uint32_t col = mix(top, bot, fv);
            if (dim > 0.0f) col = mix(col, kTwilight, dim);
            c.blend(i, j, col, a);
        }
}

/* ------------------------------------------------------------ button glyphs */
/* The same chips as the app's hint line and the in-game menu: round controller
 * buttons (Xbox letter, then the PlayStation symbol), a D-pad with the used
 * arms in gold, and filled key chips for the keyboard. */
enum class Pad { A, B, X, Cross, Circle, Square };

float pad_chip(Canvas &c, Pad b, float x, float cy, float h) {
    const float r = h * 0.5f, cx = x + r;
    const float t = std::max(1.5f, h * 0.085f);
    fill_circle(c, cx, cy, r, kWhite, 0.10f);
    const float k = r * 0.42f;
    auto letter = [&](const char *l, uint32_t col) {
        /* centred on the letter's ink, not its advance and a guessed cap height */
        const float fs = h * 0.56f;
        const float sc = stbtt_ScaleForPixelHeight(&g_display.info, fs);
        int x0, y0, x1, y1;
        stbtt_GetCodepointBitmapBox(&g_display.info, (unsigned char)l[0], sc, sc, &x0, &y0, &x1, &y1);
        draw_text(c, g_display, fs, cx - (x0 + x1) * 0.5f, cy - (y0 + y1) * 0.5f, l, col);
    };
    switch (b) {
    case Pad::A: letter("A", kPadA); break;
    case Pad::B: letter("B", kPadB); break;
    case Pad::X: letter("X", kPadX); break;
    case Pad::Cross:
        line(c, cx - k, cy - k, cx + k, cy + k, t, kPsCross);
        line(c, cx - k, cy + k, cx + k, cy - k, t, kPsCross);
        break;
    case Pad::Circle: stroke_circle(c, cx, cy, r * 0.45f, t, kPsCircle); break;
    case Pad::Square: stroke_rrect(c, cx - k, cy - k, 2 * k, 2 * k, h * 0.03f, t, kPsSquare); break;
    }
    return h;
}

/* D-pad with the vertical arms lit (choosing a slot is up / down). */
float dpad_chip(Canvas &c, float x, float cy, float h, bool vertical = true) {
    const float t = h / 3.0f, y = cy - h * 0.5f, r = h * 0.08f;
    fill_rrect(c, x, y + t, h, t, r, vertical ? kWhite : kGold, vertical ? 0.18f : 1.0f);
    fill_rrect(c, x + t, y, t, h, r, vertical ? kGold : kWhite, vertical ? 1.0f : 0.18f);
    fill_rrect(c, x + t, y + t, t, t, 0, kDusk);
    fill_rrect(c, x + t, y + t, t, t, 0, kWhite, 0.25f);
    return h;
}

float key_chip(Canvas &c, const char *label, float x, float cy, float h) {
    const float fs = h * 0.54f;
    const float tw = text_width(g_display, fs, label);
    const float w = std::max(h, tw + h * 0.58f);
    fill_rrect(c, x, cy - h * 0.5f, w, h, h * 0.25f, kWhite, 0.10f);
    /* vertically on the capital height (ink of "H"), like the round chips */
    const float sc = stbtt_ScaleForPixelHeight(&g_display.info, fs);
    int x0, y0, x1, y1;
    stbtt_GetCodepointBitmapBox(&g_display.info, 'H', sc, sc, &x0, &y0, &x1, &y1);
    draw_text(c, g_display, fs, x + (w - tw) * 0.5f, cy - (y0 + y1) * 0.5f, label, kText);
    return w;
}

/* An arrow key (fonts may lack arrow glyphs, so it is drawn). */
enum class Arrow { Up, Down, Left, Right };

float arrow_chip(Canvas &c, Arrow dir, float x, float cy, float h) {
    fill_rrect(c, x, cy - h * 0.5f, h, h, h * 0.25f, kWhite, 0.10f);
    const float mx = x + h * 0.5f, k = h * 0.22f;
    switch (dir) {
    case Arrow::Up: fill_triangle(c, mx, cy - k, mx + k, cy + k * 0.7f, mx - k, cy + k * 0.7f, kText); break;
    case Arrow::Down: fill_triangle(c, mx, cy + k, mx - k, cy - k * 0.7f, mx + k, cy - k * 0.7f, kText); break;
    case Arrow::Left: fill_triangle(c, mx - k, cy, mx + k * 0.7f, cy - k, mx + k * 0.7f, cy + k, kText); break;
    case Arrow::Right: fill_triangle(c, mx + k, cy, mx - k * 0.7f, cy + k, mx - k * 0.7f, cy - k, kText); break;
    }
    return h;
}

/* ------------------------------------------------------------ input device */
/* Hints follow the device used last, like the app and the in-game menu. */
#ifndef SPYRO_SSUI_PREVIEW
extern "C" int recomp_runtime_ui_last_input_pad;
#endif
int g_pad_mode = -1;

bool sample_pad_mode() {
#ifndef SPYRO_SSUI_PREVIEW
    if (g_pad_mode < 0) g_pad_mode = recomp_runtime_ui_last_input_pad ? 1 : 0;
    int nk = 0;
    const bool *keys = SDL_GetKeyboardState(&nk);
    for (int i = 0; keys && i < nk; i++)
        if (keys[i]) { g_pad_mode = 0; break; }
    int n = 0;
    if (SDL_JoystickID *ids = SDL_GetGamepads(&n)) {
        for (int i = 0; i < n; i++) {
            SDL_Gamepad *gp = SDL_GetGamepadFromID(ids[i]);
            if (!gp) continue;
            for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; b++)
                if (SDL_GetGamepadButton(gp, (SDL_GamepadButton)b)) g_pad_mode = 1;
            if (std::abs((int)SDL_GetGamepadAxis(gp, SDL_GAMEPAD_AXIS_LEFTY)) > 16000) g_pad_mode = 1;
        }
        SDL_free(ids);
    }
#else
    g_pad_mode = std::getenv("SSUI_PAD") ? 1 : 0;
#endif
    return g_pad_mode == 1;
}

/* ------------------------------------------------------------ painter */
Canvas g_canvas;
int g_last_selected = -1;
std::string g_last_unavailable;
bool g_last_pad = false;

void window_size(int *w, int *h) {
    *w = 1280;
    *h = 720;
#ifndef SPYRO_SSUI_PREVIEW
    int count = 0;
    if (SDL_Window **wins = SDL_GetWindows(&count)) {
        if (count > 0) SDL_GetWindowSizeInPixels(wins[0], w, h);
        SDL_free(wins);
    }
#else
    if (const char *s = std::getenv("SSUI_SIZE")) std::sscanf(s, "%dx%d", w, h);
#endif
    *w = std::clamp(*w, 320, 3840);
    *h = std::clamp(*h, 240, 2160);
}

void paint(int selected, const char *unavailable, bool pad) {
    /* Load waits for a second press on this slot (framework patch level 17). */
    const bool arm = psx_savestate_menu_confirm_load() == selected;
    Canvas &c = g_canvas;
    char key[32] = "F7";
#ifndef SPYRO_SSUI_PREVIEW
    host_keymap_label(HOST_KEYMAP_SAVE_STATE_MENU, key, sizeof(key));
    if (!key[0]) std::snprintf(key, sizeof(key), "F7");
#endif
    const float W = (float)c.w, H = (float)c.h;
    const float u = std::min(W / 1280.0f, H / 720.0f);
    const bool blocked = unavailable && unavailable[0];

    /* Background: twilight with a dusk glow from the top left, as in the app. */
    for (int j = 0; j < c.h; j++)
        for (int i = 0; i < c.w; i++) {
            const float dx = (i - W * 0.18f) / (W * 0.9f), dy = (j + H * 0.15f) / (H * 1.1f);
            const float g = std::clamp(1.0f - std::sqrt(dx * dx + dy * dy), 0.0f, 1.0f);
            c.px[(size_t)j * c.w + i] = 0xFF000000u | mix(kTwilight, kDusk2, g * g * 0.85f);
        }

    const float margin = 56 * u;
    const float content_w = std::min(W - 2 * margin, 1400 * u);
    const float left = (W - content_w) * 0.5f;

    /* Header. */
    const float title_px = 42 * u;
    draw_text(c, g_display, title_px, left, 86 * u, tr("Save states", "Save States"), kText);
    {
        const float h = 26 * u, cy = 74 * u, ls = 16 * u;
        const char *close = tr("Open and close", "Öffnen und schließen");
        float w;
        if (pad) {
            w = text_width(g_display, h * 0.54f, "Select") + h * 0.58f +
                std::max(h, text_width(g_display, h * 0.54f, "R1") + h * 0.58f) + 5 * u;
        } else {
            w = std::max(h, text_width(g_display, h * 0.54f, key) + h * 0.58f);
        }
        float x = left + content_w - w - text_width(g_body, ls, close) - 8 * u;
        if (pad) {
            x += key_chip(c, "Select", x, cy, h) + 5 * u;
            x += key_chip(c, "R1", x, cy, h);
        } else {
            x += key_chip(c, key, x, cy, h);
        }
        draw_text(c, g_body, ls, x + 8 * u, cy + ls * 0.36f, close, kMist);
    }

    /* Body: slot list on the left, the chosen slot large on the right. */
    const float top = 122 * u, bottom = H - 104 * u;
    const float list_w = std::min(420 * u, content_w * 0.40f);
    const float gap = 6 * u;
    const float row_h = (bottom - top - gap * (SAVESTATE_SLOTS - 1)) / SAVESTATE_SLOTS;
    const int scope = savestate_disc_scope();
    for (int i = 0; i < SAVESTATE_SLOTS; i++) {
        const Slot &s = g_slots[i];
        const float y = top + i * (row_h + gap);
        const bool sel = i == selected;
        const float r = std::min(12 * u, row_h * 0.35f);
        if (sel) {
            glow_rrect(c, left, y, list_w, row_h, r, 14 * u, kGold, 0.18f);
            fill_rrect(c, left, y, list_w, row_h, r, kDusk2);
            stroke_rrect(c, left, y, list_w, row_h, r, 2 * u, kGold);
        } else if (s.used) {
            fill_rrect(c, left, y, list_w, row_h, r, kDusk);
        } else {
            stroke_rrect(c, left, y, list_w, row_h, r, std::max(1.0f, 1.2f * u), kDusk2);
        }
        const float th = row_h - 8 * u, tw = th * 4.0f / 3.0f;
        const float tx = left + 6 * u, ty = y + 4 * u;
        if (s.thumb) draw_thumb(c, s.px.data(), tx, ty, tw, th, 6 * u);
        else fill_rrect(c, tx, ty, tw, th, 6 * u, s.used ? kDusk2 : kTwilight, s.used ? 1.0f : 0.7f);
        const float fs = std::min(19 * u, row_h * 0.50f);
        const float base = y + row_h * 0.5f + fs * 0.35f;
        char name[32];
        std::snprintf(name, sizeof(name), "Slot %d", i + 1);
        draw_text(c, g_display, fs, tx + tw + 14 * u, base, name, sel ? kGold : (s.used ? kText : kFaint));
        std::string info = s.used ? format_time(s.mtime) : tr("Empty", "Leer");
        if (s.used && s.disc >= 1 && s.disc != scope) info = "Disc " + std::to_string(s.disc) + "  " + info;
        const float ifs = std::min(15 * u, row_h * 0.42f);
        const float iw = text_width(g_body, ifs, info.c_str());
        draw_text(c, g_body, ifs, left + list_w - 14 * u - iw, base - 0.5f * u, info.c_str(),
                  s.used ? kMist : kFaint);
    }

    /* Detail card. */
    const float dx = left + list_w + 36 * u, dw = left + content_w - dx;
    const float dh = bottom - top;
    fill_rrect(c, dx, top, dw, dh, 22 * u, kDusk);
    {
        const Slot &s = g_slots[selected];
        const float pad = 26 * u;
        const float text_h = 96 * u;
        float pw = dw - 2 * pad, ph = pw * 3.0f / 4.0f;
        if (ph > dh - 2 * pad - text_h) {
            ph = dh - 2 * pad - text_h;
            pw = ph * 4.0f / 3.0f;
        }
        const float px0 = dx + (dw - pw) * 0.5f, py0 = top + pad;
        if (s.thumb) {
            draw_thumb(c, s.px.data(), px0, py0, pw, ph, 14 * u);
        } else {
            fill_rrect(c, px0, py0, pw, ph, 14 * u, kTwilight);
            const char *msg = s.used ? tr("No picture", "Kein Bild") : tr("Free slot", "Freier Slot");
            const float fs = 24 * u;
            draw_text(c, g_display, fs, px0 + (pw - text_width(g_display, fs, msg)) * 0.5f,
                      py0 + ph * 0.5f - 4 * u, msg, kFaint);
            if (!s.used) {
                const char *hint = tr("Save here to keep your spot.", "Hier speichern, um die Stelle zu sichern.");
                const float hs = 16 * u;
                draw_text(c, g_body, hs, px0 + (pw - text_width(g_body, hs, hint)) * 0.5f,
                          py0 + ph * 0.5f + 24 * u, hint, kFaint);
            }
        }
        char name[32];
        std::snprintf(name, sizeof(name), "Slot %d", selected + 1);
        const float ny = py0 + ph + 48 * u;
        const float nend = draw_text(c, g_display, 32 * u, px0, ny, name, kText);
        if (s.used && s.disc >= 1 && s.disc != scope) {
            const std::string disc = "Disc " + std::to_string(s.disc);
            const float tw = text_width(g_bold, 14 * u, disc.c_str()) + 20 * u;
            fill_rrect(c, nend + 14 * u, ny - 22 * u, tw, 26 * u, 13 * u, kEmber, 0.22f);
            draw_text(c, g_bold, 14 * u, nend + 24 * u, ny - 4 * u, disc.c_str(), kEmber);
        }
        const std::string when = s.used ? tr("Saved ", "Gespeichert am ") + format_time(s.mtime)
                                        : std::string(tr("Nothing saved here yet", "Hier ist noch nichts gespeichert"));
        draw_text(c, g_body, 17 * u, px0, ny + 30 * u, when.c_str(), kMist);
        if (arm && s.used)
            draw_text(c, g_bold, 17 * u, px0, ny + 58 * u,
                      tr("Loading replaces your current progress.",
                         "Laden ersetzt deinen aktuellen Fortschritt."), kEmber);
    }

    /* Footer: what each button does, for the device used last. */
    const float fy = H - 52 * u, bs = 24 * u, ls = 16 * u, g = 5 * u;
    float x = left;
    auto label = [&](const char *text, bool dim) {
        x = draw_text(c, g_body, ls, x + 8 * u, fy + ls * 0.36f, text, dim ? kFaint : kMist) + 22 * u;
    };
    const bool no_load = blocked || !g_slots[selected].used;
    /* "Load", or the prompt for the second press, in gold */
    auto load_label = [&]() {
        if (arm && !no_load)
            x = draw_text(c, g_bold, ls, x + 8 * u, fy + ls * 0.36f,
                          tr("Press again to load", "Zum Laden nochmal drücken"), kGold) + 22 * u;
        else
            label(tr("Load", "Laden"), no_load);
    };
    if (pad) {
        x += dpad_chip(c, x, fy, bs);
        label(tr("Choose slot", "Slot wählen"), false);
        x += pad_chip(c, Pad::A, x, fy, bs) + g;
        x += pad_chip(c, Pad::Cross, x, fy, bs);
        load_label();
        x += pad_chip(c, Pad::X, x, fy, bs) + g;
        x += pad_chip(c, Pad::Square, x, fy, bs);
        label(tr("Save", "Speichern"), blocked);
        x += pad_chip(c, Pad::B, x, fy, bs) + g;
        x += pad_chip(c, Pad::Circle, x, fy, bs);
        label(tr("Back", "Zurück"), false);
    } else {
        x += arrow_chip(c, Arrow::Up, x, fy, bs) + g;
        x += arrow_chip(c, Arrow::Down, x, fy, bs);
        label(tr("Choose slot", "Slot wählen"), false);
        x += key_chip(c, "Enter", x, fy, bs);
        load_label();
        x += key_chip(c, "Shift", x, fy, bs);
        x = draw_text(c, g_bold, ls, x + 5 * u, fy + ls * 0.36f, "+", kMist) + 5 * u;
        x += key_chip(c, "Enter", x, fy, bs);
        label(tr("Save", "Speichern"), blocked);
        x += key_chip(c, "Esc", x, fy, bs);
        label(tr("Back", "Zurück"), false);
    }
    if (blocked) {
        std::string msg = unavailable;
        if (msg == "SAVE STATES ARE UNAVAILABLE IN THIS GAME MODE")
            msg = tr("Save states are not available in this mode.", "Save States sind in diesem Modus nicht verfügbar.");
        else if (msg == "ONLY THE NETPLAY HOST CAN SAVE OR LOAD")
            msg = tr("Only the netplay host can save or load.", "Nur der Netplay-Host kann speichern oder laden.");
        const float mw = text_width(g_bold, ls, msg.c_str());
        draw_text(c, g_bold, ls, left + content_w - mw, fy + ls * 0.36f, msg.c_str(), kGold);
    }
}

extern "C" const uint32_t *spyro_savestate_painter(int dirty, int selected, const char *unavailable,
                                                   int *out_w, int *out_h) {
    std::lock_guard<std::mutex> lock(g_paint_mutex);
    load_fonts();
    if (!g_display.ok || !g_body.ok || !g_bold.ok) return nullptr; /* built-in picture */
    if (selected < 0 || selected >= SAVESTATE_SLOTS) selected = 0;
    int w, h;
    window_size(&w, &h);
    const std::string reason = unavailable ? unavailable : "";
    const bool resized = w != g_canvas.w || h != g_canvas.h;
    const bool pad = sample_pad_mode();
    if (dirty || resized || g_canvas.px.empty() || selected != g_last_selected ||
        reason != g_last_unavailable || pad != g_last_pad) {
        if (resized) {
            g_canvas.w = w;
            g_canvas.h = h;
            g_canvas.px.assign((size_t)w * h, 0xFF000000u);
            g_glyphs.clear();
        }
        if (dirty || g_last_selected < 0) refresh_slots();
        paint(selected, unavailable, pad);
        g_last_pad = pad;
        g_last_selected = selected;
        g_last_unavailable = reason;
    }
    *out_w = g_canvas.w;
    *out_h = g_canvas.h;
    return g_canvas.px.data();
}

/* ------------------------------------------------------------ rewind strip */
Canvas g_rw_canvas;
int g_rw_last_sel = -1, g_rw_last_count = -1;
bool g_rw_last_pad = false;

bool pal_timing() {
#ifndef SPYRO_SSUI_PREVIEW
    GpuDisplayInfo di{};
    gpu_get_display_info(&di);
    return di.screen_height > 256;
#else
    return std::getenv("SSUI_PAL") != nullptr;
#endif
}

void paint_rewind(int selected, int count, bool pad) {
    Canvas &c = g_rw_canvas;
    const float W = (float)c.w, H = (float)c.h;
    int win_w, win_h;
    window_size(&win_w, &win_h);
    const float u = std::min(W / 1280.0f, (float)win_h / 720.0f);

    for (int j = 0; j < c.h; j++) {
        const uint32_t row = 0xFF000000u | mix(kDusk, kTwilight, (float)j / H);
        for (int i = 0; i < c.w; i++) c.px[(size_t)j * c.w + i] = row;
    }
    for (int j = 0; j < std::max(1, (int)(2 * u)); j++)
        for (int i = 0; i < c.w; i++) c.blend(i, j, kDusk2, 1.0f);

    const float margin = 56 * u;
    const float content_w = std::min(W - 2 * margin, 1400 * u);
    const float left = (W - content_w) * 0.5f;

    /* Header: title, how far back the chosen moment is, open / close key. */
    const float hy = 46 * u;
    float tx = draw_text(c, g_display, 28 * u, left, hy, tr("Rewind", "Zurückspulen"), kText);
    if (count > 0) {
        const uint32_t last = psx_rewind_tick(count - 1), here = psx_rewind_tick(selected);
        const float secs = (float)(last - here) / (pal_timing() ? 50.0f : 59.94f);
        char back[64];
        if (selected == count - 1) std::snprintf(back, sizeof(back), "%s", tr("Latest moment", "Neuester Moment"));
        else if (german()) std::snprintf(back, sizeof(back), "%.1f s zurück", secs);
        else std::snprintf(back, sizeof(back), "%.1f s back", secs);
        if (german()) for (char *p = back; *p; ++p) if (*p == '.') *p = ',';
        tx = draw_text(c, g_body, 17 * u, tx + 18 * u, hy - 1 * u, back, kGold);
        char pos[48];
        std::snprintf(pos, sizeof(pos), german() ? "%d von %d" : "%d of %d", selected + 1, count);
        draw_text(c, g_body, 15 * u, tx + 14 * u, hy - 1 * u, pos, kFaint);
    }
    {
        const float h = 26 * u, cy = hy - 9 * u, ls = 16 * u;
        char key[32] = "F8";
#ifndef SPYRO_SSUI_PREVIEW
        host_keymap_label(HOST_KEYMAP_REWIND, key, sizeof(key));
        if (!key[0]) std::snprintf(key, sizeof(key), "F8");
#endif
        const char *close = tr("Open and close", "Öffnen und schließen");
        auto chip_w = [&](const char *l) { return std::max(h, text_width(g_display, h * 0.54f, l) + h * 0.58f); };
        const float w = pad ? chip_w("Select") + chip_w("R3") + 5 * u : chip_w(key);
        float x = left + content_w - w - text_width(g_body, ls, close) - 8 * u;
        if (pad) {
            x += key_chip(c, "Select", x, cy, h) + 5 * u;
            x += key_chip(c, "R3", x, cy, h);
        } else {
            x += key_chip(c, key, x, cy, h);
        }
        draw_text(c, g_body, ls, x + 8 * u, cy + ls * 0.36f, close, kMist);
    }

    /* Film strip: the chosen moment large in the middle, the others beside it. */
    const float fy = H - 34 * u;
    const float top = hy + 22 * u, bottom = fy - 26 * u;
    if (count <= 0) {
        const char *msg = tr("Nothing recorded yet. Play on for a moment.",
                             "Noch nichts aufgezeichnet. Spiel kurz weiter.");
        const float fs = 18 * u;
        draw_text(c, g_body, fs, (W - text_width(g_body, fs, msg)) * 0.5f, (top + bottom) * 0.5f, msg, kFaint);
    } else {
        const float sel_h = bottom - top, sel_w = sel_h * 4.0f / 3.0f;
        const float th = sel_h * 0.78f, tw = th * 4.0f / 3.0f, gap = 14 * u;
        const float cx = W * 0.5f, cy = (top + bottom) * 0.5f;
        for (int i = 0; i < count; i++) {
            const int d = i - selected;
            float x;
            if (d == 0) x = cx - sel_w * 0.5f;
            else if (d < 0) x = cx - sel_w * 0.5f + d * (tw + gap);
            else x = cx + sel_w * 0.5f + gap + (d - 1) * (tw + gap);
            const float w = d == 0 ? sel_w : tw, h = d == 0 ? sel_h : th;
            if (x + w < 0 || x > W) continue;
            const uint32_t *px = psx_rewind_thumb(i);
            if (!px) continue;
            const float y = cy - h * 0.5f, r = (d == 0 ? 12 : 8) * u;
            if (d == 0) glow_rrect(c, x, y, w, h, r, 16 * u, kGold, 0.22f);
            draw_thumb(c, px, x, y, w, h, r, d == 0 ? 0.0f : 0.45f);
            if (d == 0) stroke_rrect(c, x, y, w, h, r, 2.5f * u, kGold);
        }
        /* Soft fade towards the screen edges. */
        const float fade = 160 * u;
        for (int i = 0; i < (int)fade && i < c.w / 2; i++) {
            const float a = 1.0f - (float)i / fade;
            for (int j = (int)top - 2; j < (int)bottom + 2 && j < c.h; j++) {
                if (j < 0) continue;
                const uint32_t bg = mix(kDusk, kTwilight, (float)j / H);
                c.blend(i, j, bg, a * a);
                c.blend(c.w - 1 - i, j, bg, a * a);
            }
        }
    }

    /* Footer: what each button does, for the device used last. */
    const float bs = 24 * u, ls = 16 * u, g = 5 * u;
    float x = left;
    auto label = [&](const char *text, bool dim) {
        x = draw_text(c, g_body, ls, x + 8 * u, fy + ls * 0.36f, text, dim ? kFaint : kMist) + 22 * u;
    };
    if (pad) {
        x += dpad_chip(c, x, fy, bs, false);
        label(tr("Choose moment", "Moment wählen"), count <= 0);
        x += pad_chip(c, Pad::A, x, fy, bs) + g;
        x += pad_chip(c, Pad::Cross, x, fy, bs);
        label(tr("Load", "Laden"), count <= 0);
        x += pad_chip(c, Pad::B, x, fy, bs) + g;
        x += pad_chip(c, Pad::Circle, x, fy, bs);
        label(tr("Close", "Schließen"), false);
    } else {
        x += arrow_chip(c, Arrow::Left, x, fy, bs) + g;
        x += arrow_chip(c, Arrow::Right, x, fy, bs);
        label(tr("Choose moment", "Moment wählen"), count <= 0);
        x += key_chip(c, "Enter", x, fy, bs);
        label(tr("Load", "Laden"), count <= 0);
        x += key_chip(c, "Esc", x, fy, bs);
        label(tr("Close", "Schließen"), false);
    }
}

extern "C" const uint32_t *spyro_rewind_painter(int dirty, int selected, int count, int *out_w,
                                                int *out_h) {
    std::lock_guard<std::mutex> lock(g_paint_mutex);
    load_fonts();
    if (!g_display.ok || !g_body.ok || !g_bold.ok) return nullptr; /* built-in strip */
    if (count < 0) count = 0;
    if (selected < 0 || selected >= count) selected = count > 0 ? count - 1 : 0;
    int ww, wh;
    window_size(&ww, &wh);
    const int w = ww, h = std::max(140, (int)std::lround(wh * 0.34f));
    const bool pad = sample_pad_mode();
    const bool resized = w != g_rw_canvas.w || h != g_rw_canvas.h;
    if (dirty || resized || g_rw_canvas.px.empty() || selected != g_rw_last_sel ||
        count != g_rw_last_count || pad != g_rw_last_pad) {
        if (resized) {
            g_rw_canvas.w = w;
            g_rw_canvas.h = h;
            g_rw_canvas.px.assign((size_t)w * h, 0xFF000000u);
        }
        paint_rewind(selected, count, pad);
        g_rw_last_sel = selected;
        g_rw_last_count = count;
        g_rw_last_pad = pad;
    }
    *out_w = g_rw_canvas.w;
    *out_h = g_rw_canvas.h;
    return g_rw_canvas.px.data();
}

/* ------------------------------------------------------------ notice card
 * The RetroAchievements card (spyro_ra.cpp draws it at the top right): an
 * icon, a small line above, a title and one line of text, in the app's
 * colours. The corners are transparent, so the alpha channel carries the
 * card's rounded shape. */
Canvas g_nt_canvas;

std::string ellipsize(Font &f, float px, const char *s, float max_w) {
    std::string t = s ? s : "";
    if (text_width(f, px, t.c_str()) <= max_w) return t;
    while (!t.empty()) {
        do { t.pop_back(); } while (!t.empty() && ((unsigned char)t.back() & 0xC0) == 0x80);
        while (!t.empty() && t.back() == ' ') t.pop_back();
        const std::string cand = t + "\xE2\x80\xA6";
        if (text_width(f, px, cand.c_str()) <= max_w) return cand;
    }
    return t;
}

void draw_image(Canvas &c, const uint32_t *px, int tw, int th, float x, float y, float w, float h,
                float r) {
    const int x0 = std::max(0, (int)x), x1 = std::min(c.w, (int)std::ceil(x + w));
    const int y0 = std::max(0, (int)y), y1 = std::min(c.h, (int)std::ceil(y + h));
    for (int j = y0; j < y1; j++)
        for (int i = x0; i < x1; i++) {
            const float a = cover(rbox_sdf(i + 0.5f, j + 0.5f, x, y, w, h, r));
            if (a <= 0.0f) continue;
            const float u = std::clamp((i + 0.5f - x) / w * tw - 0.5f, 0.0f, tw - 1.001f);
            const float v = std::clamp((j + 0.5f - y) / h * th - 0.5f, 0.0f, th - 1.001f);
            const int iu = (int)u, iv = (int)v;
            const int iu1 = std::min(iu + 1, tw - 1), iv1 = std::min(iv + 1, th - 1);
            const float fu = u - iu, fv = v - iv;
            const uint32_t top = mix(px[iv * tw + iu] & 0xFFFFFF, px[iv * tw + iu1] & 0xFFFFFF, fu);
            const uint32_t bot = mix(px[iv1 * tw + iu] & 0xFFFFFF, px[iv1 * tw + iu1] & 0xFFFFFF, fu);
            c.blend(i, j, mix(top, bot, fv), a);
        }
}

void paint_notice(const char *kicker, const char *title, const char *line, const uint32_t *icon,
                  int iw, int ih, float s) {
    const float W = std::round(460 * s), H = std::round((line && *line ? 104 : 86) * s);
    const float pad = 14 * s, isz = H - 2 * pad, rad = 16 * s;
    g_nt_canvas.w = (int)W;
    g_nt_canvas.h = (int)H;
    g_nt_canvas.px.assign((size_t)g_nt_canvas.w * g_nt_canvas.h, 0xFF000000u | kDusk);
    Canvas &c = g_nt_canvas;
    fill_rrect(c, 0, 0, W, H, rad, kDusk);
    stroke_rrect(c, 0.5f, 0.5f, W - 1, H - 1, rad, 1.5f * s, kDusk2);
    if (icon && iw > 0 && ih > 0) draw_image(c, icon, iw, ih, pad, pad, isz, isz, 10 * s);
    else fill_rrect(c, pad, pad, isz, isz, 10 * s, kDusk2);
    const float tx = pad + isz + 14 * s, tw = W - tx - pad;
    const float k = 15 * s, t = 23 * s, l = 16 * s;
    float y = pad + k;
    draw_text(c, g_bold, k, tx, y, ellipsize(g_bold, k, kicker, tw).c_str(), kGold);
    y += t + 6 * s;
    draw_text(c, g_display, t, tx, y, ellipsize(g_display, t, title, tw).c_str(), kText);
    if (line && *line) {
        y += l + 8 * s;
        draw_text(c, g_body, l, tx, y, ellipsize(g_body, l, line, tw).c_str(), kMist);
    }
    /* The card's shape into the alpha channel. */
    for (int j = 0; j < c.h; j++)
        for (int i = 0; i < c.w; i++) {
            const float a = cover(rbox_sdf(i + 0.5f, j + 0.5f, 0, 0, W, H, rad));
            uint32_t &d = c.px[(size_t)j * c.w + i];
            d = (d & 0xFFFFFFu) | ((uint32_t)std::lround(a * 255.0f) << 24);
        }
}

} // namespace

/* spyro_ra.cpp: the RetroAchievements card, at scale s (1 = 1080 lines). The
 * pixels stay valid until the next call. Null when the fonts are missing. */
extern "C" const uint32_t *spyro_notice_paint(const char *kicker, const char *title, const char *line,
                                              const uint32_t *icon, int icon_w, int icon_h, float scale,
                                              int *out_w, int *out_h) {
    std::lock_guard<std::mutex> lock(g_paint_mutex);
    load_fonts();
    if (!g_display.ok || !g_body.ok || !g_bold.ok) return nullptr;
    paint_notice(kicker, title, line, icon, icon_w, icon_h, scale < 0.5f ? 0.5f : scale);
    *out_w = g_nt_canvas.w;
    *out_h = g_nt_canvas.h;
    return g_nt_canvas.px.data();
}

#ifndef SPYRO_SSUI_PREVIEW
/* Called by spyro_menu.cpp when the in-game menu attaches (assets_dir is
 * <exe>/assets, the same place the in-game menu takes its fonts from). */
void spyro_savestate_ui_install(const char *assets_dir) {
    if (assets_dir && assets_dir[0]) {
        g_asset_dir = assets_dir;
        while (!g_asset_dir.empty() && (g_asset_dir.back() == '/' || g_asset_dir.back() == '\\'))
            g_asset_dir.pop_back();
        g_asset_dir += "/spyro/";
        if (!(g_display.ok && g_body.ok && g_bold.ok)) g_fonts_tried = false;
    }
    psx_savestate_menu_set_painter(spyro_savestate_painter);
    psx_rewind_set_painter(spyro_rewind_painter);
}

namespace {
/* Also active before (or without) the in-game menu; fonts then come from
 * <exe>/assets/spyro via SDL_GetBasePath. */
struct Install {
    Install() {
        psx_savestate_menu_set_painter(spyro_savestate_painter);
        psx_rewind_set_painter(spyro_rewind_painter);
    }
} g_install;
}  // namespace
#endif
