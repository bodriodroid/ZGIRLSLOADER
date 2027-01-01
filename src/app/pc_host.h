// pc_host.h - the SDL side of the desktop features (PC, Linux, R36H): several gamepads with one assigned to each local player, the saved
// bindings (pc_input.ini), applying the video options to the window, F12 screenshots and the FPS counter.  The rules themselves (defaults,
// rebinding, the file format, the video choices) are in src/core/pc_input.* and are tested without SDL.
#pragma once
#include <SDL.h>

#include <cstdint>
#include <string>
#include <vector>

#include "pc_input.h"

namespace zengine {
namespace pchost {

// The bindings every screen reads (the match reads them each tick).  Loaded once at start-up from <pref dir>/pc_input.ini.
pcin::Config& config();
void loadConfig();
bool saveConfig();   // false = no pref folder / not writable

struct PadInfo {
    std::string name;
    std::string id;       // GUID text (+ "#2", "#3" for a second identical pad): what pc_input.ini stores in padid.pN
    bool standard = true; // SDL knows its layout; false = the raw-joystick fallback of RK3326 handhelds
};

// Every connected pad, hot-plug included.  poll() once per frame.
class PadHub {
public:
    ~PadHub() { closeAll(); }
    void openAll();
    void closeAll();
    void handleEvent(const SDL_Event& e);
    void poll(const pcin::Config& cfg);

    const std::vector<PadInfo>& pads() const { return info_; }
    // The pad (index into pads()) driving a player, -1 = none.  An explicit padid wins; otherwise the first pad nobody else uses.
    int assigned(int player) const { return player >= 0 && player < pcin::kPlayers ? chosen_[player] : -1; }
    // Action bits (pcin::Action = fight button bits) the player's pad holds this frame.
    uint16_t held(int player) const { return player >= 0 && player < pcin::kPlayers ? held_[player] : 0; }
    // Menu navigation: any pad.  Standard layout: dpad / left stick, A confirm, B back, Start confirm, Back back.
    struct Nav {
        bool left = false, right = false, up = false, down = false, a = false, b = false, x = false, y = false, l1 = false, r1 = false, start = false, select = false;
    };
    // -1 keeps the normal combined navigation. The selector can request an assigned device alone.
    const Nav& nav(int player = -1) const { return player >= 0 && player < pcin::kPlayers ? local_[player] : nav_; }
    Nav navPressed(int player = -1) const;
    // The first pad input that went down this frame (any pad): a button number or pcin::axisBind(), pcin::kNoPad when none.  For the Controls screen.
    int captured() const { return captured_; }

private:
    struct Pad {
        SDL_GameController* gc = nullptr;
        SDL_Joystick* js = nullptr;
        SDL_JoystickID instance = -1;
        pcin::PadSample cur, prev;
    };
    void sample(Pad& p, int threshold);
    void rebuildInfo();
    std::vector<Pad> pads_;
    std::vector<PadInfo> info_;
    int chosen_[pcin::kPlayers] = {-1, -1};
    uint16_t held_[pcin::kPlayers] = {0, 0};
    Nav nav_, prevNav_, local_[pcin::kPlayers], prevLocal_[pcin::kPlayers];
    int captured_ = pcin::kNoPad;
};

// ---- video
// Applies the options to the window and the renderer.  `applied` is what is on screen now (updated); `first` forces every field.
void applyVideo(SDL_Window* win, SDL_Renderer* ren, const pcin::VideoPrefs& want, pcin::VideoPrefs& applied, bool first);
// Toggles desktop fullscreen right now (F11, Alt+Enter); returns the new state.
bool toggleFullscreen(SDL_Window* win);

// F12: the whole window to <pref dir>/screenshots/zgirls_<date>_<time>.png.  Returns the path ("" = failed).
std::string saveScreenshot(SDL_Renderer* ren);

// Frames per second over the last second.
class FpsCounter {
public:
    void frame(Uint32 nowMs);
    int fps() const { return fps_; }

private:
    Uint32 windowStart_ = 0;
    int frames_ = 0;
    int fps_ = 0;
};

}  // namespace pchost
}  // namespace zengine
