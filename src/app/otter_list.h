// otter_list.h - the game's own option list, driven through the real OtterUI runtime.
//
// Options.gbs has a view called MediumOptions: a framed panel with a header, eleven slots (P1Slot1..11), two scroll arrows, and three row
// templates (ChoiceGRP = "label ... < value >", AdvanceGRP = a plain action line, ConfirmGRP = three side-by-side answers) that the game code
// clones into the slots.  Nothing here is drawn by hand: the panel, the selector bars, the arrows, the fonts and the intro / scroll
// animations all come out of the .gbs.  This class only does what the game's code does around it:
//   * clones the template of each row into its slot and writes the texts,
//   * applies the states the scene's own animations define (ChoiceSelect / ChoiceDeselect / ChoiceActivate / ShowRArrow / HideRArrow /
//     ChoiceHighlightOn ... read from the file: selected = selector bar + white text, idle = grey C0C0C0 text, editing = red value,
//     "press the new button" = the pulsing yellow RemapHighlight plate),
//   * scrolls when there are more rows than slots (P1MenuUpOn / DownOn animations).
// The screens built on it (Controls, Gamepads, Video ...) only say what the rows are and which one is selected.
//
// Only with ZDROID_OTTERUI.  When the scene or the data is missing open() returns false and the caller keeps its own screen.
#pragma once
#include <memory>
#include <string>
#include <vector>

struct SDL_Renderer;

namespace zengine {

class Vfs;

class OtterList {
public:
    struct Row {
        enum class Kind { Choice, Action };
        Kind kind = Kind::Choice;   // Choice: "label    < value >"   Action: just the label (a button line)
        std::string label, value;   // UTF-8
        bool left = false, right = false;   // Choice: the value can go down / up (the arrows are lit; a dim arrow means "no further")
        bool disabled = false;      // greyed out
    };
    static constexpr int kVisible = 11;   // P1Slot1..P1Slot11

    OtterList();
    ~OtterList();
    OtterList(const OtterList&) = delete;
    OtterList& operator=(const OtterList&) = delete;

    // Loads Options.gbs from `vfs` and opens MediumOptions.  `header` is the text of the small plate on the frame's top edge, `title` the big
    // one under it (the game puts the section there).
    bool open(const Vfs& vfs, SDL_Renderer* ren, const std::string& header, const std::string& title);
    // The same list built from another scene that has the same controls under other names: the pause menu's "Help & Options" is InGame.gbs
    // "MediumOptions1P" (menu group "P1Menu", big title "P1TitleTxt").
    struct Spec {
        std::string scene = "Options.gbs", view = "MediumOptions", menu = "Menu", title = "TitleTxt";
    };
    bool open(const Vfs& vfs, SDL_Renderer* ren, const std::string& header, const std::string& title, const Spec& spec);
    void close();
    bool isOpen() const;
    const std::string& error() const;

    void setTitle(const std::string& header, const std::string& title);
    void setRows(const std::vector<Row>& rows);   // keeps the selection when it is still valid and scrolls to show it
    void setSelected(int index);
    int selected() const;
    int rowCount() const;
    // The selected row's value turns red and its label slides left (the game's ChoiceActivate), "listening" adds the pulsing yellow plate that
    // marks a row waiting for the next button press.
    void setEditing(bool on);
    void setListening(bool on);
    // Lights the left (-1) / right (+1) arrow of the selected row for a moment (the pressed-arrow sprite).
    void flashArrow(int dir);
    // Moves the window of visible rows by `rows` (the selection follows when it falls out).
    void scroll(int rows);
    int firstVisible() const;

    // Advance by real time / draw: canvas (1280 x 720) -> screen = origin + canvas * scale.
    void update(int dtMs);
    void draw(float originX, float originY, float scale);

    // Which row is under the canvas point (index into the rows, -1 for none), and the canvas rectangle of a visible row.
    int rowAt(float cx, float cy) const;
    bool rowRect(int index, float& x, float& y, float& w, float& h) const;
    // The framed panel on the canvas (for "click outside = back").
    bool panelRect(float& x, float& y, float& w, float& h) const;
    // A line of text in the scene's own dialogue font, centred on canvas x (hints under the panel, toasts).  Call after draw().  `plate` puts a
    // dark band behind it.
    void drawNote(const std::string& utf8, float centreX, float y, uint32_t argb = 0xFFC0C0C0, float scale = 0.8f, bool plate = false);
    // The sound files the scene asked for since the last call ("UISound/...").
    std::vector<std::string> takeSounds();
    int lastBatchCount() const;

private:
    struct Impl;
    std::unique_ptr<Impl> p_;
};

}  // namespace zengine
