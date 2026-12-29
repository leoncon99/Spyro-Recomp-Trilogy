/* spyro_menu.cpp -- in-game menu for the Spyro Recomp Trilogy ports.
 *
 * 1. Registers recomp-ui's full in-game menu (psxrecomp only attaches it by
 *    default for multi-disc titles).
 * 2. Leaving the game returns to Spyro Recomp Trilogy (still open behind the game),
 *    never to the framework's own launcher.
 * 3. Translates the menu. Language: SPYRO_LANG (set by Spyro Recomp Trilogy), else
 *    the system UI language, else English. Needs the Spyro framework patch
 *    that adds recomp_runtime_ui_translate.
 *
 * 4. Draws the menu in the app's style (spyro_menu_ui.cpp).
 *
 * Opens with F10 / Ctrl+L, or Select + L3 on a controller.
 */
#include "psx_menu_host.h"
#if __has_include("savestate.h")
#include "savestate.h"

extern "C" int g_psx_display_crop_rows;   // framework patch level 8 (gpu.c)
extern "C" int g_spyro_crop_user;          // spyro_crop.c
extern "C" int spyro_crop_rows(void);     // spyro_crop.c
extern "C" int psx_mod_set_option_live(const char *package_id, const char *feature_id,
                                       const char *option_id, const char *value);  // mod runtime
#define SPYRO_HAS_SAVESTATE 1
#endif

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <unordered_map>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#if defined(RECOMP_LAUNCHER) && defined(__has_include)
#if __has_include("recomp_ui_psx_menu.h")
#include "recomp_ui_psx_menu.h"
#define SPYRO_HAS_MENU 1
#endif
#endif

extern "C" const char *(*recomp_runtime_ui_translate)(const char *);
void spyro_menu_ui_install(const char *assets_dir);  // spyro_menu_ui.cpp
void spyro_savestate_ui_install(const char *assets_dir);  // spyro_savestate_ui.cpp

