// test_pc_host.cpp - the SDL side of the desktop features (src/app/pc_host.*) with SDL's dummy video driver: the saved bindings, the pad hub
// with no pad plugged in, the video options on a real (dummy) window, the F12 screenshot and the FPS counter.  The rules are tested without SDL
// in test_pc_input.cpp; this checks that they reach the window.
#include <SDL.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <filesystem>
#include <iterator>
#include <string>
#include <vector>

#include "app_paths.h"
#include "pc_host.h"

using namespace zengine;

static int g_fail = 0;
#define CHECK(c)                                                          \
    do {                                                                  \
        if (!(c)) {                                                       \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
            ++g_fail;                                                     \
        }                                                                 \
    } while (0)

int main() {
    SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
    SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
    std::string dirTemplate = (std::filesystem::temp_directory_path() / "zg_pchost_XXXXXX").string();
    if (!mkdtemp(dirTemplate.data())) {
        std::fprintf(stderr, "mkdtemp failed\n");
        return 2;
    }
    setenv("XDG_DATA_HOME", dirTemplate.c_str(), 1);   // the pref folder (apppaths) lands here
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_GAMECONTROLLER) != 0) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 2;
    }

    // ---- bindings file
    pchost::config() = pcin::defaults();
    pcin::setKey(pchost::config(), 0, pcin::kLP, 1, pcin::sc::N1);
    pchost::config().padId[1] = "none";
    pchost::config().axisThreshold = 9000;
    CHECK(pchost::saveConfig());
    pchost::config() = pcin::defaults();
    pchost::loadConfig();
    CHECK(pchost::config().player[0].key[pcin::kLP][1] == pcin::sc::N1 && pchost::config().padId[1] == "none" && pchost::config().axisThreshold == 9000);
    CHECK(!apppaths::prefFile("pc_input.ini").empty());

    // ---- pads: none plugged in under the dummy drivers; the hub must still poll and report nothing
    {
        pchost::PadHub hub;
        hub.openAll();
        hub.poll(pchost::config());
        CHECK(hub.held(0) == 0 && hub.held(1) == 0 && hub.held(2) == 0);
        CHECK(hub.captured() == pcin::kNoPad);
        const pchost::PadHub::Nav n = hub.navPressed();
        CHECK(!n.a && !n.b && !n.left && !n.start);
        if (hub.pads().empty()) CHECK(hub.assigned(0) == -1 && hub.assigned(1) == -1);
        hub.closeAll();
    }

    // ---- video options on a real window
    SDL_Window* win = SDL_CreateWindow("t", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 640, 360, SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE);
    SDL_Renderer* ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE) : nullptr;
    CHECK(win && ren);
    if (win && ren) {
        SDL_RenderSetLogicalSize(ren, 640, 360);
        pcin::VideoPrefs applied, want;
        want.fullscreen = false;
        want.sizeIndex = 3;   // 1600x900
        want.integerScale = true;
        pchost::applyVideo(win, ren, want, applied, true);
        int w = 0, h = 0;
        SDL_GetWindowSize(win, &w, &h);
        CHECK(w == 1600 && h == 900);
        CHECK(applied == want);
        CHECK(SDL_RenderGetIntegerScale(ren) == SDL_TRUE);
        want.sizeIndex = 1;   // 960x540
        want.integerScale = false;
        pchost::applyVideo(win, ren, want, applied, false);
        SDL_GetWindowSize(win, &w, &h);
        CHECK(w == 960 && h == 540);
        CHECK(SDL_RenderGetIntegerScale(ren) == SDL_FALSE);
        CHECK(applied == want);

        // ---- F12: the window to a PNG in <pref>/screenshots
        SDL_SetRenderDrawColor(ren, 200, 40, 90, 255);
        SDL_RenderClear(ren);
        const std::string path = pchost::saveScreenshot(ren);
        CHECK(!path.empty());
        if (!path.empty()) {
            std::ifstream in(path, std::ios::binary);
            std::vector<char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            CHECK(bytes.size() > 100);
            CHECK(bytes.size() > 8 && static_cast<unsigned char>(bytes[0]) == 0x89 && bytes[1] == 'P' && bytes[2] == 'N' && bytes[3] == 'G');
            int lw = 0, lh = 0;
            SDL_RenderGetLogicalSize(ren, &lw, &lh);
            CHECK(lw == 640 && lh == 360);   // the logical size is back after the capture
            const std::string second = pchost::saveScreenshot(ren);
            CHECK(!second.empty() && second != path);   // two shots in one second do not overwrite each other
        }
    }

    // ---- FPS counter: 60 frames of 16 ms, then it reads about 62
    {
        pchost::FpsCounter fps;
        Uint32 t = 5000;
        for (int i = 0; i < 70; ++i, t += 16) fps.frame(t);
        CHECK(fps.fps() >= 55 && fps.fps() <= 70);
    }

    if (ren) SDL_DestroyRenderer(ren);
    if (win) SDL_DestroyWindow(win);
    SDL_Quit();
    std::error_code ec;
    std::filesystem::remove_all(dirTemplate, ec);
    CHECK(!ec);
    if (g_fail) {
        std::fprintf(stderr, "%d check(s) failed\n", g_fail);
        return 1;
    }
    std::puts("pc_host: ok");
    return 0;
}
