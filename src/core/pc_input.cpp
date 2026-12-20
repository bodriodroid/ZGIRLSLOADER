// pc_input.cpp - see pc_input.h.
#include "pc_input.h"
#include "zloc.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <sstream>

namespace zengine {
namespace pcin {

namespace {

const char* const kIds[kActionCount] = {"up", "down", "left", "right", "lp", "mp", "hp", "lk", "mk", "hk", "start"};
const zloc::P kLabels[kActionCount] = {ZP("Up", "Arriba"),          ZP("Down", "Abajo"),         ZP("Left", "Izquierda"),
                                       ZP("Right", "Derecha"),      ZP("Light Punch", "Puño débil"), ZP("Medium Punch", "Puño medio"),
                                       ZP("Heavy Punch", "Puño fuerte"), ZP("Light Kick", "Patada débil"), ZP("Medium Kick", "Patada media"),
                                       ZP("Heavy Kick", "Patada fuerte"), ZP("Start", "Start")};

// SDL_GameControllerButton / Axis numbers
constexpr int bA = 0, bB = 1, bX = 2, bY = 3, bStart = 6, bLeftShoulder = 9, bRightShoulder = 10, bDpadUp = 11, bDpadDown = 12, bDpadLeft = 13, bDpadRight = 14;
constexpr int axLeftX = 0, axLeftY = 1;

void clearAll(Bindings& b) {
    for (int a = 0; a < kActionCount; ++a) {
        for (int s = 0; s < kKeySlots; ++s) b.key[a][s] = sc::kNone;
        for (int s = 0; s < kPadSlots; ++s) b.pad[a][s] = kNoPad;
    }
}

void defaultKeys(Bindings& b, int player) {
    for (int a = 0; a < kActionCount; ++a)
        for (int s = 0; s < kKeySlots; ++s) b.key[a][s] = sc::kNone;
    if (player == 0) {
        const int k[kActionCount] = {sc::W, sc::S, sc::A, sc::D, sc::J, sc::K, sc::L, sc::U, sc::I, sc::O, sc::Return};
        for (int a = 0; a < kActionCount; ++a) b.key[a][0] = k[a];
        b.key[kStart][1] = sc::Space;
        b.key[kStart][2] = sc::R;
    } else {
        const int k[kActionCount] = {sc::Up, sc::Down, sc::Left, sc::Right, sc::N1, sc::N2, sc::N3, sc::N4, sc::N5, sc::N6, sc::kNone};
        const int kp[kActionCount] = {sc::kNone, sc::kNone, sc::kNone, sc::kNone, sc::KP1, sc::KP2, sc::KP3, sc::KP4, sc::KP5, sc::KP6, sc::kNone};
        for (int a = 0; a < kActionCount; ++a) {
            b.key[a][0] = k[a];
            b.key[a][1] = kp[a];
        }
    }
}

void defaultPad(Bindings& b) {
    for (int a = 0; a < kActionCount; ++a)
        for (int s = 0; s < kPadSlots; ++s) b.pad[a][s] = kNoPad;
    b.pad[kUp][0] = bDpadUp;      b.pad[kUp][1] = axisBind(axLeftY, false);
    b.pad[kDown][0] = bDpadDown;  b.pad[kDown][1] = axisBind(axLeftY, true);
    b.pad[kLeft][0] = bDpadLeft;  b.pad[kLeft][1] = axisBind(axLeftX, false);
    b.pad[kRight][0] = bDpadRight; b.pad[kRight][1] = axisBind(axLeftX, true);
    b.pad[kLP][0] = bA;
    b.pad[kMP][0] = bB;
    b.pad[kHP][0] = bX;
    b.pad[kLK][0] = bY;
    b.pad[kMK][0] = bLeftShoulder;
    b.pad[kHK][0] = bRightShoulder;
    b.pad[kStart][0] = bStart;
}

int clampPlayer(int p) { return p < 0 ? 0 : p >= kPlayers ? kPlayers - 1 : p; }
int clampAction(int a) { return a < 0 ? 0 : a >= kActionCount ? kActionCount - 1 : a; }

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        if (c == sep) {
            out.push_back(cur);
            cur.clear();
        } else {
            cur += c;
        }
    }
    out.push_back(cur);
    return out;
}

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) --b;
    return s.substr(a, b - a);
}

bool toInt(const std::string& s, int& out) {
    const std::string t = trim(s);
    if (t.empty()) return false;
    char* end = nullptr;
    const long v = std::strtol(t.c_str(), &end, 10);
    if (!end || *end) return false;
    out = static_cast<int>(v);
    return true;
}

int actionFromId(const std::string& id) {
    for (int a = 0; a < kActionCount; ++a)
        if (id == kIds[a]) return a;
    return -1;
}

}  // namespace

const char* actionId(int a) { return kIds[clampAction(a)]; }
const char* actionLabel(int a, bool /*spanish*/) { return zloc::tr(kLabels[clampAction(a)]); }

Config defaults() {
    Config c;
    for (int p = 0; p < kPlayers; ++p) {
        clearAll(c.player[p]);
        defaultKeys(c.player[p], p);
        defaultPad(c.player[p]);
    }
    return c;
}

