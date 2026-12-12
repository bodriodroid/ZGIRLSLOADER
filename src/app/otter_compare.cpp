// otter_compare.cpp - see otter_compare.h.
#include "otter_compare.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <vector>

#include "art.h"
#include "game_ui.h"
#include "otter_host.h"
#include "otter_list.h"

namespace zengine {
namespace fs = std::filesystem;

namespace {

constexpr int kW = 1280, kH = 720;
constexpr int kThreshold = 8;   // a pixel counts as different above this (0..255) on its worst channel

struct Spec {
    std::string scene, view, anim;
    int tick = -1;
};

Spec parseSpec(const std::string& s) {
    Spec out;
    std::vector<std::string> parts;
    size_t from = 0;
    while (true) {
        const size_t c = s.find(':', from);
        parts.push_back(s.substr(from, c == std::string::npos ? std::string::npos : c - from));
        if (c == std::string::npos) break;
        from = c + 1;
    }
    out.scene = parts[0];
    if (parts.size() > 1) out.view = parts[1];
    if (parts.size() > 2) out.anim = parts[2];
    if (parts.size() > 3 && !parts[3].empty()) out.tick = std::max(0, std::atoi(parts[3].c_str()));
    return out;
}

// The animation that carries the picture: the longest one that is not a transition.
const GbsAnim* longAnim(const GbsSceneView& v) {
    const GbsAnim* best = nullptr;
    for (const GbsAnim& a : v.anims) {
        if (a.name == "OnActivate" || a.name == "OnDeactivate") continue;
        if (!best || a.length > best->length) best = &a;
    }
    return best;
}

std::string safe(std::string s) {
    for (char& c : s)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_')) c = '_';
    return s;
}

// 2x2 box downsample of a kW x kH RGBA image into `dst` (a row of `rowW` pixels, the panel starts at column `px`).
void downscaleInto(const std::vector<uint8_t>& src, std::vector<uint8_t>& dst, int rowW, int px) {
    for (int y = 0; y < kH / 2; ++y)
        for (int x = 0; x < kW / 2; ++x)
            for (int c = 0; c < 4; ++c) {
                int sum = 0;
                for (int dy = 0; dy < 2; ++dy)
                    for (int dx = 0; dx < 2; ++dx) sum += src[(static_cast<size_t>(y * 2 + dy) * kW + static_cast<size_t>(x * 2 + dx)) * 4 + static_cast<size_t>(c)];
                dst[(static_cast<size_t>(y) * static_cast<size_t>(rowW) + static_cast<size_t>(px + x)) * 4 + static_cast<size_t>(c)] = static_cast<uint8_t>(sum / 4);
            }
}

struct Stats {
    double pctDiff = 0;   // share of pixels that differ
    double meanAbs = 0;   // mean |difference| over the colour channels, 0..255
    int x0 = kW, y0 = kH, x1 = -1, y1 = -1;
};

Stats measure(const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, std::vector<uint8_t>& diffOut) {
    Stats st;
    long long bad = 0;
    double sum = 0;
    diffOut.assign(a.size(), 255);
    for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x) {
            const size_t i = (static_cast<size_t>(y) * kW + static_cast<size_t>(x)) * 4;
            int worst = 0;
            for (size_t c = 0; c < 3; ++c) {
                const int d = std::abs(static_cast<int>(a[i + c]) - static_cast<int>(b[i + c]));
                worst = std::max(worst, d);
                sum += d;
                diffOut[i + c] = static_cast<uint8_t>(std::min(255, d * 4));
            }
            if (worst > kThreshold) {
                ++bad;
                st.x0 = std::min(st.x0, x);
                st.y0 = std::min(st.y0, y);
                st.x1 = std::max(st.x1, x);
                st.y1 = std::max(st.y1, y);
            }
        }
    st.pctDiff = 100.0 * static_cast<double>(bad) / (static_cast<double>(kW) * kH);
    st.meanAbs = sum / (3.0 * kW * kH);
    return st;
}

bool grab(SDL_Renderer* ren, std::vector<uint8_t>& px) {
    px.resize(static_cast<size_t>(kW) * kH * 4);
    return SDL_RenderReadPixels(ren, nullptr, SDL_PIXELFORMAT_RGBA32, px.data(), kW * 4) == 0;
}

struct Pair {
    std::string view, anim;
    int length = 0;
};

struct OurCue {
    int t = 0;
    std::string sound;
    float volume = 1;
};

}  // namespace

