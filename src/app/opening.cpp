// opening.cpp - see opening.h.
#include "opening.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "opening_slides.h"
#include "png_read.h"

namespace zengine {

namespace opening {

namespace {
float smooth(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3 - 2 * x);
}
int slideMs(int i) { return 2 * kFadeMs + kHoldMs[i]; }
}  // namespace

int slideCount() { return kSlideCount; }
int holdMs(int slide) { return slide >= 0 && slide < kSlideCount ? kHoldMs[slide] : 0; }

int slideStartMs(int slide) {
    int t = kLeadMs;
    for (int i = 0; i < slide && i < kSlideCount; ++i) t += slideMs(i) + kGapMs;
    return t;
}

int totalMs() {
    if (kSlideCount <= 0) return 0;
    return slideStartMs(kSlideCount - 1) + slideMs(kSlideCount - 1) + kTailMs;
}

Frame frameAt(int tMs) {
    Frame f;
    const int total = totalMs();
    if (total <= 0) return f;
    f.backdrop = smooth(static_cast<float>(tMs) / kLeadMs) * smooth(static_cast<float>(total - tMs) / kTailMs);
    for (int i = 0; i < kSlideCount; ++i) {
        const int a = slideStartMs(i), len = slideMs(i);
        if (tMs < a || tMs >= a + len) continue;
        const int local = tMs - a;
        f.slide = i;
        f.alpha = local < kFadeMs ? smooth(static_cast<float>(local) / kFadeMs)
                  : local >= len - kFadeMs ? smooth(static_cast<float>(len - local) / kFadeMs)
                                           : 1.0f;
        break;
    }
    return f;
}

}  // namespace opening

namespace {
std::vector<uint8_t> unbase64(const char* s) {
    static int8_t tab[256];
    static bool init = false;
    if (!init) {
        std::memset(tab, -1, sizeof tab);
        const char* al = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        for (int i = 0; i < 64; ++i) tab[static_cast<uint8_t>(al[i])] = static_cast<int8_t>(i);
        init = true;
    }
    std::vector<uint8_t> out;
    uint32_t acc = 0;
    int bits = 0;
    for (; *s; ++s) {
        const int v = tab[static_cast<uint8_t>(*s)];
        if (v < 0) continue;   // padding
        acc = (acc << 6) | static_cast<uint32_t>(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<uint8_t>((acc >> bits) & 0xFF));
        }
    }
    return out;
}
}  // namespace

void Opening::reset() {
    for (SDL_Texture* t : tex_)
        if (t) SDL_DestroyTexture(t);
    tex_.clear();
    tried_ = false;
}

bool Opening::load(SDL_Renderer* r) {
    if (ok()) return true;
    if (tried_ || !r) return false;
    tried_ = true;
    std::vector<SDL_Texture*> made;
    for (int i = 0; i < opening::kSlideCount; ++i) {
        const std::vector<uint8_t> bytes = unbase64(opening::kSlides[i]);
        PngImage im;
        std::string err;
        SDL_Texture* t = nullptr;
        if (decodePng(bytes.data(), bytes.size(), im, &err) && im.w == opening::kCanvasW && im.h == opening::kCanvasH)
            t = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, im.w, im.h);
        if (!t) {
            std::fprintf(stderr, "opening: slide %d refused (%s)\n", i, err.empty() ? SDL_GetError() : err.c_str());
            for (SDL_Texture* m : made) SDL_DestroyTexture(m);
            return false;
        }
        SDL_UpdateTexture(t, nullptr, im.rgba.data(), im.w * 4);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
        made.push_back(t);
    }
    tex_ = std::move(made);
    return true;
}

void Opening::begin(int atMs) {
    t_ = std::max(0, atMs);
    announced_ = -1;
    // a jump into the middle of a slide does not play the sound of the ones before it
    for (int i = 0; i < opening::slideCount(); ++i)
        if (opening::slideStartMs(i) <= t_) announced_ = i;
}

int Opening::takeStarted() {
    int started = -1;
    for (int i = announced_ + 1; i < opening::slideCount(); ++i)
        if (opening::slideStartMs(i) <= t_) started = i;
    if (started >= 0) announced_ = started;
    return started;
}

void Opening::draw(SDL_Renderer* r) const {
    const opening::Frame f = opening::frameAt(t_);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
    const SDL_Rect all{0, 0, 640, 360};
    SDL_RenderFillRect(r, &all);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, 255, 255, 255, static_cast<Uint8>(255 * f.backdrop + 0.5f));
    SDL_RenderFillRect(r, &all);
    if (f.slide >= 0 && f.slide < static_cast<int>(tex_.size()) && tex_[static_cast<size_t>(f.slide)]) {
        SDL_Texture* t = tex_[static_cast<size_t>(f.slide)];
        SDL_SetTextureAlphaMod(t, static_cast<Uint8>(255 * f.alpha * f.backdrop + 0.5f));
        SDL_RenderCopy(r, t, nullptr, &all);
    }
}

}  // namespace zengine