void restoreKeys(Config& c, int player) {
    player = clampPlayer(player);
    defaultKeys(c.player[player], player);
}

void restorePad(Config& c, int player) {
    player = clampPlayer(player);
    defaultPad(c.player[player]);
}

bool reservedKey(int s) {
    return s == sc::Escape || s == sc::Backspace || s == sc::Delete || s == sc::F1 || s == sc::F2 || s == sc::F3 || s == sc::F11 || s == sc::F12;
}

int setKey(Config& c, int player, int action, int slot, int scancode) {
    player = clampPlayer(player);
    action = clampAction(action);
    slot = std::clamp(slot, 0, kKeySlots - 1);
    if (scancode <= 0 || scancode >= sc::kMax) return -2;
    if (reservedKey(scancode)) return -2;
    Bindings& b = c.player[player];
    int lost = -1;
    for (int a = 0; a < kActionCount; ++a)
        for (int s = 0; s < kKeySlots; ++s)
            if (b.key[a][s] == scancode && !(a == action && s == slot)) {
                b.key[a][s] = sc::kNone;
                if (a != action) lost = a;
            }
    b.key[action][slot] = scancode;
    return lost;
}

int setPad(Config& c, int player, int action, int slot, int bind) {
    player = clampPlayer(player);
    action = clampAction(action);
    slot = std::clamp(slot, 0, kPadSlots - 1);
    if (!validPad(bind)) return -2;
    Bindings& b = c.player[player];
    int lost = -1;
    for (int a = 0; a < kActionCount; ++a)
        for (int s = 0; s < kPadSlots; ++s)
            if (b.pad[a][s] == bind && !(a == action && s == slot)) {
                b.pad[a][s] = kNoPad;
                if (a != action) lost = a;
            }
    b.pad[action][slot] = bind;
    return lost;
}

void clearKey(Config& c, int player, int action, int slot) {
    c.player[clampPlayer(player)].key[clampAction(action)][std::clamp(slot, 0, kKeySlots - 1)] = sc::kNone;
}

void clearPad(Config& c, int player, int action, int slot) {
    c.player[clampPlayer(player)].pad[clampAction(action)][std::clamp(slot, 0, kPadSlots - 1)] = kNoPad;
}

uint16_t heldFromKeys(const Config& c, int player, const uint8_t* ks, int n) {
    if (!ks) return 0;
    const Bindings& b = c.player[clampPlayer(player)];
    uint16_t out = 0;
    for (int a = 0; a < kActionCount; ++a)
        for (int s = 0; s < kKeySlots; ++s) {
            const int k = b.key[a][s];
            if (k > 0 && k < n && ks[k]) out = static_cast<uint16_t>(out | (1u << a));
        }
    return out;
}

uint16_t heldFromPad(const Config& c, int player, const PadSample& s) {
    const Bindings& b = c.player[clampPlayer(player)];
    const int th = std::clamp(c.axisThreshold, 4000, 30000);
    uint16_t out = 0;
    for (int a = 0; a < kActionCount; ++a)
        for (int sl = 0; sl < kPadSlots; ++sl) {
            const int bind = b.pad[a][sl];
            bool on = false;
            if (bind >= 0 && bind < kButtonCount) {
                on = (s.buttons >> bind) & 1u;
            } else if (isAxisBind(bind)) {
                const int ax = (bind - kAxisBase) / 2;
                const bool positive = ((bind - kAxisBase) & 1) != 0;
                const int v = s.axis[ax];
                // the triggers only go 0..32767: their "negative" side never fires
                on = positive ? v > th : v < -th;
            }
            if (on) out = static_cast<uint16_t>(out | (1u << a));
        }
    return out;
}

std::string serialize(const Config& c) {
    std::ostringstream o;
    o << "# ZGirls Loader - keyboard and gamepad bindings (Controls screen).  One line per action and player.\n";
    o << "# key.<player>.<action>=<scancode>,<scancode>,<scancode>   pad.<player>.<action>=<input>,<input>   (0 / -1 = unbound)\n";
    o << "threshold=" << c.axisThreshold << "\n";
    for (int p = 0; p < kPlayers; ++p) {
        if (!c.padId[p].empty()) o << "padid.p" << (p + 1) << "=" << c.padId[p] << "\n";
        for (int a = 0; a < kActionCount; ++a) {
            o << "key.p" << (p + 1) << "." << kIds[a] << "=";
            for (int s = 0; s < kKeySlots; ++s) o << (s ? "," : "") << c.player[p].key[a][s];
            o << "\n";
        }
        for (int a = 0; a < kActionCount; ++a) {
            o << "pad.p" << (p + 1) << "." << kIds[a] << "=";
            for (int s = 0; s < kPadSlots; ++s) o << (s ? "," : "") << c.player[p].pad[a][s];
            o << "\n";
        }
    }
    return o.str();
}

