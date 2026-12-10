// pc_input.h - the desktop side of the loader (Windows / Linux PC and the R36H handheld): what the keyboard and the gamepads do in a match, and
// the video options.  Pure logic, no SDL (the app feeds it the keyboard state and the pad sample), so it is tested on every CI run.
//
// Input.  Each of the two local players has, per action (the eight directions of a fight stick are the four below, plus six attacks and
// Start), up to three keyboard keys and two gamepad inputs.  A gamepad input is a button of SDL's standard GameController layout, or a
// direction of one of its axes (the left stick, the triggers).  The defaults are exactly what the loader did before this file existed
// (WASD / JKL / UIO for player 1, arrows / 1-6 for player 2, A B X Y L1 R1 on the pad), so nothing changes until a player rebinds a key.
// The bits of an action are the fight's own button bits (fight.h: kUp = 1 << 0 ... kStart = 1 << 10), so the result goes straight into a match.
//
// The file (<pref dir>/pc_input.ini) keeps only what differs from the defaults would be wrong to guess, so it simply lists every binding; a
// missing or broken line keeps the default of that line.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace zengine {
namespace pcin {

enum Action : int { kUp, kDown, kLeft, kRight, kLP, kMP, kHP, kLK, kMK, kHK, kStart, kActionCount };
constexpr int kPlayers = 2, kKeySlots = 3, kPadSlots = 2;

// "up", "down", ... (file keys) and the labels shown in the controls screen.
const char* actionId(int a);
const char* actionLabel(int a, bool spanish);

// SDL scancodes are USB HID usage ids and never change; the app checks these constants against SDL's own at compile time (app/pc_host.cpp).
namespace sc {
constexpr int kNone = 0;
constexpr int A = 4, D = 7, I = 12, J = 13, K = 14, L = 15, O = 18, R = 21, S = 22, U = 24, W = 26;
constexpr int N1 = 30, N2 = 31, N3 = 32, N4 = 33, N5 = 34, N6 = 35;
constexpr int Return = 40, Escape = 41, Backspace = 42, Space = 44;
constexpr int F1 = 58, F2 = 59, F3 = 60, F11 = 68, F12 = 69, Delete = 76;
constexpr int Right = 79, Left = 80, Down = 81, Up = 82;
constexpr int KP1 = 89, KP2 = 90, KP3 = 91, KP4 = 92, KP5 = 93, KP6 = 94;
constexpr int kMax = 512;   // SDL_NUM_SCANCODES
}  // namespace sc

// Gamepad inputs.  0..kButtonCount-1 = SDL_GameControllerButton; kAxisBase + axis * 2 + (positive ? 1 : 0) = a direction of
// SDL_GameControllerAxis `axis`; kNoPad = unbound.
constexpr int kNoPad = -1, kButtonCount = 21, kAxisBase = 100, kAxisCount = 6;
constexpr int axisBind(int axis, bool positive) { return kAxisBase + axis * 2 + (positive ? 1 : 0); }
constexpr bool isAxisBind(int b) { return b >= kAxisBase && b < kAxisBase + kAxisCount * 2; }
constexpr bool validPad(int b) { return (b >= 0 && b < kButtonCount) || isAxisBind(b); }

// A pad as the app read it this tick: the pressed buttons (bit = SDL_GameControllerButton) and the six axes (-32768..32767).
struct PadSample {
    uint32_t buttons = 0;
    int16_t axis[kAxisCount] = {0, 0, 0, 0, 0, 0};
};

struct Bindings {
    int key[kActionCount][kKeySlots];   // sc:: values, sc::kNone = unbound
    int pad[kActionCount][kPadSlots];   // kNoPad = unbound
};

struct Config {
    Bindings player[kPlayers];
    std::string padId[kPlayers];   // the GUID text of the pad this player uses; "" = automatic (first pad found / the next one)
    int axisThreshold = 12000;     // how far a stick / trigger must go to count as pressed (4000..30000)
};

Config defaults();
void restoreKeys(Config& c, int player);
void restorePad(Config& c, int player);

// Rebinding.  A key can only drive one action of a player: binding it takes it away from the action that had it.  Returns the action that
// lost the binding, or -1.  `slot` is clamped.  Reserved keys (Escape, F-keys the app uses) are refused: returns -2.
int setKey(Config& c, int player, int action, int slot, int scancode);
int setPad(Config& c, int player, int action, int slot, int bind);
void clearKey(Config& c, int player, int action, int slot);
void clearPad(Config& c, int player, int action, int slot);
bool reservedKey(int scancode);

// Which of `ks[0..n)` (SDL_GetKeyboardState) drive this player: a bit mask of Action bits.
uint16_t heldFromKeys(const Config& c, int player, const uint8_t* ks, int n);
// The same for a gamepad sample.
uint16_t heldFromPad(const Config& c, int player, const PadSample& s);

// Text form: "key.p1.lp=13,0,0", "pad.p2.up=11,101", "padid.p1=<guid>", "threshold=12000".  parse() starts from the defaults, so a missing
// line (or an old file) keeps the default; false only when the text is empty.
std::string serialize(const Config& c);
bool parse(const std::string& text, Config& out);

// Names for the screen: "Space", "Left", "KP 1" come from SDL; this gives the pad side ("A", "DPad Up", "LStick left", "R2").
std::string padBindName(int bind);

// ---- the game's own menu entries
// The game's Help & Options page has "Choose Controllers" and "Video Settings" rows that ZDroid answers with its own screens.  `text` is the row's
// keyword, its label key and the label in the chosen language, joined with spaces (any case).  Whole words only: "comandos" is not "mando".
enum class MenuTopic { None, Video, Controllers };
MenuTopic menuTopicOf(const std::string& text);

// ---- video
struct WindowSize {
    int w, h;
};
extern const WindowSize kWindowSizes[];
extern const int kWindowSizeCount;

struct VideoPrefs {
    bool fullscreen = false;     // desktop fullscreen (no mode change)
    int sizeIndex = 2;           // kWindowSizes[]: the window's client size when not fullscreen
    bool vsync = true;
    bool smooth = false;         // linear texture filter (read when the app starts: textures keep the filter they were made with)
    bool integerScale = false;   // whole-number scale only (black bars instead of a fractional stretch)
    bool showFps = false;
    bool operator==(const VideoPrefs& o) const {
        return fullscreen == o.fullscreen && sizeIndex == o.sizeIndex && vsync == o.vsync && smooth == o.smooth && integerScale == o.integerScale &&
               showFps == o.showFps;
    }
    bool operator!=(const VideoPrefs& o) const { return !(*this == o); }
};

// The menu keeps these as text settings (the choices of options.ini style pages); `get` returns "" for an unknown key.
//   ZD_PC_DISPLAY  Window | Fullscreen       ZD_PC_WINSIZE  "1280x720" ...        ZD_PC_VSYNC  On | Off
//   ZD_PC_FILTER   Pixelated | Smooth        ZD_PC_INTSCALE Off | On              ZD_PC_FPS    Off | On
VideoPrefs videoFromSettings(const std::function<std::string(const std::string&)>& get);
std::string windowSizeText(int index);   // "1280x720"
// Largest preset that fits a screen of this size (the default window for a small display); at least index 0.
int sizeIndexFitting(int screenW, int screenH);

}  // namespace pcin
}  // namespace zengine
