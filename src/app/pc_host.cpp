// pc_host.cpp - see pc_host.h.
#include "pc_host.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "app_paths.h"
#include "art.h"

namespace zengine {
namespace pchost {

namespace {
using pcin::sc::kMax;
// SDL's scancodes are USB HID usage ids; pc_input.h keeps its own copy so the core needs no SDL.  Fail the build if SDL ever disagrees.
static_assert(pcin::sc::A == SDL_SCANCODE_A && pcin::sc::D == SDL_SCANCODE_D && pcin::sc::I == SDL_SCANCODE_I && pcin::sc::J == SDL_SCANCODE_J, "scancode");
static_assert(pcin::sc::K == SDL_SCANCODE_K && pcin::sc::L == SDL_SCANCODE_L && pcin::sc::O == SDL_SCANCODE_O && pcin::sc::R == SDL_SCANCODE_R, "scancode");
static_assert(pcin::sc::S == SDL_SCANCODE_S && pcin::sc::U == SDL_SCANCODE_U && pcin::sc::W == SDL_SCANCODE_W, "scancode");
static_assert(pcin::sc::N1 == SDL_SCANCODE_1 && pcin::sc::N2 == SDL_SCANCODE_2 && pcin::sc::N3 == SDL_SCANCODE_3, "scancode");
static_assert(pcin::sc::N4 == SDL_SCANCODE_4 && pcin::sc::N5 == SDL_SCANCODE_5 && pcin::sc::N6 == SDL_SCANCODE_6, "scancode");
static_assert(pcin::sc::Return == SDL_SCANCODE_RETURN && pcin::sc::Escape == SDL_SCANCODE_ESCAPE && pcin::sc::Backspace == SDL_SCANCODE_BACKSPACE, "scancode");
static_assert(pcin::sc::Space == SDL_SCANCODE_SPACE && pcin::sc::Delete == SDL_SCANCODE_DELETE, "scancode");
static_assert(pcin::sc::F1 == SDL_SCANCODE_F1 && pcin::sc::F2 == SDL_SCANCODE_F2 && pcin::sc::F3 == SDL_SCANCODE_F3, "scancode");
static_assert(pcin::sc::F11 == SDL_SCANCODE_F11 && pcin::sc::F12 == SDL_SCANCODE_F12, "scancode");
static_assert(pcin::sc::Right == SDL_SCANCODE_RIGHT && pcin::sc::Left == SDL_SCANCODE_LEFT && pcin::sc::Down == SDL_SCANCODE_DOWN && pcin::sc::Up == SDL_SCANCODE_UP, "scancode");
static_assert(pcin::sc::KP1 == SDL_SCANCODE_KP_1 && pcin::sc::KP6 == SDL_SCANCODE_KP_6, "scancode");
static_assert(kMax == SDL_NUM_SCANCODES, "scancode count");
static_assert(pcin::kButtonCount == SDL_CONTROLLER_BUTTON_MAX, "controller button count");
static_assert(pcin::kAxisCount == SDL_CONTROLLER_AXIS_MAX, "controller axis count");

pcin::Config g_config = pcin::defaults();

std::string guidText(SDL_Joystick* js) {
    char buf[40] = {0};
    SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(js), buf, sizeof buf);
    return buf;
}
}  // namespace

pcin::Config& config() { return g_config; }

void loadConfig() {
    const std::string path = apppaths::prefFile("pc_input.ini");
    if (path.empty()) return;
    std::ifstream in(path, std::ios::binary);
    if (!in) return;
    std::ostringstream ss;
    ss << in.rdbuf();
    pcin::parse(ss.str(), g_config);
}

bool saveConfig() {
    const std::string path = apppaths::prefFile("pc_input.ini");
    if (path.empty()) return false;
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out << pcin::serialize(g_config);
    return static_cast<bool>(out);
}

// ------------------------------------------------------------------------------------------------ pads

void PadHub::openAll() {
    const int count = SDL_NumJoysticks();
    for (int i = 0; i < count; ++i) {
        const SDL_JoystickID inst = SDL_JoystickGetDeviceInstanceID(i);
        bool have = false;
        for (const Pad& p : pads_) have = have || p.instance == inst;
        if (have) continue;
        Pad p;
        if (SDL_IsGameController(i)) {
            p.gc = SDL_GameControllerOpen(i);
            if (!p.gc) continue;
            p.instance = inst;
            std::fprintf(stderr, "gamepad: %s (SDL mapping)\n", SDL_GameControllerName(p.gc));
        } else {
            // a pad SDL has no mapping for (RK3326 handhelds often report raw buttons): only things that look like a pad
            p.js = SDL_JoystickOpen(i);
            if (!p.js) continue;
            if (SDL_JoystickNumButtons(p.js) < 4 || (SDL_JoystickNumAxes(p.js) < 2 && SDL_JoystickNumHats(p.js) < 1)) {
                SDL_JoystickClose(p.js);
                continue;
            }
            p.instance = inst;
            std::fprintf(stderr, "gamepad: %s (generic joystick mapping)\n", SDL_JoystickName(p.js));
        }
        pads_.push_back(p);
    }
    rebuildInfo();
}

void PadHub::closeAll() {
    for (Pad& p : pads_) {
        if (p.gc) SDL_GameControllerClose(p.gc);
        if (p.js) SDL_JoystickClose(p.js);
    }
    pads_.clear();
    info_.clear();
    chosen_[0] = chosen_[1] = -1;
    held_[0] = held_[1] = 0;
    nav_ = prevNav_ = Nav();
}

void PadHub::handleEvent(const SDL_Event& e) {
    if (e.type == SDL_CONTROLLERDEVICEADDED || e.type == SDL_JOYDEVICEADDED) {
        openAll();
    } else if (e.type == SDL_CONTROLLERDEVICEREMOVED || e.type == SDL_JOYDEVICEREMOVED) {
        const SDL_JoystickID inst = e.type == SDL_CONTROLLERDEVICEREMOVED ? e.cdevice.which : e.jdevice.which;
        for (size_t i = 0; i < pads_.size(); ++i)
            if (pads_[i].instance == inst) {
                if (pads_[i].gc) SDL_GameControllerClose(pads_[i].gc);
                if (pads_[i].js) SDL_JoystickClose(pads_[i].js);
                pads_.erase(pads_.begin() + static_cast<long>(i));
                break;
            }
        rebuildInfo();
    }
}

void PadHub::rebuildInfo() {
    info_.clear();
    for (const Pad& p : pads_) {
        PadInfo pi;
        SDL_Joystick* js = p.gc ? SDL_GameControllerGetJoystick(p.gc) : p.js;
        const char* name = p.gc ? SDL_GameControllerName(p.gc) : SDL_JoystickName(p.js);
        pi.name = name && *name ? name : "Gamepad";
        pi.standard = p.gc != nullptr;
        const std::string guid = js ? guidText(js) : std::string();
        int same = 0;
        for (const PadInfo& q : info_) {
            const size_t hash = q.id.find('#');
            if ((hash == std::string::npos ? q.id : q.id.substr(0, hash)) == guid) ++same;
        }
        pi.id = same ? guid + "#" + std::to_string(same + 1) : guid;
        info_.push_back(pi);
    }
}

void PadHub::sample(Pad& p, int threshold) {
    (void)threshold;
    p.prev = p.cur;
    p.cur = pcin::PadSample();
    if (p.gc) {
        for (int b = 0; b < pcin::kButtonCount; ++b)
            if (SDL_GameControllerGetButton(p.gc, static_cast<SDL_GameControllerButton>(b))) p.cur.buttons |= 1u << b;
        for (int a = 0; a < pcin::kAxisCount; ++a) p.cur.axis[a] = SDL_GameControllerGetAxis(p.gc, static_cast<SDL_GameControllerAxis>(a));
    } else if (p.js) {
        auto button = [&](int i) { return i < SDL_JoystickNumButtons(p.js) && SDL_JoystickGetButton(p.js, i) != 0; };
        auto set = [&](bool on, int bit) { if (on) p.cur.buttons |= 1u << bit; };
        // the common RK3326 handheld order: South, East, West, North, Select, Start, stick clicks, L1, R1
        set(button(0), SDL_CONTROLLER_BUTTON_A);
        set(button(1), SDL_CONTROLLER_BUTTON_B);
        set(button(2), SDL_CONTROLLER_BUTTON_X);
        set(button(3), SDL_CONTROLLER_BUTTON_Y);
        set(button(4), SDL_CONTROLLER_BUTTON_BACK);
        set(button(5), SDL_CONTROLLER_BUTTON_START);
        set(button(8), SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
        set(button(9), SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
        const Uint8 hat = SDL_JoystickNumHats(p.js) > 0 ? SDL_JoystickGetHat(p.js, 0) : SDL_HAT_CENTERED;
        set((hat & SDL_HAT_UP) != 0, SDL_CONTROLLER_BUTTON_DPAD_UP);
        set((hat & SDL_HAT_DOWN) != 0, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
        set((hat & SDL_HAT_LEFT) != 0, SDL_CONTROLLER_BUTTON_DPAD_LEFT);
        set((hat & SDL_HAT_RIGHT) != 0, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
        if (SDL_JoystickNumAxes(p.js) > 0) p.cur.axis[0] = SDL_JoystickGetAxis(p.js, 0);
        if (SDL_JoystickNumAxes(p.js) > 1) p.cur.axis[1] = SDL_JoystickGetAxis(p.js, 1);
    }
}

void PadHub::poll(const pcin::Config& cfg) {
    SDL_GameControllerUpdate();
    SDL_JoystickUpdate();
    for (Pad& p : pads_) sample(p, cfg.axisThreshold);

    // who drives whom: an explicit id first, then the first pad nobody else has
    chosen_[0] = chosen_[1] = -1;
    for (int pl = 0; pl < pcin::kPlayers; ++pl) {
        if (cfg.padId[pl].empty() || cfg.padId[pl] == "none") continue;
        for (size_t i = 0; i < info_.size(); ++i)
            if (info_[i].id == cfg.padId[pl] && chosen_[1 - pl] != static_cast<int>(i)) chosen_[pl] = static_cast<int>(i);
    }
    for (int pl = 0; pl < pcin::kPlayers; ++pl) {
        if (chosen_[pl] >= 0 || cfg.padId[pl] == "none" || !cfg.padId[pl].empty()) continue;   // an unplugged explicit pad stays empty
        for (size_t i = 0; i < pads_.size(); ++i)
            if (chosen_[1 - pl] != static_cast<int>(i)) {
                chosen_[pl] = static_cast<int>(i);
                break;
            }
    }
    for (int pl = 0; pl < pcin::kPlayers; ++pl)
        held_[pl] = chosen_[pl] >= 0 && chosen_[pl] < static_cast<int>(pads_.size()) ? pcin::heldFromPad(cfg, pl, pads_[static_cast<size_t>(chosen_[pl])].cur) : 0;

    // menu navigation and the Controls screen's capture
    for (int pl = 0; pl < pcin::kPlayers; ++pl) {
        prevLocal_[pl] = local_[pl];
        local_[pl] = {};
    }
    prevNav_ = nav_;
    nav_ = Nav();
    captured_ = pcin::kNoPad;
    const int th = std::clamp(cfg.axisThreshold, 4000, 30000);
    for (const Pad& p : pads_) {
        const pcin::PadSample& s = p.cur;
        auto btn = [&](int b) { return ((s.buttons >> b) & 1u) != 0; };
        auto addNav = [&](Nav& nav) {
            nav.left = nav.left || btn(SDL_CONTROLLER_BUTTON_DPAD_LEFT) || s.axis[0] < -th;
            nav.right = nav.right || btn(SDL_CONTROLLER_BUTTON_DPAD_RIGHT) || s.axis[0] > th;
            nav.up = nav.up || btn(SDL_CONTROLLER_BUTTON_DPAD_UP) || s.axis[1] < -th;
            nav.down = nav.down || btn(SDL_CONTROLLER_BUTTON_DPAD_DOWN) || s.axis[1] > th;
            nav.a = nav.a || btn(SDL_CONTROLLER_BUTTON_A);
            nav.b = nav.b || btn(SDL_CONTROLLER_BUTTON_B);
            nav.x = nav.x || btn(SDL_CONTROLLER_BUTTON_X);
            nav.y = nav.y || btn(SDL_CONTROLLER_BUTTON_Y);
            nav.l1 = nav.l1 || btn(SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
            nav.r1 = nav.r1 || btn(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER);
            nav.start = nav.start || btn(SDL_CONTROLLER_BUTTON_START);
            nav.select = nav.select || btn(SDL_CONTROLLER_BUTTON_BACK);
        };
        addNav(nav_);
        for (int pl = 0; pl < pcin::kPlayers; ++pl)
            if (chosen_[pl] >= 0 && &pads_[static_cast<size_t>(chosen_[pl])] == &p) addNav(local_[pl]);
        if (captured_ == pcin::kNoPad) {
            for (int b = 0; b < pcin::kButtonCount && captured_ == pcin::kNoPad; ++b)
                if (btn(b) && !(((p.prev.buttons) >> b) & 1u)) captured_ = b;
            for (int a = 0; a < pcin::kAxisCount && captured_ == pcin::kNoPad; ++a) {
                if (s.axis[a] > th && p.prev.axis[a] <= th) captured_ = pcin::axisBind(a, true);
                else if (s.axis[a] < -th && p.prev.axis[a] >= -th) captured_ = pcin::axisBind(a, false);
            }
        }
    }
}

PadHub::Nav PadHub::navPressed(int player) const {
    const Nav& now = nav(player);
    const Nav& before = player >= 0 && player < pcin::kPlayers ? prevLocal_[player] : prevNav_;
    Nav n;
    n.left = now.left && !before.left;
    n.right = now.right && !before.right;
    n.up = now.up && !before.up;
    n.down = now.down && !before.down;
    n.a = now.a && !before.a;
    n.b = now.b && !before.b;
    n.x = now.x && !before.x;
    n.y = now.y && !before.y;
    n.l1 = now.l1 && !before.l1;
    n.r1 = now.r1 && !before.r1;
    n.start = now.start && !before.start;
    n.select = now.select && !before.select;
    return n;
}

// ------------------------------------------------------------------------------------------------ video

void applyVideo(SDL_Window* win, SDL_Renderer* ren, const pcin::VideoPrefs& want, pcin::VideoPrefs& applied, bool first) {
#ifdef __ANDROID__
    (void)win; (void)ren; (void)want; (void)applied; (void)first;
#else
    if (!win || !ren) return;
    const bool leaveFullscreen = !first && applied.fullscreen && !want.fullscreen;
    if (first ? want.fullscreen : want.fullscreen != applied.fullscreen)
        SDL_SetWindowFullscreen(win, want.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
    if (!want.fullscreen && (first || leaveFullscreen || want.sizeIndex != applied.sizeIndex)) {
        const int idx = std::clamp(want.sizeIndex, 0, pcin::kWindowSizeCount - 1);
        SDL_SetWindowSize(win, pcin::kWindowSizes[idx].w, pcin::kWindowSizes[idx].h);
        SDL_SetWindowPosition(win, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    }
    if (first || want.vsync != applied.vsync) SDL_RenderSetVSync(ren, want.vsync ? 1 : 0);   // -1 on a renderer that cannot: nothing to do
    if (first || want.integerScale != applied.integerScale) SDL_RenderSetIntegerScale(ren, want.integerScale ? SDL_TRUE : SDL_FALSE);
    applied = want;
#endif
}

bool toggleFullscreen(SDL_Window* win) {
    if (!win) return false;
    const bool now = (SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN_DESKTOP) == SDL_WINDOW_FULLSCREEN_DESKTOP;
    SDL_SetWindowFullscreen(win, now ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
    return !now;
}

std::string saveScreenshot(SDL_Renderer* ren) {
    const std::string dir = apppaths::prefFile("screenshots");
    if (!ren || dir.empty()) return {};
    int w = 0, h = 0;
    SDL_GetRendererOutputSize(ren, &w, &h);
    if (w <= 0 || h <= 0) return {};
    int lw = 0, lh = 0;   // the picture is read whole (the black bars of a letterboxed window included): drop the logical size for the read
    SDL_RenderGetLogicalSize(ren, &lw, &lh);
    SDL_RenderSetLogicalSize(ren, 0, 0);
    std::vector<uint8_t> px(static_cast<size_t>(w) * static_cast<size_t>(h) * 4);
    const int rc = SDL_RenderReadPixels(ren, nullptr, SDL_PIXELFORMAT_RGBA32, px.data(), w * 4);
    SDL_RenderSetLogicalSize(ren, lw, lh);
    if (rc != 0) return {};
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    const std::time_t t = std::time(nullptr);
    std::tm tmv{};
#ifdef _WIN32
    localtime_s(&tmv, &t);
#else
    localtime_r(&t, &tmv);
#endif
    char name[64];
    std::strftime(name, sizeof name, "zgirls_%Y%m%d_%H%M%S", &tmv);
    std::string path = dir + "/" + name + ".png";
    for (int n = 2; std::filesystem::exists(path, ec) && n < 100; ++n) path = dir + "/" + name + "_" + std::to_string(n) + ".png";
    const std::vector<uint8_t> png = encodePngRgba(px.data(), w, h);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return {};
    out.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
    return out ? path : std::string();
}

void FpsCounter::frame(Uint32 nowMs) {
    if (windowStart_ == 0) windowStart_ = nowMs;
    ++frames_;
    if (nowMs - windowStart_ >= 1000) {
        fps_ = static_cast<int>(static_cast<double>(frames_) * 1000.0 / static_cast<double>(nowMs - windowStart_) + 0.5);
        frames_ = 0;
        windowStart_ = nowMs;
    }
}

}  // namespace pchost
}  // namespace zengine
