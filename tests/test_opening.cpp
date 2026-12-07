// test_opening.cpp - the loader's opening (src/app/opening.*): the timeline (what is on screen at a given millisecond), the embedded slides
// decoding into textures, the "slide started" signal the sound hangs on, jumping / skipping, and what the draw puts on a software surface.
#include <SDL.h>

#include <cstdio>
#include <vector>

#include "opening.h"

using namespace zengine;

static int g_fail = 0, g_n = 0;
#define CHECK(c)                                                \
    do {                                                        \
        ++g_n;                                                  \
        if (!(c)) {                                             \
            ++g_fail;                                           \
            std::printf("  FAIL line %d: %s\n", __LINE__, #c);  \
        }                                                       \
    } while (0)

struct Shot {
    int dark = 0, white = 0, black = 0, other = 0;   // pixel counts
};

static Shot shot(SDL_Renderer* r, const Opening& op) {
    SDL_RenderSetLogicalSize(r, 640, 360);
    op.draw(r);
    std::vector<uint8_t> px(640 * 360 * 4);
    SDL_RenderReadPixels(r, nullptr, SDL_PIXELFORMAT_RGBA32, px.data(), 640 * 4);
    Shot s;
    for (size_t i = 0; i < px.size(); i += 4) {
        const int a = px[i], b = px[i + 1], c = px[i + 2];
        if (a == 255 && b == 255 && c == 255) ++s.white;
        else if (a == 0 && b == 0 && c == 0) ++s.black;
        else if (a < 90 && b < 90 && c < 90) ++s.dark;
        else ++s.other;
    }
    return s;
}

int main() {
    using namespace opening;

    // ---- the timeline
    const int n = slideCount();
    CHECK(n >= 1);
    int sum = kLeadMs + kTailMs + kGapMs * (n - 1);
    for (int i = 0; i < n; ++i) sum += 2 * kFadeMs + holdMs(i);
    CHECK(totalMs() == sum);
    CHECK(slideStartMs(0) == kLeadMs);
    for (int i = 1; i < n; ++i) CHECK(slideStartMs(i) == slideStartMs(i - 1) + 2 * kFadeMs + holdMs(i - 1) + kGapMs);

    Frame f = frameAt(0);
    CHECK(f.slide == -1 && f.backdrop == 0.0f);
    f = frameAt(kLeadMs / 2);
    CHECK(f.slide == -1 && f.backdrop > 0.0f && f.backdrop < 1.0f);
    for (int i = 0; i < n; ++i) {
        const int a = slideStartMs(i);
        f = frameAt(a);
        CHECK(f.slide == i && f.alpha == 0.0f && f.backdrop == 1.0f);
        f = frameAt(a + kFadeMs / 2);
        CHECK(f.slide == i && f.alpha > 0.0f && f.alpha < 1.0f);
        f = frameAt(a + kFadeMs + holdMs(i) / 2);
        CHECK(f.slide == i && f.alpha == 1.0f);
        f = frameAt(a + 2 * kFadeMs + holdMs(i) - kFadeMs / 2);
        CHECK(f.slide == i && f.alpha > 0.0f && f.alpha < 1.0f);
        if (i + 1 < n) {
            f = frameAt(a + 2 * kFadeMs + holdMs(i) + kGapMs / 2);
            CHECK(f.slide == -1 && f.backdrop == 1.0f);   // bare white between two slides
        }
    }
    f = frameAt(totalMs());
    CHECK(f.slide == -1 && f.backdrop == 0.0f);
    f = frameAt(totalMs() + 5000);
    CHECK(f.slide == -1 && f.backdrop == 0.0f);

    // ---- the signal for the sound: one per slide, a jump does not replay the earlier ones
    {
        Opening op;
        op.begin();
        CHECK(op.takeStarted() == -1 && op.timeMs() == 0);
        op.update(kLeadMs);
        CHECK(op.takeStarted() == 0);
        CHECK(op.takeStarted() == -1);
        if (n >= 3) {
            op.update(slideStartMs(2) - kLeadMs);   // a long frame crossed two starts: the latest is reported once
            CHECK(op.takeStarted() == 2);
            CHECK(op.takeStarted() == -1);
        }
        op.begin(slideStartMs(n - 1) + 10);
        CHECK(op.takeStarted() == -1);
        CHECK(!op.finished());
        op.skip();
        CHECK(op.finished());
        op.begin();
        CHECK(!op.finished() && op.timeMs() == 0);
        op.begin(-50);
        CHECK(op.timeMs() == 0);
    }

    // ---- the slides really decode, and the picture is what the timeline says
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::printf("SDL_Init: %s (the pixel checks are skipped)\n", SDL_GetError());
    } else {
        SDL_Surface* surf = SDL_CreateRGBSurfaceWithFormat(0, 640, 360, 32, SDL_PIXELFORMAT_RGBA32);
        SDL_Renderer* r = surf ? SDL_CreateSoftwareRenderer(surf) : nullptr;
        CHECK(r != nullptr);
        if (r) {
            Opening op;
            CHECK(!op.ok());
            CHECK(op.load(r) && op.ok());
            op.begin(0);
            Shot s = shot(r, op);
            CHECK(s.black == 640 * 360);                         // t = 0: black, the white has not come in yet
            op.begin(slideStartMs(0) - kGapMs / 2 > kLeadMs ? slideStartMs(0) - 1 : kLeadMs);
            s = shot(r, op);
            CHECK(s.white == 640 * 360);                         // the white is in and the first slide has not started to show
            for (int i = 0; i < n; ++i) {
                op.begin(slideStartMs(i) + kFadeMs + holdMs(i) / 2);
                s = shot(r, op);
                std::printf("  slide %d: %d dark, %d other, %d white\n", i, s.dark, s.other, s.white);
                CHECK(s.dark + s.other > 1500);                  // there is a drawing on it
                CHECK(s.white > 20000);                          // ... on white
                CHECK(s.black < 640 * 360 / 4);                  // (the text is pure black, but never a quarter of the picture)
            }
            op.begin(totalMs());
            s = shot(r, op);
            CHECK(s.black == 640 * 360);                         // the end: back to black for the warning
            op.reset();
            CHECK(!op.ok());
            SDL_DestroyRenderer(r);
        }
        if (surf) SDL_FreeSurface(surf);
        SDL_Quit();
    }

    std::printf("%d checks, %d failed\n", g_n, g_fail);
    return g_fail ? 1 : 0;
}
