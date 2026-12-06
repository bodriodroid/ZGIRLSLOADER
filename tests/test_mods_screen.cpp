// test_mods_screen.cpp - the model of Extras -> Mods (src/app/mods_screen.*): the word wrap of the detail panel, the rows of each tab, the
// status of a folder (loaded / pending / off / refused), what a switch writes and the "changes not applied" warning on Back.
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "mods_screen.h"

using namespace zengine;
namespace fs = std::filesystem;

static int g_fail = 0, g_n = 0;
#define CHECK(c)                                                \
    do {                                                        \
        ++g_n;                                                  \
        if (!(c)) {                                             \
            ++g_fail;                                           \
            std::printf("  FAIL line %d: %s\n", __LINE__, #c);  \
        }                                                       \
    } while (0)

static std::string slurp(const fs::path& p) {
    std::ifstream f(p);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

static modsdir::Item item(const char* kind, const char* id, bool enabled, bool mounted, const fs::path& dir) {
    modsdir::Item m;
    m.kind = kind;
    m.id = id;
    m.name = id;
    m.enabled = enabled;
    m.mounted = mounted;
    m.files = 3;
    m.dir = dir.string();
    fs::create_directories(dir);
    return m;
}

int main() {
    // ---- wrap
    {
        auto w = modsui::wrap("one two three four", 10);
        CHECK(w.size() == 2 && w[0] == "one two" && w[1] == "three four");
        w = modsui::wrap("abcdefghijkl", 5);   // longer than a line: cut
        CHECK(w.size() == 3 && w[0] == "abcde" && w[1] == "fghij" && w[2] == "kl");
        w = modsui::wrap("a\nb", 10);
        CHECK(w.size() == 2 && w[0] == "a" && w[1] == "b");
        w = modsui::wrap("", 10);
        CHECK(w.size() == 1 && w[0].empty());
        w = modsui::wrap("ni\xC3\xB1o a\xC3\xB1o", 7);   // "niño año": a glyph is one column, not one byte
        CHECK(w.size() == 2 && w[0] == "ni\xC3\xB1o" && w[1] == "a\xC3\xB1o");
        CHECK(modsui::wrap("x", 0).empty());
    }

    // ---- a report with every kind of folder
    const fs::path root = fs::temp_directory_path() / ("zd_mods_screen_test_" + std::to_string(std::rand()));
    fs::remove_all(root);
    fs::create_directories(root / "mods");
    modsdir::Report rep;
    rep.layoutOk = true;
    rep.root = (root / "mods").string();
    rep.items.push_back(item("pack", "aotc", true, true, root / "mods/resourcepacks/aotc"));
    rep.items.push_back(item("pack", "hd", false, false, root / "mods/resourcepacks/hd"));
    rep.items.push_back(item("mod", "plus", true, false, root / "mods/modscustom/plus"));
    modsdir::Item bad = item("mod", "bad", true, false, root / "mods/modscustom/bad");
    bad.blocked = true;
    bad.problem = "helper.dll: native code";
    rep.items.push_back(bad);
    rep.items.push_back(item("stage", "roof", true, true, root / "mods/stages/roof"));
    modcheck::Conflict c;
    c.path = "x.dds";
    c.winner = "mod:plus";
    c.overridden = {"pack:aotc"};
    rep.conflicts.push_back(c);
    rep.warnings.push_back("a warning");
    palmod::Entry pe;
    pe.character = "filia";
    pe.label = "FiliaRed";
    rep.pal.entries.push_back(pe);
    pe.label = "FiliaBlue";
    rep.pal.entries.push_back(pe);
    pe.character = "annie";
    pe.label = "AnnieGreen";
    rep.pal.entries.push_back(pe);

    modsui::ModsScreen s;
    s.setReport(&rep, root.string());
    s.begin("en");
    CHECK(s.tab() == modsui::Tab::Packs);   // the first tab with something in it
    CHECK(s.pending() == 0);

    auto packs = s.rows(modsui::Tab::Packs);
    CHECK(packs.size() == 2);
    CHECK(packs[0].key == "pack:aotc" && packs[0].status == modsui::Status::Loaded);
    CHECK(packs[1].key == "pack:hd" && packs[1].status == modsui::Status::Off);
    auto mods = s.rows(modsui::Tab::Mods);
    CHECK(mods.size() == 2);
    CHECK(mods[0].status == modsui::Status::Idle);      // switched on, but nothing was mounted
    CHECK(mods[1].status == modsui::Status::Blocked);   // refused, whatever its switch says
    CHECK(s.rows(modsui::Tab::Stages).size() == 1);

    // ---- colours: one row per character, in the order of the library
    auto cols = s.rows(modsui::Tab::Colours);
    CHECK(cols.size() == 2);
    CHECK(cols[0].title == "Filia" && cols[0].lines.size() == 2 && cols[1].title == "Annie" && cols[1].lines.size() == 1);
    CHECK(cols[0].key.empty() && cols[0].item == nullptr);   // read-only

    // ---- info: folder, state, loaded, voices, shared files, the warning
    auto info = s.rows(modsui::Tab::Info);
    CHECK(info.size() == 6);

    // ---- a switch: written to the folder at once, pending until the data is rescanned
    CHECK(s.toggle("pack:hd"));
    CHECK(s.pending() == 1);
    CHECK(s.rows(modsui::Tab::Packs)[1].status == modsui::Status::PendingOn);
    CHECK(s.toggle("pack:aotc"));   // off: listed in mods.ini "disabled =" at once
    CHECK(slurp(root / "mods/mods.ini").find("disabled") != std::string::npos && slurp(root / "mods/mods.ini").find("aotc") != std::string::npos);
    CHECK(s.rows(modsui::Tab::Packs)[0].status == modsui::Status::PendingOff);
    CHECK(s.pending() == 2);
    CHECK(s.toggle("pack:aotc"));   // back to what is loaded: nothing pending for it, and mods.ini no longer lists it
    CHECK(slurp(root / "mods/mods.ini").find("aotc") == std::string::npos);
    CHECK(s.rows(modsui::Tab::Packs)[0].status == modsui::Status::Loaded);
    CHECK(s.pending() == 1);
    CHECK(!s.toggle("pack:nothere"));

    // ---- back warns once while something is pending, then lets go
    CHECK(s.onBack());
    CHECK(!s.onBack());
    CHECK(s.toggle("pack:hd"));   // a new change asks again
    CHECK(s.pending() == 0);
    CHECK(!s.onBack());           // nothing pending: leaves at once

    // ---- all on / all off
    CHECK(s.setAll(modsui::Tab::Packs, true) == 1);
    CHECK(s.pending() == 1);
    CHECK(s.setAll(modsui::Tab::Packs, true) == 0);
    CHECK(s.setAll(modsui::Tab::Packs, false) == 2);   // aotc off, hd back off (its pending switch undone)
    CHECK(s.setAll(modsui::Tab::Colours, true) == 0);  // no switches there

    // ---- a new scan forgets what the player switched
    s.setReport(&rep, root.string());
    CHECK(s.pending() == 0);

    // ---- no report at all
    modsui::ModsScreen e;
    e.begin("es");
    CHECK(e.rows(modsui::Tab::Packs).empty() && e.rows(modsui::Tab::Info).empty() && e.pending() == 0);
    CHECK(!e.toggle("pack:x"));

    fs::remove_all(root);
    std::printf("mods screen: %d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}