int runOtterCompare(const Vfs& vfs, SDL_Renderer* ren, const std::string& specText, const std::string& outDir) {
    const Spec spec = parseSpec(specText);
    if (spec.scene.empty()) {
        std::fprintf(stderr, "otter-compare: give a scene, e.g. FrontCredits.gbs:Credits\n");
        return 3;
    }
    std::vector<uint8_t> bytes;
    if (!vfs.read(spec.scene, bytes)) {
        std::fprintf(stderr, "otter-compare: %s is not in the mounted data\n", spec.scene.c_str());
        return 3;
    }

    GameUi gui;
    gui.attach(ren, &vfs);
    if (!gui.loadScene(spec.scene) || !gui.scene()) {
        std::fprintf(stderr, "otter-compare: our reader cannot parse %s\n", spec.scene.c_str());
        return 3;
    }
    const GbsScene* sc = gui.scene();

    OtterHost host;
    host.init(ren, [&gui](const std::string& p) {
        std::string n = p;
        for (char& c : n)
            if (c == '\\') c = '/';
        return gui.texture(n);
    }, kW, kH);
    if (!host.loadScene(bytes)) {
        std::fprintf(stderr, "otter-compare: the real OtterUI refused %s: %s\n", spec.scene.c_str(), host.error().c_str());
        return 3;
    }

    std::vector<Pair> todo;
    for (const GbsSceneView& v : sc->views) {
        if (!spec.view.empty() && v.name != spec.view) continue;
        const GbsAnim* a = spec.anim.empty() ? longAnim(v) : v.anim(spec.anim);
        if (!a) {
            if (!spec.view.empty()) std::fprintf(stderr, "otter-compare: view %s has no animation %s\n", v.name.c_str(), spec.anim.c_str());
            continue;
        }
        todo.push_back(Pair{v.name, a->name, std::max(1, a->length)});
    }
    if (todo.empty()) {
        std::fprintf(stderr, "otter-compare: nothing to compare in %s\n", spec.scene.c_str());
        return 3;
    }
    if (!outDir.empty()) fs::create_directories(outDir);

    SDL_Texture* target = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, kW, kH);
    if (!target) {
        std::fprintf(stderr, "otter-compare: SDL_CreateTexture: %s\n", SDL_GetError());
        return 2;
    }
    SDL_RenderSetLogicalSize(ren, 0, 0);
    SDL_SetRenderTarget(ren, target);

    int rc = 0;
    std::printf("otter-compare: %s, %zu frame(s); a pixel counts as different above %d/255 on its worst channel\n", spec.scene.c_str(), todo.size(),
                kThreshold);
    for (const Pair& pr : todo) {
        const GbsSceneView* v = sc->view(pr.view);
        const int tick = spec.tick >= 0 ? std::min(spec.tick, pr.length) : pr.length / 2;

        // real side: activate the view (it plays its OnActivate itself), start the long animation, advance `tick` frames
        host.deactivateAll();
        host.takeCues();
        host.activateView(pr.view);
        host.playAnimation(pr.view, pr.anim);
        // our side: the same thing with the app's player
        GbsAnimPlayer player;
        player.bind(v);
        player.play("OnActivate");
        player.play(pr.anim);

        std::vector<OurCue> realCues, oursCues;   // (the tick each side fired its cue at)
        for (int t = 0; t < tick; ++t) {
            host.update(1.0f);
            player.tick();
            for (const OtterHost::Cue& c : host.takeCues()) realCues.push_back(OurCue{t + 1, c.sound, c.volume});
        }
        for (const GbsSoundCue& c : player.takeCues()) oursCues.push_back(OurCue{c.t, sc->soundName(c.soundId), c.volume});

        std::vector<uint8_t> real, ours, diff;
        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);
        host.draw(0, 0, 1);
        if (!grab(ren, real)) {
            std::fprintf(stderr, "otter-compare: SDL_RenderReadPixels: %s\n", SDL_GetError());
            rc = 2;
            break;
        }
        const int realBatches = host.lastBatchCount();

        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);
        gui.loadScene(spec.scene);
        gui.setViewport(0, 0, 1);
        gui.setJapanese(false);
        const bool prevPivot = gui.otterPivot();
        gui.setOtterPivot(true);
        gui.setAnimPlayer(&player);
        gui.drawView(*v, [](const GbsNode&, NodeState&) {});
        gui.setAnimPlayer(nullptr);
        gui.setOtterPivot(prevPivot);
        if (!grab(ren, ours)) {
            std::fprintf(stderr, "otter-compare: SDL_RenderReadPixels: %s\n", SDL_GetError());
            rc = 2;
            break;
        }

        const Stats st = measure(real, ours, diff);
        std::printf("otter-compare: %-26s %-14s tick %4d/%-4d  differ %6.2f%%  mean err %6.3f  real batches %d", pr.view.c_str(), pr.anim.c_str(), tick,
                    pr.length, st.pctDiff, st.meanAbs, realBatches);
        if (st.x1 >= 0) std::printf("  box (%d,%d)-(%d,%d)", st.x0, st.y0, st.x1, st.y1);
        std::printf("\n");
        std::printf("otter-compare:   cues real %zu / ours %zu", realCues.size(), oursCues.size());
        for (const OurCue& c : realCues) std::printf("  [real t%d %s %.0f%%]", c.t, c.sound.c_str(), static_cast<double>(c.volume) * 100);
        for (const OurCue& c : oursCues) std::printf("  [ours t%d %s %.0f%%]", c.t, c.sound.c_str(), static_cast<double>(c.volume) * 100);
        std::printf("\n");

        const int pw = kW / 2, ph = kH / 2;
        std::vector<uint8_t> sheet(static_cast<size_t>(pw) * 3 * static_cast<size_t>(ph) * 4, 255);
        downscaleInto(real, sheet, pw * 3, 0);
        downscaleInto(ours, sheet, pw * 3, pw);
        downscaleInto(diff, sheet, pw * 3, pw * 2);
        const std::string name = safe(spec.scene) + "_" + safe(pr.view) + "_" + std::to_string(tick) + ".png";
        const std::vector<uint8_t> png = encodePngRgba(sheet.data(), pw * 3, ph);
        if (std::FILE* f = std::fopen((fs::path(outDir.empty() ? "." : outDir) / name).string().c_str(), "wb")) {
            std::fwrite(png.data(), 1, png.size(), f);
            std::fclose(f);
        }
    }
    SDL_SetRenderTarget(ren, nullptr);
    SDL_DestroyTexture(target);
    return rc;
}