bool parse(const std::string& text, Config& out) {
    out = defaults();
    if (text.empty()) return false;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = trim(line.substr(0, eq)), val = trim(line.substr(eq + 1));
        if (key == "threshold") {
            int v = 0;
            if (toInt(val, v)) out.axisThreshold = std::clamp(v, 4000, 30000);
            continue;
        }
        const std::vector<std::string> parts = split(key, '.');
        if (parts.size() == 2 && parts[0] == "padid" && (parts[1] == "p1" || parts[1] == "p2")) {
            out.padId[parts[1] == "p1" ? 0 : 1] = val;
            continue;
        }
        if (parts.size() != 3 || (parts[0] != "key" && parts[0] != "pad") || (parts[1] != "p1" && parts[1] != "p2")) continue;
        const int player = parts[1] == "p1" ? 0 : 1;
        const int action = actionFromId(parts[2]);
        if (action < 0) continue;
        const std::vector<std::string> vals = split(val, ',');
        if (parts[0] == "key") {
            for (int s = 0; s < kKeySlots; ++s) {
                int v = 0;
                out.player[player].key[action][s] = (s < static_cast<int>(vals.size()) && toInt(vals[static_cast<size_t>(s)], v) && v > 0 && v < sc::kMax && !reservedKey(v))
                                                        ? v
                                                        : sc::kNone;
            }
        } else {
            for (int s = 0; s < kPadSlots; ++s) {
                int v = 0;
                out.player[player].pad[action][s] = (s < static_cast<int>(vals.size()) && toInt(vals[static_cast<size_t>(s)], v) && validPad(v)) ? v : kNoPad;
            }
        }
    }
    return true;
}

std::string padBindName(int bind) {
    static const char* const btn[kButtonCount] = {"A", "B", "X", "Y", "Back", "Guide", "Start", "L3", "R3", "L1", "R1", "DPad Up", "DPad Down", "DPad Left",
                                                  "DPad Right", "Misc", "Paddle 1", "Paddle 2", "Paddle 3", "Paddle 4", "Touchpad"};
    if (bind >= 0 && bind < kButtonCount) return btn[bind];
    if (isAxisBind(bind)) {
        static const char* const ax[kAxisCount] = {"LStick", "LStick", "RStick", "RStick", "L2", "R2"};
        static const char* const neg[kAxisCount] = {" left", " up", " left", " up", "", ""};
        static const char* const pos[kAxisCount] = {" right", " down", " right", " down", "", ""};
        const int a = (bind - kAxisBase) / 2;
        return std::string(ax[a]) + (((bind - kAxisBase) & 1) ? pos[a] : neg[a]);
    }
    return "-";
}

// ---- the game's own menu entries
namespace {
bool hasWord(const std::string& hay, const char* w) {
    const std::string n = w;
    for (size_t at = hay.find(n); at != std::string::npos; at = hay.find(n, at + 1)) {
        if (at == 0) return true;
        const unsigned char prev = static_cast<unsigned char>(hay[at - 1]);
        if (!(std::isalpha(prev) || prev >= 0x80)) return true;   // start of a word; a UTF-8 letter before it counts as a letter
    }
    return false;
}
}  // namespace

MenuTopic menuTopicOf(const std::string& text) {
    std::string hay = text;
    for (char& c : hay)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    if (hasWord(hay, "video") || hasWord(hay, "vídeo")) return MenuTopic::Video;
    for (const char* w : {"controller", "controllers", "controlador", "controladores", "gamepad", "gamepads", "joystick", "joysticks", "mando", "mandos"})
        if (hasWord(hay, w)) return MenuTopic::Controllers;
    return MenuTopic::None;
}

// ---- video
const WindowSize kWindowSizes[] = {{640, 360}, {960, 540}, {1280, 720}, {1600, 900}, {1920, 1080}, {2560, 1440}};
const int kWindowSizeCount = static_cast<int>(sizeof(kWindowSizes) / sizeof(kWindowSizes[0]));

std::string windowSizeText(int index) {
    index = std::clamp(index, 0, kWindowSizeCount - 1);
    return std::to_string(kWindowSizes[index].w) + "x" + std::to_string(kWindowSizes[index].h);
}

int sizeIndexFitting(int screenW, int screenH) {
    int best = 0;
    for (int i = 0; i < kWindowSizeCount; ++i)
        if (kWindowSizes[i].w <= screenW && kWindowSizes[i].h <= screenH) best = i;
    return best;
}

VideoPrefs videoFromSettings(const std::function<std::string(const std::string&)>& get) {
    VideoPrefs v;
    auto text = [&](const char* k) { return get ? get(k) : std::string(); };
    const std::string display = text("ZD_PC_DISPLAY");
    v.fullscreen = display == "Fullscreen";
    const std::string size = text("ZD_PC_WINSIZE");
    for (int i = 0; i < kWindowSizeCount; ++i)
        if (size == windowSizeText(i)) v.sizeIndex = i;
    v.vsync = text("ZD_PC_VSYNC") != "Off";
    v.smooth = text("ZD_PC_FILTER") == "Smooth";
    v.integerScale = text("ZD_PC_INTSCALE") == "On";
    v.showFps = text("ZD_PC_FPS") == "On";
    return v;
}

}  // namespace pcin
}  // namespace zengine
