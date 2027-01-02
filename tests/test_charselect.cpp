// Character selection integration checks. Uses the same scenes as the viewer and an offscreen renderer.
#include "charselect.h"
#include "vfs.h"

#include <cstdio>
#include <cstdlib>
#include <string>

using namespace zengine;
using namespace zengine::menu;
using Step = CharSelect::Step;
using Kind = CharSelect::Out::Kind;

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "line %d failed: %s\n", __LINE__, #expr); return 1; } ++checks; } while (0)

int main(int, char**) {
    int checks = 0;
    const char* data = std::getenv("ZDROID_TEST_DATA");
    Vfs fs;
    if (data && *data) fs.mount(data);
    if (!fs.exists("Charselect.gbs")) {
        std::puts("SKIP set ZDROID_TEST_DATA to a directory containing the game UI");
        return 77;
    }
    CHECK(SDL_Init(0) == 0);
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, 1280, 720, 32, SDL_PIXELFORMAT_RGBA32);
    CHECK(surface);
    SDL_Renderer* r = SDL_CreateSoftwareRenderer(surface);
    CHECK(r);
    SDL_RenderSetScale(r, 2, 2);
    GameUi gfx;
    gfx.attach(r, &fs);
    Localization loc;
    std::string json;
    if (fs.readText("es_loc.json", json)) loc.parseJson(json);
    CharSelect cs;
    cs.setCustomStages({{"sand", "Arena de prueba", ""}, {"palm_night", "Noche", "palm"},
                        {"palm", "Playa", ""}, {"orphan", "Huérfano", "absent"}});
    // Test the inventory as mounted before exercising the full set of variant controls.
    if (fs.exists("boardwalk_3d.lvl") || fs.exists("training_3d.lvl")) {
        CHECK(cs.load(gfx, "Charselect.gbs"));
        CHECK(cs.pickStage("boardwalk") == fs.exists("boardwalk_3d.lvl"));
        CHECK(cs.pickStage("training_stage") == fs.exists("training_3d.lvl"));
        CHECK(cs.pickStage("innsmouth_night") == fs.exists("innsmouth_night_3d.lvl"));
    }
    // A thumbnail alone must not expose a missing alternate on a partial installation.
    if (!fs.exists("innsmouth_night_3d.lvl")) {
        fs.mountOverrides({{"innsmouth_day_3d.lvl", "day.lvl"}});
        CHECK(cs.load(gfx, "Charselect.gbs"));
        CHECK(cs.pickStage("innsmouthday") && !cs.hasVariants() && !cs.pickStage("innsmouth_night"));
    }
    // The following navigation tests need the level names only. Supply missing entries
    // in the test VFS, leaving both the files on disk and the runtime filter intact.
    for (const char* file : {"innsmouth_day_3d.lvl", "innsmouth_night_3d.lvl", "arena.lvl",
                             "arena_SGCS2024.lvl", "arena_Evo.lvl", "arena_SGCS.lvl"})
        if (!fs.exists(file)) fs.mountOverrides({{file, file}});
    CHECK(cs.load(gfx, "Charselect.gbs"));
    cs.setTeamSizeLocked(false);
    cs.setPalettes({{"filia", {{"1p", ""}, {"2p", "palette-2"}}}, {"cerebella", {{"1p", ""}, {"2p", "palette-B"}}}});
    int ms = 0;
    bool dual = false;
    auto step = [&](Input in = Input{}) {
        in.second.connected = dual;
        ms += 17;
        return cs.update(in, ms);
    };
    auto tap = [&](int x, int y) {
        Input in;
        in.released = true;
        in.mx = in.pmx = x;
        in.my = in.pmy = y;
        return step(in);
    };
    auto draw = [&](const char* label) {
        (void)label;
        for (int f = 0; f < 50; ++f) step();
        SDL_RenderClear(r);
        cs.draw(gfx, loc, "es", ms, "Charselect.gbs");
    };
    Input ok, back, up, right, tab;
    ok.enter = back.back = up.keyUp = right.right = tab.tab = true;
    cs.enterAt(ms, false, Step::Size, true);
    draw("size");
    CHECK(cs.step() == Step::Size && cs.player() == 0);
    CHECK(tap(509, 246).kind == Kind::None);
    tap(175, 246);
    CHECK(cs.teamSize() == 3);
    tap(175, 246);
    CHECK(cs.step() == Step::Fighter && cs.pickName("cerebella"));
    CHECK(tap(282, 175).kind == Kind::Moved && cs.cursorName() == "filia");
    const int previewStart = ms;
    step(tab);
    draw("first");
    tap(282, 175);
    CHECK(cs.team(0).size() == 1 && cs.team(0)[0].pal == "palette-2");
    CHECK(cs.team(0)[0].idleStart == previewStart);
    CHECK(cs.step() == Step::Fighter && cs.cursorName() == "filia");
    CHECK(step(ok).kind == Kind::Duplicate && cs.team(0).size() == 1);
    CHECK(cs.pickName("beowulf"));
    step(ok);
    CHECK(cs.team(0).size() == 2 && cs.team(0)[1].name == "beowulf");
    CHECK(cs.pickName("squigly"));
    draw("third");
    step(back);
    CHECK(cs.team(0).size() == 1 && cs.cursorName() == "beowulf" && cs.teamSize() == 3);
    step(ok);
    CHECK(cs.pickName("squigly"));
    step(ok);
    CHECK(cs.player() == 1 && cs.step() == Step::Size && cs.team(0).size() == 3);
    draw("p2size");
    step(back);
    CHECK(cs.player() == 0 && cs.team(0).size() == 2 && cs.cursorName() == "squigly");
    step(ok);
    CHECK(tap(130,246).kind == Kind::None);
    tap(509,246);
    tap(509,246);
    CHECK(cs.step() == Step::Fighter && cs.teamSize() == 2);
    CHECK(cs.pickName("robofortune"));
    draw("p2");
    step(ok);
    CHECK(cs.team(1).size() == 1 && cs.team(0).size() == 3);
    CHECK(cs.pickName("marie"));
    step(ok);
    CHECK(cs.step() == Step::Stage && cs.team(1).size() == 2);
    CHECK(cs.pickStage("random") && !cs.hasVariants());
    draw("random");
    CHECK(tap(320,329).kind == Kind::None);
    CHECK(cs.pickStage("Innsmouth_Day") && cs.hasVariants());
    draw("day");
    CHECK(tap(320,329).kind == Kind::Moved && cs.stageId() == "innsmouth_night");
    draw("night");
    CHECK(tap(310,175).stage == "innsmouth_night");
    CHECK(cs.pickStage("innsmouth_night_3d") && cs.stageId() == "innsmouth_night");
    CHECK(step(up).kind == Kind::Moved && cs.stageId() == "innsmouthday");
    step(right);
    CHECK(cs.stageId() != "innsmouth_night");
    CHECK(cs.pickStage("arena") && cs.hasVariants());
    CHECK(tap(320,329).kind == Kind::Moved && cs.stageId() == "arena_SGCS2024");
    draw("arena");
    CHECK(tap(320,279).kind == Kind::Moved && cs.stageId() == "arena_Evo");
    CHECK(step(ok).stage == "arena_Evo");
    CHECK(cs.pickStage("sand") && !cs.hasVariants());
    CHECK(tap(320,329).kind == Kind::None && step(up).kind == Kind::None);
    CHECK(tap(320,279).kind == Kind::None);
    CHECK(cs.pickStage("orphan") && !cs.hasVariants());
    draw("custom");
    CHECK(cs.pickStage("palm") && cs.hasVariants());
    CHECK(tap(320,329).kind == Kind::Moved && cs.stageId() == "palm_night");
    CHECK(tap(320,200).stage == "palm_night");
    cs.changeStage(ms, "arena_SGCS");
    CHECK(cs.step() == Step::Stage && cs.stageId() == "arena_SGCS" && cs.team(1).size() == 2);
    step(back);
    CHECK(cs.step() == Step::Fighter && cs.team(0).size() == 3 && cs.team(1).size() == 1);
    draw("undo");
    step(ok);
    CHECK(cs.step() == Step::Stage && step(ok).stage == "arena_SGCS");

    dual = true;
    cs.enterAt(ms, false, Step::Size, true);
    Input both = ok;
    both.second.confirm = true;
    step(both);
    CHECK(cs.sideStep(0) == Step::Fighter && cs.sideStep(1) == Step::Fighter);
    CHECK(cs.pickName("robofortune"));
    draw("same");
    Input p2;
    p2.second.left = true;
    step(p2);
    CHECK(cs.cursorName(0) == "robofortune" && cs.cursorName(1) != cs.cursorName(0));
    draw("dual");
    step(both);
    CHECK(cs.step() == Step::Stage && cs.team(0).size() == 1 && cs.team(1).size() == 1);
    p2 = {};
    p2.second.back = true;
    step(p2);
    CHECK(cs.team(0).size() == 1 && cs.team(1).empty());
    dual = false;
    CHECK(step(ok).kind == Kind::Step && cs.step() == Step::Stage);

    dual = true;
    cs.enterAt(ms, false, Step::Size, true);
    Input grow = right;
    grow.second.right = true;
    step(grow);
    step(grow);
    step(both);
    for (int i = 0; i < 3; ++i) {
        if (i) step(grow);
        step(both);
        CHECK(int(cs.team(0).size()) == i + 1 && int(cs.team(1).size()) == i + 1);
    }
    CHECK(cs.step() == Step::Stage);
    draw("all");
    step(back);
    CHECK(cs.team(1).size() == 3 && cs.team(0).size() == 2);
    CHECK(step(ok).kind == Kind::Step && cs.step() == Step::Stage);
    dual = false;

    cs.enterAt(ms, false, Step::Size, true);
    step(right);
    step(ok);
    CHECK(!cs.loadTeam({{"filia",""}, {"filia",""}}));
    CHECK(cs.loadTeam({{"filia","palette-2"}, {"beowulf",""}}));
    step();
    CHECK(cs.team(0).size() == 2 && cs.team(0)[0].pal == "palette-2" && cs.player() == 1);
    cs.enterAt(ms, false, Step::Size);
    step(right);
    step(right);
    step(ok);
    for (int i = 0; i < 3; ++i) {
        CHECK(cs.pickName("random"));
        step(ok);
    }
    const auto& t = cs.team(0);
    CHECK(cs.step() == Step::Stage && t.size() == 3);
    CHECK(t[0].name != t[1].name && t[0].name != t[2].name && t[1].name != t[2].name);
    cs.enter(ms, true);
    CHECK(cs.step() == Step::Fighter && cs.team(0).empty() && cs.team(1).empty());
    cs.setLocked({"filia"});
    CHECK(cs.pickName("filia") && step(ok).kind == Kind::Locked);
    CHECK(cs.pickName("beowulf") && step(ok).kind == Kind::Confirm && cs.step() != Step::Stage);
    cs.releaseCustom();
    gfx.reset();
    SDL_DestroyRenderer(r);
    SDL_FreeSurface(surface);
    SDL_Quit();
    std::printf("Character select: %d checks passed\n", checks);
    return 0;
}
