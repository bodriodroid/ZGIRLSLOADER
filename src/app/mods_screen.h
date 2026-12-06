// mods_screen.h - Extras -> Mods: what the mods/ folder holds, with a big On / Off switch per folder.
//
// Five tabs: Packs (resourcepacks/), Mods (modscustom/), Stages (stages/), Colours (the .pal files of pal/) and Info (the folder, what was loaded,
// what was refused, which files two folders both hold).  Each row of the first three has a switch; a tap on the row shows its details on the
// right (author, version, files, problems, and the files it wins / loses against other folders).  A switch is written to mods.ini / the folder's
// own mod.ini at once (modsdir::setItemEnabled) but only takes effect when the data is rescanned: the row says "pending" until Apply and reload.
//
// The screen only reads the report the viewer built (modsdir::Report); the viewer rescans after Apply and hands the new report back.
#pragma once
#include <SDL.h>

#include <map>
#include <string>
#include <vector>

#include "modsdir.h"
#include "ui.h"

namespace zengine {
namespace modsui {

struct Out {
    bool done = false;    // leave the screen
    bool apply = false;   // rescan the data now (the switches are already in mods.ini)
};

enum class Tab { Packs = 0, Mods, Stages, Colours, Info };
enum class Status { Off, Loaded, PendingOn, PendingOff, Idle, Blocked, ReadOnly };

// One line of a tab's list.
struct Row {
    std::string key;           // "kind:id" of a folder with a switch, "" for a read-only line
    std::string title, sub;
    Status status = Status::ReadOnly;
    const modsdir::Item* item = nullptr;       // folders only
    std::vector<std::string> lines;            // colours / info: the detail text, one entry per paragraph
};

// Word-wraps `s` to `cols` glyphs a line (a word longer than a line is cut); "\n" starts a new line.
std::vector<std::string> wrap(const std::string& s, int cols);

class ModsScreen {
public:
    // The report the screen shows (the viewer's own, rebuilt on every rescan) and the data folder: call after each (re)scan.  Forgets the
    // switches the player made (they are in the report now).
    void setReport(const modsdir::Report* rep, const std::string& dataRoot);
    void begin(const std::string& lang);
    Out frame(Ui& ui, SDL_Renderer* r, int dtMs);
    // Android back / Escape: true = it only warned (switches not applied yet: press again to leave).
    bool onBack();
    // The viewer has rescanned after Out::apply.
    void reloaded();

    // ---- the model (also what the tests and the smoke run look at)
    std::vector<Row> rows(Tab t) const;
    int pending() const;                       // folders whose switch differs from what is loaded
    bool enabledNow(const modsdir::Item& m) const;
    bool toggle(const std::string& key);       // false = the folder could not be written
    int setAll(Tab t, bool on);                // returns how many switches changed
    Tab tab() const { return tab_; }
    void setTab(Tab t);
    void select(int i) { sel_ = i; }
    int selected() const { return sel_; }

private:
    bool es() const { return lang_ == "es"; }
    const char* tr(const char* en, const char* es_) const { return es() ? es_ : en; }
    void say(const std::string& t) { toast_ = t; toastMs_ = 2400; }
    std::string root() const;
    Status statusOf(const modsdir::Item& m) const;
    void drawBackdrop(Ui& ui) const;
    void drawList(Ui& ui, const std::vector<Row>& rows);
    void drawDetail(Ui& ui, const std::vector<Row>& rows);
    void drawSwitch(Ui& ui, Rect r, bool on, bool enabled) const;
    void drawEmpty(Ui& ui, Rect area) const;
    void ensureVisible(size_t n);

    const modsdir::Report* rep_ = nullptr;
    std::string dataRoot_;
    std::string lang_ = "en";
    std::map<std::string, bool> want_;   // "kind:id" -> the switch as the player left it (the report is only rebuilt on a rescan)
    Tab tab_ = Tab::Packs;
    int sel_ = 0;
    float scroll_ = 0;
    bool dragged_ = false;
    bool leaveWarned_ = false;
    std::string toast_;
    int toastMs_ = 0;
};

}  // namespace modsui
}  // namespace zengine
