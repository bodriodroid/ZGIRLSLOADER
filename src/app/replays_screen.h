// replays_screen.h - Extras -> Replays (the exe's ACT_LOAD_REPLAY): the matches saved in the Replays folder, newest first.
//
// A row is one saved match (who, where, how long, who won).  Enter / a tap on the row / "Watch" plays it back through the fight engine
// (PlayScreen::enterReplay); "Delete" asks once more before it removes the pair of files.  Plain Ui like the Mods screen: the game's own list is a
// numeric "Load Which Replay?" prompt, so there is no scene to follow.
#pragma once
#include <SDL.h>

#include <functional>
#include <string>
#include <vector>

#include "replay_store.h"
#include "ui.h"

namespace zengine {
namespace replayui {

struct Out {
    enum class Kind { None, Play, Back } kind = Kind::None;
    int number = 0;                       // Kind::Play: round_<number>
    replay::Header head;
    std::vector<replay::Frame> frames;
};

class ReplaysScreen {
public:
    void setDir(const std::string& dir) { dir_ = dir; }
    // True when the mounted data has the fighter (a replay of a mod's fighter that is switched off cannot play).
    void setHasFighter(std::function<bool(const std::string&)> f) { has_ = std::move(f); }
    void begin(const std::string& lang);          // reads the folder again
    void say(const std::string& t) { toast_ = t; toastMs_ = 3200; }
    Out frame(Ui& ui, SDL_Renderer* r, int dtMs);
    bool onBack();                                // true = it only cancelled the "delete?" question

    // ---- the model (also for the tests / the smoke run)
    const std::vector<replay::Entry>& entries() const { return list_; }
    int selected() const { return sel_; }
    void select(int i) { sel_ = list_.empty() ? 0 : std::clamp(i, 0, static_cast<int>(list_.size()) - 1); askDelete_ = false; }
    bool removeSelected();
    // The names of the fighters of `e` the data lacks ("" = it can play).
    std::string missing(const replay::Entry& e) const;
    Out playSelected();                           // Kind::None when nothing is selected / the files cannot be read (the screen says why)

private:
    bool es() const { return lang_ == "es"; }
    const char* tr(const char* en, const char* es_) const { return es() ? es_ : en; }
    void ensureVisible();

    std::string dir_, lang_ = "en";
    std::function<bool(const std::string&)> has_;
    std::vector<replay::Entry> list_;
    int sel_ = 0;
    float scroll_ = 0;
    bool askDelete_ = false;
    bool dragged_ = false;
    std::string toast_;
    int toastMs_ = 0;
};

}  // namespace replayui
}  // namespace zengine