int runOtterListDemo(const Vfs& vfs, SDL_Renderer* ren, const std::string& outDir) {
    OtterList list;
    if (!list.open(vfs, ren, "Options", "Controls")) {
        std::fprintf(stderr, "otter-list-demo: %s\n", list.error().c_str());
        return 3;
    }
    SDL_Texture* target = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, kW, kH);
    if (!target) {
        std::fprintf(stderr, "otter-list-demo: SDL_CreateTexture: %s\n", SDL_GetError());
        return 2;
    }
    SDL_RenderSetLogicalSize(ren, 0, 0);
    SDL_SetRenderTarget(ren, target);
    if (!outDir.empty()) fs::create_directories(outDir);

    using Row = OtterList::Row;
    std::vector<Row> rows;
    const char* names[] = {"Up", "Down", "Left", "Right", "Light Punch", "Medium Punch", "Heavy Punch", "Light Kick", "Medium Kick", "Heavy Kick", "Start",
                           "Restore defaults", "Back"};
    const char* keys[] = {"W", "S", "A", "D", "J", "K", "L", "U", "I", "O", "Return"};
    for (int i = 0; i < 11; ++i) {
        Row r;
        r.label = names[i];
        r.value = keys[i];
        r.left = i % 3 != 0;
        r.right = true;
        rows.push_back(r);
    }
    for (int i = 11; i < 13; ++i) {
        Row r;
        r.kind = Row::Kind::Action;
        r.label = names[i];
        rows.push_back(r);
    }
    struct Shot {
        int selected, scroll;
        bool editing, listening;
        int rowsN;
    };
    const Shot shots[] = {{0, 0, false, false, 11}, {3, 0, true, true, 11}, {12, 0, false, false, 13}, {1, 0, false, false, 13}};
    int rc = 0;
    for (size_t n = 0; n < sizeof(shots) / sizeof(shots[0]); ++n) {
        const Shot& sh = shots[n];
        list.setRows(std::vector<Row>(rows.begin(), rows.begin() + sh.rowsN));
        list.setSelected(sh.selected);
        list.setEditing(sh.editing);
        list.setListening(sh.listening);
        for (int t = 0; t < 90; ++t) list.update(16);
        SDL_SetRenderDrawColor(ren, 20, 20, 28, 255);
        SDL_RenderClear(ren);
        list.draw(0, 0, 1);
        std::vector<uint8_t> px;
        if (!grab(ren, px)) {
            std::fprintf(stderr, "otter-list-demo: SDL_RenderReadPixels: %s\n", SDL_GetError());
            rc = 2;
            break;
        }
        float x = 0, y = 0, w = 0, h = 0;
        const bool have = list.rowRect(sh.selected, x, y, w, h);
        std::printf("otter-list-demo: shot %zu  batches %d  selected row %d at (%.0f,%.0f) %.0fx%.0f%s  first %d\n", n, list.lastBatchCount(), sh.selected,
                    static_cast<double>(x), static_cast<double>(y), static_cast<double>(w), static_cast<double>(h), have ? "" : " (not visible)",
                    list.firstVisible());
        const std::vector<uint8_t> png = encodePngRgba(px.data(), kW, kH);
        if (std::FILE* f = std::fopen((fs::path(outDir.empty() ? "." : outDir) / ("otter_list_" + std::to_string(n) + ".png")).string().c_str(), "wb")) {
            std::fwrite(png.data(), 1, png.size(), f);
            std::fclose(f);
        }
    }
    SDL_SetRenderTarget(ren, nullptr);
    SDL_DestroyTexture(target);
    list.close();
    return rc;
}

}  // namespace zengine
