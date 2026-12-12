// controls_screen.h - Help & Options -> Controls (PC / Linux / R36H): rebind the keys and gamepad buttons of both local players, choose which
// gamepad drives whom, and see what each pad presses.
//
// Two pages of one screen.  "Player 1" / "Player 2": a grid of the eleven fight actions with three key slots and two pad slots each; pick a
// cell (arrows / d-pad / mouse), press Enter / A, then press the new key or pad button (Esc cancels, Del clears).  "Gamepads": the pads SDL
// found, an Auto / None / <pad> choice for each player, the stick's sensitivity and a live read-out.  Every change is written to
// <pref dir>/pc_input.ini at once (pchost::saveConfig); the match reads the bindings on the next tick (pchost::config()).
// On a device with a touch screen (Android) the footer also has "Touch layout", which hands over to the on-screen pad's editor.
//
// Look.  With the game's data present (and a build with ZDROID_OTTERUI) the screen is the game's own option list: Options.gbs MediumOptions
// drawn by the real OtterUI runtime (otter_list.*) on the menu's scenery - the three pages are one list whose first line switches the page, the
// selected line has the game's selector bar, a binding that waits for its key is red with the pulsing yellow plate.  Without the data (or the
// module) the old pixel-font screen below is what shows, so the loader still works on a bare folder.
#pragma once
#include <SDL.h>

#include <memory>
#include <string>
#include <vector>

#include "pc_host.h"
#include "ui.h"

namespace zengine {
class OtterList;
class Vfs;
namespace controls {

struct Out {
    bool done = false;          // leave the screen
    bool touchLayout = false;   // the "Touch layout" button: the app opens the on-screen pad's editor
};

class ControlsScreen {
public:
    ControlsScreen();
    ~ControlsScreen();
    // tab: 0 = Player 1, 1 = Player 2, 2 = Gamepads.  `vfs`: the mounted game data (where Options.gbs is); null / without the scene = the plain screen.
    void begin(const std::string& lang, int tab = 0, const Vfs* vfs = nullptr);
    void setPads(const pchost::PadHub* pads) { pads_ = pads; }
    Out frame(Ui& ui, SDL_Renderer* r, int dtMs);

    // Waiting for the next key / pad input: the app must not treat Esc / pad B as "leave" and must not feed pad input to the menu.
    bool capturing() const { return capture_ != Capture::None; }
    bool touchButton() const { return touch_; }
    // Esc / back: cancels a capture.  Returns false when there was nothing to cancel (the app then leaves the screen).
    bool onBack();

    // for tests and the smoke run
    int tab() const { return tab_; }
    int row() const { return row_; }
    int col() const { return col_; }
    void select(int row, int col) { row_ = row; col_ = col; }
    void startCapture() { beginCapture(); }
    // What a captured input does (the frame calls these; tests call them directly).  Returns the toast text ("" = nothing to say).
    std::string applyKey(int scancode);
    std::string applyPad(int bind);
    std::string clearCell();

private:
    enum class Capture { None, Key, Pad };
    // the lines of the list page (see the Look note above)
    enum class LineId { Page, Slot, Action, PadsFound, PadChoice, Sens, PadTest, DefKeys, DefPad, Touch, Back };
    struct Line {
        LineId id;
        int arg;   // Action: the action index;  PadChoice / PadTest: the player
    };
    std::vector<Line> lines() const;
    Out frameLegacy(Ui& ui, SDL_Renderer* r, int dtMs);
    Out frameList(Ui& ui, SDL_Renderer* r, int dtMs);
    bool ensureList(SDL_Renderer* r);
    std::string slotName(int col) const;
    std::string tabName(int tab) const;
    std::string clip(const std::string& s, size_t maxChars) const;
    void listActivate(const Line& l, Out& out);
    void listStep(const Line& l, int dir);
    void syncRow();
    void changePage(int tab);
    static constexpr int kCols = pcin::kKeySlots + pcin::kPadSlots;   // 0..2 keys, 3..4 pad buttons
    bool es() const { return lang_ == "es"; }
    const char* tr(const char* en, const char* es_) const { return es() ? es_ : en; }
    int player() const { return tab_ == 1 ? 1 : 0; }
    std::string actionName(int a) const;
    std::string cellText(int a, int col) const;
    void beginCapture();
    void cancelCapture();
    void say(const std::string& t) { toast_ = t; toastMs_ = 2600; }
    void save();
    void drawPlayer(Ui& ui, Out& out);
    void drawPads(Ui& ui, Out& out);
    void stepPadChoice(int p, int dir);
    std::string padChoiceText(int p) const;
    std::string heldText(uint16_t bits) const;

    std::string lang_ = "en";
    bool touch_ = false;   // a touch screen is there (every phone; ZDROID_TOUCH=1 forces it): the "Touch layout" button shows
    const pchost::PadHub* pads_ = nullptr;
    int tab_ = 0;
    int row_ = 0, col_ = 0;   // Player tabs: the selected cell.  Pads tab: row_ = the selected line, col_ unused
    Capture capture_ = Capture::None;
    int captureMs_ = 0;
    bool prevL1_ = false, prevR1_ = false;
    std::string toast_;
    int toastMs_ = 0;
    // the game-look list
    const Vfs* vfs_ = nullptr;
    std::unique_ptr<OtterList> list_;
    bool listTried_ = false;
    int sel_ = 0;   // selected line of the list
};

}  // namespace controls
}  // namespace zengine