namespace {

/* ---------------------------------------------------------------- language */
struct Entry { const char *en; const char *de; };

/* English source text -> German. Entries whose German is nullptr only exist
 * to override the English wording (see kEnglish below). */
const Entry kGerman[] = {
    {"Game menu", "Spielmenü"},
    {"Paused", "Pausiert"},
    {"Settings", "Einstellungen"},
    {"Resume", "Weiter"},
    {"Select", "Auswählen"},
    {"Open", "Öffnen"},
    {"Change", "Ändern"},
    {"Back", "Zurück"},
    {"< Back", "< Zurück"},
    {"Navigate", "Navigieren"},
    {"D-pad / Arrows", "Steuerkreuz / Pfeiltasten"},
    {"Enter / Cross", "Enter / Kreuz"},
    {"Esc / Circle", "Esc / Kreis"},
    {"Tap a section or setting", "Bereich oder Einstellung antippen"},
    {"OPEN", "\u203A"},
    {"(not set)", "(nicht gesetzt)"},
    {"Unavailable", "Nicht verfügbar"},
    {"On", "An"},
    {"Off", "Aus"},
    {"Applied", "Übernommen"},
    {"Done", "Erledigt"},
    {"Saved", "Gespeichert"},
    {"Close", "Schließen"},
    {"Up", "Hoch"},
    {"Down", "Runter"},
    {"Press again to confirm", "Zum Bestätigen erneut drücken"},
    {"UP/DOWN SELECT  LEFT/RIGHT CHANGE  ENTER ACCEPT", "HOCH/RUNTER WÄHLEN  LINKS/RECHTS ÄNDERN  ENTER OK"},
    {"ENTER OPEN  ESC BACK", "ENTER ÖFFNEN  ESC ZURÜCK"},

    {"Display", "Anzeige"},
    {"Graphics", "Grafik"},
    {"Audio", "Ton"},
    {"System", "Spiel"},
    {"Input", "Eingabe"},
    {"Disc", "Disc"},
    {"Retro", "Retro"},
    {"Assists", "Spielhilfen"},
    {"Camera", "Kamera"},

    /* Rows shared with the app's settings (level 15): the app's wording. */
    {"Off (lowest latency)", "Aus (geringste Latenz)"},
    {"Prevents tearing. \"Off\" responds slightly faster but may tear.",
     "Verhindert Bildrisse. „Aus“ reagiert minimal schneller, kann aber reißen."},
    {"Show frame rate", "Bildrate anzeigen"},
    {"Shows the frame rate in the corner. F in the game switches it too.",
     "Zeigt die Bildrate in der Ecke. F im Spiel schaltet sie ebenfalls um."},
    {"How sharply the 3D world is rendered. Higher is sharper and needs more GPU power.",
     "Wie scharf die 3D-Welt berechnet wird. Höher = schärfer, braucht mehr Grafikleistung."},
    {"Original (1×)", "Original (1×)"},
    {"Match monitor", "Wie Monitor"},
    {"Automatic (dynamic)", "Automatisch (dynamisch)"},
    {"Widescreen (16:9)", "Breitbild (16:9)"},
    {"Shows more of the world at the sides. Applies with a quick restart.",
     "Zeigt links und rechts mehr von der Welt. Gilt nach kurzem Neustart."},
    {"Greater draw distance", "Größere Sichtweite"},
    {"Objects such as gems and enemies, and in Spyro 1 also the detailed scenery, reach further into the distance. Applies with a quick restart.",
     "Objekte wie Edelsteine und Gegner, in Spyro 1 auch die detaillierte Landschaft, reichen weiter in die Ferne. Gilt nach kurzem Neustart."},
    {"Textures", "Texturen"},
    {"\"Smooth (3D world only)\" smooths the landscape but keeps text and menus sharp. Applies with a quick restart.",
     "„Weich (nur 3D-Welt)“ glättet Landschaft, lässt Schrift und Menüs aber scharf. Gilt nach kurzem Neustart."},
    {"Original (sharp, pixelated)", "Original (scharf, pixelig)"},
    {"Smooth (3D world only)", "Weich (nur 3D-Welt)"},
    {"Smooth (everything)", "Weich (alles)"},
    {"xBR (upscaled)", "xBR (hochskaliert)"},
    {"Picture scaling", "Bildskalierung"},
    {"How the picture is scaled to your screen. Sharp keeps the original hard pixel edges. Applies with a quick restart.",
     "Wie das Bild auf deinen Bildschirm skaliert wird. Scharf behält die originalen harten Pixelkanten. Gilt nach kurzem Neustart."},
    {"Sharp (original pixels)", "Scharf (originale Pixel)"},
    {"Smooths jagged edges.", "Glättet treppenartige Kanten."},
    {"The console's fine dot pattern that smooths colour gradients. Off shows true colour.",
     "Das feine Punktmuster der Konsole, das Farbverläufe glättet. Aus zeigt echte Farben."},
    {"Original (like the console)", "Original (wie die Konsole)"},
    {"Wobble fix (PGXP, experimental)", "Wackel-Korrektur (PGXP, experimentell)"},
    {"Experimental: in the Spyro games it only steadies some polygon edges. Applies with a quick restart.",
     "Experimentell: Bei den Spyro-Spielen beruhigt sie nur einen Teil der Polygonkanten. Gilt nach kurzem Neustart."},
    {"Retro screen", "Retro-Bildschirm"},
    {"Simulates how the game looked on a TV back then. Applies with a quick restart.",
     "Simuliert, wie das Spiel damals auf dem Fernseher aussah. Gilt nach kurzem Neustart."},
    {"Off (clean picture)", "Aus (klares Bild)"},
    {"CRT TV", "Röhrenfernseher"},
    {"Composite cable", "Composite-Kabel"},
    {"Trinitron", "Trinitron"},
    {"Dark lines like on old TVs. Applies with a quick restart.",
     "Dunkle Zeilen wie bei alten Fernsehern. Gilt nach kurzem Neustart."},
    {"Right-stick camera", "Kamera mit rechtem Stick"},
    {"The right stick turns the camera around Spyro, pushing it up looks down on him, R3 recentres it. Applies with a quick restart.",
     "Der rechte Stick dreht die Kamera um Spyro, nach oben schaut sie von oben auf ihn, R3 zentriert sie. Gilt nach kurzem Neustart."},
    {"Invert left/right", "Links/rechts umkehren"},
    {"Pushing right turns the camera to the left.", "Stick nach rechts dreht die Kamera nach links."},
    {"Invert up/down", "Hoch/runter umkehren"},
    {"Pulling the stick down tilts the camera instead of pushing it up.",
     "Die Kamera neigt sich mit Stick nach unten statt nach oben."},
    {"Dead zone (%)", "Totzone (%)"},
    {"How far the stick has to move before the camera turns.", "Wie weit der Stick ausschlagen muss, bevor sich die Kamera dreht."},
    {"Don't recentre while standing", "Im Stand nicht zentrieren"},
    {"While Spyro stands, the camera stays where you put it. Works with the game's camera set to Passive. Applies with a quick restart.",
     "Solange Spyro steht, bleibt die Kamera, wo du sie hingestellt hast. Wirkt mit der Kamera-Einstellung „Passiv“ im Spiel. Gilt nach kurzem Neustart."},
    {"Unlocks the game's RetroAchievements (casual mode). Sign in at the bottom of the app's library first. Applies with a quick restart.",
     "Schaltet die RetroAchievements des Spiels frei (Casual-Modus). Melde dich vorher unten in der Bibliothek der App an. Gilt nach kurzem Neustart."},
    {"Rewind", "Zurückspulen"},
    {"F8 or Select + R3 shows the last 12 seconds; pick a moment and load it. Applies with a quick restart.",
     "F8 oder Select + R3 zeigt die letzten 12 Sekunden – Moment wählen und laden. Gilt nach kurzem Neustart."},

    {"Fullscreen", "Anzeigemodus"},
    {"Choose windowed or fullscreen output.", "Randloses Vollbild wechselt am schnellsten zwischen Spiel und Desktop."},
    {"Windowed", "Fenster"},
    {"Borderless", "Vollbild (randlos)"},
    {"Exclusive", "Exklusives Vollbild"},
    {"Window scale", "Fenstergröße"},
    {"Resize the window in native-size steps.", "Fenstergröße in Vielfachen der Originalauflösung (nur im Fenster)."},
    {"View mode", "Bildformat"},
    {"Native, fixed widescreen, or live window aspect.", "Original, festes Breitbild oder wie das Fenster."},
    {"Native", "Original"},
    {"16:9 fixed", "16:9 fest"},
    {"Adaptive", "Adaptiv"},
    {"Edge HUD", "HUD am Rand"},
    {"Anchor status groups to widescreen edges.", "Anzeigen an den Breitbild-Rand verschieben."},
    {"Game dimming", "Spiel abdunkeln"},
    {"How dark the game gets behind a menu.", "Wie dunkel das Spiel hinter dem Menü wird."},
    {"Menu opacity", "Menü-Deckkraft"},
    {"How solid the menus' backgrounds are.", "Wie undurchsichtig der Menühintergrund ist."},
    {"Integer scaling", "Ganzzahlige Skalierung"},
    {"Snap output to whole native-pixel multiples.", "Bild nur in ganzen Vielfachen vergrößern."},
    {"Linear filter", "Linearer Filter"},
    {"Smooth the final game image.", "Fertiges Bild glätten."},
    {"Texture filtering", "Texturfilter"},
    {"Choose nearest or linear sampling.", "Scharf oder weich filtern."},
    {"FMV filtering", "Video-Filter"},
    {"Choose how full-motion video is scaled up.", "Wie Videosequenzen vergrößert werden."},
    {"Resolution scale", "Auflösungsfaktor"},
    {"Set the internal rendering resolution.", "Interne Berechnungsauflösung."},
    {"Enable or mute game audio output.", "Ton an- oder ausschalten."},
    {"Volume", "Lautstärke"},
    {"Set the in-game mixer volume.", "Lautstärke im Spiel."},

    {"Resume game", "Weiterspielen"},
    {"Close settings and return to the game.", "Menü schließen und weiterspielen."},
    {"State slot", "Speicherplatz"},
    {"The slot Save state and Load state use.", "Platz für Schnellspeichern und -laden."},
    {"Save state", "Schnellspeichern"},
    {"Save the current state.", "Aktuellen Spielstand sofort speichern."},
    {"Load state", "Schnellladen"},
    {"Load the current state slot.", "Spielstand aus dem gewählten Platz laden."},
    {"Pause in menu", "Pause im Menü"},
    {"Hold the game while a menu is open.", "Spiel anhalten, solange das Menü offen ist."},
    {"Reset game", "Spiel zurücksetzen"},
    {"Reset the emulated machine.", "Die Konsole zurücksetzen."},
    {"Return to launcher", "Zurück zur Bibliothek"},
    {"Close the game, open the launcher. Press twice.",
     "Spiel beenden und zurück zu Spyro Recomp Trilogy. Zweimal drücken."},
    {"Press again for the launcher", "Erneut drücken, um zur Bibliothek zurückzukehren"},
    {"Quit game", "Spiel beenden"},
    {"Close the game. Press twice.", "Spiel schließen und zurück zu Spyro Recomp Trilogy. Zweimal drücken."},
    {"Press again to quit", "Zum Beenden erneut drücken"},
    {"Restart game", "Spiel neu starten"},
    {"Reset the console: the game starts again from its boot screen. Unsaved progress is lost.",
     "Konsole neu starten: Das Spiel beginnt wieder beim Startbildschirm. Nicht gespeicherter Fortschritt geht verloren."},
    {"Press again to restart the game. Unsaved progress is lost.",
     "Erneut drücken, um neu zu starten. Nicht gespeicherter Fortschritt geht verloren."},
    {"Restart is unavailable online.", "Neustart ist online nicht möglich."},
    {"Restart is unavailable in this game mode.", "Neustart ist in diesem Modus nicht möglich."},

    {"Renderer", "Grafikausgabe"},
    {"Applies with a restart when the menu closes.", "Gilt nach einem Neustart beim Schließen des Menüs."},
    {"Software", "Software"},
    {"Render thread", "Render-Thread"},
    {"Use a second CPU thread for OpenGL; restarts when this menu closes.",
     "Zweiter CPU-Thread für OpenGL; Neustart beim Schließen des Menüs."},
    {"Present thread", "Ausgabe-Thread"},
    {"Present OpenGL frames on another thread. Requires Render thread; restarts when this menu closes.",
     "Bilder auf eigenem Thread ausgeben. Braucht den Render-Thread; Neustart beim Schließen."},
    {"VSync", "VSync"},
    {"Driver synchronization and variable-refresh presentation.", "Bildsynchronisation gegen Bildrisse."},
    {"Internal resolution", "Interne Auflösung"},
    {"Render the 3D picture at a higher scale. Higher is sharper and uses more GPU.",
     "Wie scharf die 3D-Welt berechnet wird. Höher = schärfer, braucht mehr Grafikleistung."},
    {"1x (Native)", "1× (Original)"},
    {"PGXP precision", "Wackel-Korrektur (PGXP, experimentell)"},
    {"Steadier 3D: polygons stop wobbling and textures stop warping. Applies with a quick restart.",
     "Experimentell: Bei Spyro beruhigt sie nur einen Teil der Polygonkanten. Gilt nach kurzem Neustart."},
    {"Antialiasing", "Kantenglättung"},
    {"Smooth jagged edges of the finished picture.", "Glättet treppenartige Kanten."},
    {"FXAA (high quality)", "FXAA (hohe Qualität)"},
    {"CRT filter", "Röhrenfernseher-Filter"},
    {"A period TV look (colour and scanlines). Applies with a quick restart.",
     "Bild wie auf einem alten Fernseher. Gilt nach kurzem Neustart."},
    {"Scanlines", "Scanlines"},
    {"Dark gaps between display lines, like a CRT. Uses the CRT filter.",
     "Dunkle Zeilen wie bei alten Fernsehern. Nutzt den Röhrenfilter."},
    {"Smoothing", "Glättung"},
    {"How the picture is scaled to the window: Smooth blends pixels, Sharp keeps hard edges.",
     "Wie das Bild ans Fenster angepasst wird: Weich mischt Pixel, Scharf behält harte Kanten."},
    {"Game default", "Spiel-Standard"},
    {"Smooth", "Weich"},
    {"Sharp", "Scharf"},
    {"Nearest", "Scharf"},
    {"Linear", "Linear"},
    {"Bilinear", "Bilinear"},
    {"Bicubic", "Bikubisch"},
    {"Nearest is the console's look; Bilinear softens; xBR rounds pixel-art edges.",
     "Scharf wie die Konsole; Bilinear weich; xBR rundet Pixelkanten."},
    {"Dithering", "Dithering"},
    {"Hide black borders", "Schwarze Ränder ausblenden"},
    {"Hides the thin black bars at the top and bottom and fills 4:3, like a CRT did.",
     "Blendet die schmalen schwarzen Balken oben und unten aus und füllt 4:3, wie ein Röhrenfernseher."},
    {"The console's dither pattern. Off shows true colour; Fine dithers at the internal resolution.",
     "Das Punktmuster der Konsole. Aus zeigt echte Farben; Fein rastert in hoher Auflösung."},
    {"Off (true colour)", "Aus (echte Farben)"},
    {"Console", "Wie Konsole"},
    {"Fine", "Fein"},
    {"Applies after the match", "Gilt nach dem Match"},
    {"Applies with a quick restart when you close the menu",
     "Wird beim Schließen übernommen: Das Spiel lädt kurz neu und macht genau hier weiter."},
    {"Unavailable online", "Online nicht verfügbar"},
    {"Online: the game keeps running", "Online: Das Spiel läuft weiter"},

    {"Controller 1 port", "Anschluss Controller 1"},
    {"Move controller 1 to console port 2 or back, as if the plug were moved. Some games ask for it.",
     "Controller 1 an Anschluss 2 umstecken oder zurück. Manche Spiele verlangen das."},
    {"Port 1", "Anschluss 1"},
    {"Port 2", "Anschluss 2"},
    {"Selected disc", "Gewählte Disc"},
    {"Choose a disc, then Insert disc and resume.", "Disc wählen, dann „Disc einlegen“."},
    {"Insert disc and resume", "Disc einlegen und weiter"},
    {"Change the disc while the game keeps running.", "Disc wechseln, während das Spiel läuft."},
    {"Reinsert current disc", "Disc neu einlegen"},
    {"Open and close the lid with the same disc.", "Deckel mit derselben Disc öffnen und schließen."},
    {"Disc changes are unavailable in this game mode.", "Disc-Wechsel ist in diesem Modus nicht möglich."},
    {"That disc could not be inserted.", "Die Disc konnte nicht eingelegt werden."},
};

/* English wording that differs from the framework's (launcher -> library). */
const Entry kEnglish[] = {
    {"OPEN", "\u203A"},
    {"Return to launcher", "Back to library"},
    {"Close the game, open the launcher. Press twice.", "Quit the game and return to Spyro Recomp Trilogy. Press twice."},
    {"Press again for the launcher", "Press again to return to the library"},
    {"System", "Game"},
    {"Audio", "Sound"},
    {"Fullscreen", "Display mode"},
    {"Choose windowed or fullscreen output.", "Borderless fullscreen switches fastest between game and desktop."},
    {"Borderless", "Fullscreen (borderless)"},
    {"Exclusive", "Exclusive fullscreen"},
    {"Window scale", "Window size"},
    {"Resize the window in native-size steps.", "Resize the window in native-size steps (windowed only)."},
    {"PGXP precision", "Wobble fix (PGXP, experimental)"},
    {"Steadier 3D: polygons stop wobbling and textures stop warping. Applies with a quick restart.",
     "Experimental: in Spyro it only steadies some polygon edges. Applies with a quick restart."},
    {"Applies with a quick restart when you close the menu",
     "Applies when you close the menu: the game reloads briefly and continues right here."},
    /* identity: lets a status line cut at 48 bytes be found by its start */
    {"Press again to restart the game. Unsaved progress is lost.",
     "Press again to restart the game. Unsaved progress is lost."},
    {"Press again to return to the library", "Press again to return to the library"},
    {"Close the game. Press twice.", "Quit the game and return to Spyro Recomp Trilogy. Press twice."},
};

std::unordered_map<std::string, const char *> g_table;

const char *translate(const char *s) {
    auto it = g_table.find(s);
    if (it != g_table.end()) return it->second;
    /* The menu keeps status lines in 48 bytes: match a cut-off line by its start. */
    const size_t n = std::strlen(s);
    if (n >= 40) {
        for (const auto &e : g_table)
            if (e.first.size() > n && e.first.compare(0, n, s) == 0) return e.second;
    }
    return s;
}

std::string detect_language() {
    if (const char *env = std::getenv("SPYRO_LANG"))
        if (env[0]) return std::string(env).substr(0, 2);
#if defined(_WIN32)
    const LANGID id = GetUserDefaultUILanguage();
    if (PRIMARYLANGID(id) == LANG_GERMAN) return "de";
#else
    if (const char *l = std::getenv("LANG"))
        if (std::strncmp(l, "de", 2) == 0) return "de";
#endif
    return "en";
}

void install_translator() {
    if (detect_language() == "de") {
        for (const Entry &e : kGerman) g_table[e.en] = e.de;
    } else {
        for (const Entry &e : kEnglish) g_table[e.en] = e.de;
    }
    recomp_runtime_ui_translate = translate;
}

/* ---------------------------------------------------------------- provider */
#if defined(SPYRO_HAS_MENU)
PsxMenuProvider g_provider;      // recomp-ui's provider with our attach
const PsxMenuProvider *g_inner;  // recomp-ui's original
PsxMenuHost g_host;              // the runtime's host with our exit policy
void (*g_inner_exit)(int);
int (*g_inner_session_set)(int, int);
std::atomic<bool> g_cold_restart{false};  // "Restart game": a real reset
std::atomic<bool> g_resume_busy{false};

void set_env(const char *name, const char *value) {
#if defined(_WIN32)
    _putenv_s(name, value ? value : "");
#else
    if (value) setenv(name, value, 1); else unsetenv(name);
#endif
}

/* ------------------------------------------------------ hide black borders
 * Session id 101 (framework patch level 8) is ours: the "Hide black borders"
 * row switches the spyro.crop-borders mod feature in <exe>/mods/state.toml
 * and applies it at once. Offered only where the kit ships the feature
 * (NTSC versions; spyro_crop.c reports 0 rows elsewhere). */
constexpr int kSessionCropBorders = 101;
int (*g_inner_session_get)(int, int *);
int (*g_inner_session_enabled)(int);
std::string g_exe_dir;

/* Session id 100 is ours too: "Widescreen (16:9)" switches the
 * spyro.widescreen mod feature and applies with the quick restart. Offered
 * only where the kit ships it (spyro_widescreen.c). */
constexpr int kSessionWidescreen = 100;

bool bundled(const char *pkg) {
    if (g_exe_dir.empty()) return false;
    std::FILE *f = std::fopen((g_exe_dir + "/mods/bundled/" + pkg + "/1.0.0/manifest.toml").c_str(), "rb");
    if (!f) return false;
    std::fclose(f);
    return true;
}

bool widescreen_offered() { return bundled("spyro.widescreen"); }
int g_widescreen_session = -1;   // the state this session started with

/* Session id 104: "Greater draw distance" switches the spyro.draw-distance
 * mod feature (spyro_drawdist.c), also with the quick restart. */
constexpr int kSessionDrawDistance = 104;
bool drawdist_offered() { return bundled("spyro.draw-distance"); }
int g_drawdist_session = -1;

/* Sessions 105-109: the right-stick camera (spyro_camera.c). 105 and 109
 * switch the stick-camera and hold-camera features (quick restart); 106-108
 * are the stick camera's options, saved in state.toml and applied live. */
constexpr int kSessionStickCamera = 105;
constexpr int kSessionCamInvertX = 106;
constexpr int kSessionCamInvertY = 107;
constexpr int kSessionCamDeadzone = 108;
constexpr int kSessionCamHold = 109;
constexpr const char *kCamPkg = "spyro.stick-camera";
bool camera_offered() { return bundled(kCamPkg); }
std::string read_file(const std::string &path);
/* "Don't recentre while standing" is its own feature, where the kit ships it. */
bool camhold_offered() {
    return camera_offered() &&
           read_file(g_exe_dir + "/mods/bundled/" + kCamPkg + "/1.0.0/manifest.toml").find("id = \"hold-camera\"") != std::string::npos;
}
int g_stickcam_session = -1;

/* Session 110: RetroAchievements (spyro_ra.cpp), a feature (quick restart). */
constexpr int kSessionRetroAch = 110;
constexpr const char *kRaPkg = "spyro.retroachievements";
int g_ra_session = -1;
int g_camhold_session = -1;

bool crop_offered() {
    if (g_exe_dir.empty() || spyro_crop_rows() <= 0) return false;
    std::FILE *f = std::fopen((g_exe_dir + "/mods/bundled/spyro.crop-borders/1.0.0/manifest.toml").c_str(), "rb");
    if (!f) return false;
    std::fclose(f);
    return true;
}

std::string read_file(const std::string &path) {
    std::string out;
    if (std::FILE *f = std::fopen(path.c_str(), "rb")) {
        char buf[4096];
        size_t n;
        while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
        std::fclose(f);
    }
    return out;
}

/* The [[feature]] block for one package/feature in state.toml: [begin, end). */
bool find_feature_block(const std::string &t, const char *pkg, const char *feat, size_t *begin, size_t *end) {
    const std::string want_pkg = std::string("\"") + pkg + "\"";
    const std::string want_id = std::string("id = \"") + feat + "\"";
    size_t pos = 0;
    while ((pos = t.find("[[feature]]", pos)) != std::string::npos) {
        size_t next = t.find("\n[", pos + 11);
        size_t stop = next == std::string::npos ? t.size() : next + 1;
        const std::string block = t.substr(pos, stop - pos);
        if (block.find(want_pkg) != std::string::npos && block.find(want_id) != std::string::npos) {
            *begin = pos;
            *end = stop;
            return true;
        }
        pos = stop;
    }
    return false;
}

int feature_get(const char *pkg, const char *feat) {
    const std::string t = read_file(g_exe_dir + "/mods/state.toml");
    size_t b = 0, e = 0;
    if (!find_feature_block(t, pkg, feat, &b, &e)) return 0;
    return t.substr(b, e - b).find("enabled = true") != std::string::npos ? 1 : 0;
}

bool feature_set(const char *pkg, const char *feat, int on) {
    const std::string path = g_exe_dir + "/mods/state.toml";
    std::string t = read_file(path);
    if (t.empty()) t = "format_version = 2\n";
    const std::string block = std::string("[[feature]]\npackage_id = \"") + pkg + "\"\nid = \"" + feat +
                              "\"\nenabled = " + (on ? "true" : "false") + "\n";
    size_t b = 0, e = 0;
    if (find_feature_block(t, pkg, feat, &b, &e)) {
        t.replace(b, e - b, block);
    } else {
        if (!t.empty() && t.back() != '\n') t += '\n';
        t += "\n" + block;
    }
    const std::string tmp = path + ".tmp";
    std::FILE *f = std::fopen(tmp.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(t.data(), 1, t.size(), f) == t.size();
    std::fclose(f);
    if (!ok) return false;
    std::remove(path.c_str());
    return std::rename(tmp.c_str(), path.c_str()) == 0;
}

/* One option of a feature, from its [feature.values] table in state.toml. */
std::string option_get(const char *pkg, const char *feat, const char *opt, const char *fallback) {
    const std::string t = read_file(g_exe_dir + "/mods/state.toml");
    size_t b = 0, e = 0;
    if (!find_feature_block(t, pkg, feat, &b, &e) || t.compare(e, 16, "[feature.values]") != 0) return fallback;
    size_t vend = t.find("\n[", e + 16);
    vend = vend == std::string::npos ? t.size() : vend + 1;
    const std::string values = t.substr(e, vend - e);
    const std::string key = std::string("\n") + opt + " = ";
    const size_t k = values.find(key);
    if (k == std::string::npos) return fallback;
    size_t v = k + key.size();
    size_t eol = values.find('\n', v);
    std::string val = values.substr(v, eol == std::string::npos ? std::string::npos : eol - v);
    /* The app writes state.toml with Windows line ends on Windows. */
    while (!val.empty() && (val.back() == '\r' || val.back() == ' ' || val.back() == '\t')) val.pop_back();
    if (val.size() >= 2 && val.front() == '"' && val.back() == '"') val = val.substr(1, val.size() - 2);
    return val;
}

bool option_set(const char *pkg, const char *feat, const char *opt, const std::string &val) {
    const std::string path = g_exe_dir + "/mods/state.toml";
    std::string t = read_file(path);
    size_t b = 0, e = 0;
    if (!find_feature_block(t, pkg, feat, &b, &e)) {
        if (!feature_set(pkg, feat, feature_get(pkg, feat))) return false;
        t = read_file(path);
        if (!find_feature_block(t, pkg, feat, &b, &e)) return false;
    }
    const std::string line = std::string(opt) + " = \"" + val + "\"\n";
    if (t.compare(e, 16, "[feature.values]") != 0) {
        t.insert(e, "[feature.values]\n" + line);
    } else {
        size_t vend = t.find("\n[", e + 16);
        vend = vend == std::string::npos ? t.size() : vend + 1;
        const std::string key = std::string("\n") + opt + " = ";
        const size_t k = t.find(key, e + 15);
        if (k != std::string::npos && k < vend) {
            size_t eol = t.find('\n', k + 1);
            eol = eol == std::string::npos ? t.size() : eol + 1;
            t.replace(k + 1, eol - (k + 1), line);
        } else {
            if (vend > 0 && t[vend - 1] != '\n') { t.insert(vend, "\n"); ++vend; }
            while (vend > e + 17 && t[vend - 1] == '\n' && t[vend - 2] == '\n') --vend;   // before blank lines
            t.insert(vend, line);
        }
    }
    const std::string tmp = path + ".tmp";
    std::FILE *f = std::fopen(tmp.c_str(), "wb");
    if (!f) return false;
    const bool ok = std::fwrite(t.data(), 1, t.size(), f) == t.size();
    std::fclose(f);
    if (!ok) return false;
    std::remove(path.c_str());
    return std::rename(tmp.c_str(), path.c_str()) == 0;
}

/* The stick camera's own rows only while it is switched on (the choice
 * that the next session runs; switching it on restarts the game anyway). */
bool camera_option_offered() { return camera_offered() && feature_get(kCamPkg, "stick-camera"); }

int camera_session_get(int setting, int *out) {
    switch (setting) {
    case kSessionStickCamera: *out = feature_get(kCamPkg, "stick-camera"); return 1;
    case kSessionCamHold: *out = feature_get(kCamPkg, "hold-camera"); return 1;
    case kSessionCamInvertX: *out = option_get(kCamPkg, "stick-camera", "invert_x", "false") == "true"; return 1;
    case kSessionCamInvertY: *out = option_get(kCamPkg, "stick-camera", "invert_y", "false") == "true"; return 1;
    case kSessionCamDeadzone: {
        int v = std::atoi(option_get(kCamPkg, "stick-camera", "deadzone", "25").c_str());
        if (v < 5) v = 5;
        if (v > 50) v = 50;
        *out = v;
        return 1;
    }
    }
    return 0;
}

int camera_session_set(int setting, int value) {
    if (setting == kSessionStickCamera || setting == kSessionCamHold) {
        const char *feat = setting == kSessionStickCamera ? "stick-camera" : "hold-camera";
        int &session = setting == kSessionStickCamera ? g_stickcam_session : g_camhold_session;
        if (session < 0) session = feature_get(kCamPkg, feat);
        if (!feature_set(kCamPkg, feat, value ? 1 : 0)) return 0;
        return (value ? 1 : 0) == session ? 1 : PSX_MENU_SESSION_AT_RESTART;   // quick restart
    }
    const char *opt = setting == kSessionCamInvertX ? "invert_x" : setting == kSessionCamInvertY ? "invert_y" : "deadzone";
    std::string val;
    if (setting == kSessionCamDeadzone) {
        int v = value < 5 ? 5 : value > 50 ? 50 : value;
        val = std::to_string(v - v % 5);
    } else {
        val = value ? "true" : "false";
    }
    if (!option_set(kCamPkg, "stick-camera", opt, val)) return 0;
    (void)psx_mod_set_option_live(kCamPkg, "stick-camera", opt, val.c_str());   // 0 until it runs: next start
    return 1;
}

bool is_camera_session(int setting) { return setting >= kSessionStickCamera && setting <= kSessionCamHold; }
bool camera_session_offered(int setting) {
    if (setting == kSessionCamHold) return camhold_offered();
    return setting == kSessionStickCamera ? camera_offered() : camera_option_offered();
}

int spyro_session_get(int setting, int *out) {
    if (setting == kSessionRetroAch) {
        if (!out || !bundled(kRaPkg)) return 0;
        *out = feature_get(kRaPkg, "retroachievements");
        return 1;
    }
    if (is_camera_session(setting)) {
        if (!out || !camera_session_offered(setting)) return 0;
        return camera_session_get(setting, out);
    }
    if (setting == kSessionCropBorders) {
        if (!out || !crop_offered()) return 0;
        *out = feature_get("spyro.crop-borders", "crop-borders");
        return 1;
    }
    if (setting == kSessionWidescreen) {
        if (!out || !widescreen_offered()) return 0;
        *out = feature_get("spyro.widescreen", "widescreen");
        return 1;
    }
    if (setting == kSessionDrawDistance) {
        if (!out || !drawdist_offered()) return 0;
        *out = feature_get("spyro.draw-distance", "draw-distance");
        return 1;
    }
    return g_inner_session_get ? g_inner_session_get(setting, out) : 0;
}

int spyro_session_enabled(int setting) {
    if (setting == kSessionCropBorders) return crop_offered() ? 1 : 0;
    if (setting == kSessionWidescreen) return widescreen_offered() ? 1 : 0;
    if (setting == kSessionDrawDistance) return drawdist_offered() ? 1 : 0;
    if (is_camera_session(setting)) return camera_session_offered(setting) ? 1 : 0;
    if (setting == kSessionRetroAch) return bundled(kRaPkg) ? 1 : 0;
    return g_inner_session_enabled ? g_inner_session_enabled(setting) : 0;
}

int spyro_session_set(int setting, int value) {
    if (setting == kSessionRetroAch) {
        if (!bundled(kRaPkg)) return 0;
        if (g_ra_session < 0) g_ra_session = feature_get(kRaPkg, "retroachievements");
        if (!feature_set(kRaPkg, "retroachievements", value ? 1 : 0)) return 0;
        return (value ? 1 : 0) == g_ra_session ? 1 : PSX_MENU_SESSION_AT_RESTART;   // quick restart
    }
    if (is_camera_session(setting)) {
        if (!camera_session_offered(setting)) return 0;
        return camera_session_set(setting, value);
    }
    if (setting == kSessionCropBorders) {
        if (!crop_offered()) return 0;
        if (!feature_set("spyro.crop-borders", "crop-borders", value ? 1 : 0)) return 0;
        g_spyro_crop_user = value ? 1 : 0;
        g_psx_display_crop_rows = value ? spyro_crop_rows() : 0;   // live, no restart
        return 1;
    }
    if (setting == kSessionWidescreen) {
        if (!widescreen_offered()) return 0;
        if (g_widescreen_session < 0) g_widescreen_session = feature_get("spyro.widescreen", "widescreen");
        const int was = g_widescreen_session;
        if (!feature_set("spyro.widescreen", "widescreen", value ? 1 : 0)) return 0;
        return (value ? 1 : 0) == was ? 1 : PSX_MENU_SESSION_AT_RESTART;   // quick restart
    }
    if (setting == kSessionDrawDistance) {
        if (!drawdist_offered()) return 0;
        if (g_drawdist_session < 0) g_drawdist_session = feature_get("spyro.draw-distance", "draw-distance");
        const int was = g_drawdist_session;
        if (!feature_set("spyro.draw-distance", "draw-distance", value ? 1 : 0)) return 0;
        return (value ? 1 : 0) == was ? 1 : PSX_MENU_SESSION_AT_RESTART;   // quick restart
    }
    const int rc = g_inner_session_set ? g_inner_session_set(setting, value) : 0;
#if defined(PSX_MENU_HOST_HAS_LOOK_ROWS)
    if (rc && setting == PSX_MENU_SESSION_RESTART_GAME && value == 1) g_cold_restart = true;
#endif
    return rc;
}

#if defined(SPYRO_HAS_SAVESTATE)
/* A settings change that needs a restart: save the game to a reserved state
 * slot, then restart into that state, so the player continues exactly where
 * the menu was closed instead of at the boot screen. If saving fails, the
 * restart happens as before. The slot is a hidden one after the quick-save
 * slot (framework patch level 9), so it never overwrites a player's slot. */
constexpr int kResumeSlot = SAVESTATE_RESUME_SLOT;

/* The restarted game resumes from a save state, so it can not record a replay
 * "from power-on"; tell it not to try (that only shows a confusing message). */
void set_resume_env(const char *slot) {
    set_env("PSX_LOAD_SLOT", slot);
    set_env("PSX_REPLAY_RECORD_BOOT", slot ? "0" : nullptr);
}

void restart_with_resume() {
    PSXSavestateStatus before{};
    savestate_get_status(&before);
    (void)savestate_take_save_failed();
    char slot[8];
    std::snprintf(slot, sizeof slot, "%d", kResumeSlot);
    set_resume_env(slot);                        // read by the restarted game
    if (!savestate_request_save(kResumeSlot)) {
        set_resume_env(nullptr);
        g_inner_exit(PSX_MENU_EXIT_RELAUNCH);
        return;
    }
    g_resume_busy = true;
    std::thread([before]() {
        bool ok = false;
        for (int i = 0; i < 300; ++i) {          // the game saves within a frame or two
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            if (savestate_take_save_failed()) break;
            PSXSavestateStatus s{};
            savestate_get_status(&s);
            if (s.generation != before.generation && !s.pending) {
                ok = s.last_ok && s.last_slot == kResumeSlot;
                break;
            }
        }
        if (!ok) set_resume_env(nullptr);
        std::fprintf(stdout, "spyro: settings restart %s\n", ok ? "resumes from a save state" : "without a save state");
        std::fflush(stdout);
        g_resume_busy = false;
        g_inner_exit(PSX_MENU_EXIT_RELAUNCH);
    }).detach();
}
#endif

void spyro_request_exit(int how) {
    /* Spyro Recomp Trilogy is the launcher: leaving the game returns to it. */
    if (how == PSX_MENU_EXIT_TO_FRONTEND) how = PSX_MENU_EXIT_QUIT;
    if (how == PSX_MENU_EXIT_RELAUNCH) {
        if (g_cold_restart.exchange(false)) {
#if defined(SPYRO_HAS_SAVESTATE)
            set_resume_env(nullptr);                 // "Restart game" boots fresh
#else
            set_env("PSX_LOAD_SLOT", nullptr);
#endif
        } else {
#if defined(SPYRO_HAS_SAVESTATE)
            if (g_resume_busy) return;
            restart_with_resume();
            return;
#endif
        }
    }
    if (g_inner_exit) g_inner_exit(how);
}

int spyro_attach(void *ctx, void *window, void *gl, const PsxMenuHost *host) {
    if (!host) return g_inner->attach(ctx, window, gl, host);
    /* Our look and fonts (staged into assets/spyro by the game's CMakeLists.txt) */
    spyro_menu_ui_install(host->assets_dir);
    spyro_savestate_ui_install(host->assets_dir);
    g_host = *host;
    g_inner_exit = host->request_exit;
    g_host.request_exit = spyro_request_exit;
    g_inner_session_set = host->session_set;
    g_inner_session_get = host->session_get;
    g_inner_session_enabled = host->session_enabled;
    if (host->session_set) g_host.session_set = spyro_session_set;
    if (host->session_get) g_host.session_get = spyro_session_get;
    if (host->session_enabled) g_host.session_enabled = spyro_session_enabled;
    if (host->assets_dir && host->assets_dir[0]) {
        g_exe_dir = host->assets_dir;                       // <exe>/assets
        while (!g_exe_dir.empty() && (g_exe_dir.back() == '/' || g_exe_dir.back() == '\\'))
            g_exe_dir.pop_back();
        const size_t cut = g_exe_dir.find_last_of("/\\");
        g_exe_dir = cut == std::string::npos ? std::string(".") : g_exe_dir.substr(0, cut);
    }
    if (widescreen_offered()) g_widescreen_session = feature_get("spyro.widescreen", "widescreen");
    if (drawdist_offered()) g_drawdist_session = feature_get("spyro.draw-distance", "draw-distance");
    return g_inner->attach(ctx, window, gl, &g_host);
}

struct Registration {
    Registration() {
        install_translator();
        g_inner = recomp_ui_psx_menu_provider();
        if (!g_inner) return;
        g_provider = *g_inner;
        g_provider.attach = spyro_attach;
        psx_menu_set_provider(&g_provider);
    }
};
const Registration g_registration;
#else
struct Registration {
    Registration() { install_translator(); }
};
const Registration g_registration;
#endif

}  // namespace
