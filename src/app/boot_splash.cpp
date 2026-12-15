// boot_splash.cpp - see boot_splash.h
#include "boot_splash.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "boot_logo.h"
#include "image_any.h"
#include "original_logo.h"

namespace zengine {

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

void BootLogo::reset() {
    if (tex_) SDL_DestroyTexture(tex_);
    tex_ = nullptr;
    tried_ = false;
}

bool BootLogo::load(SDL_Renderer* r) {
    if (tex_) return true;
    if (tried_ || !r) return false;
    tried_ = true;
    using namespace bootlogo;
    const std::vector<uint8_t> rle = unbase64(kAlphaB64);
    const std::vector<uint8_t> patch = unbase64(kPatchB64);
    std::vector<uint8_t> px(static_cast<size_t>(kCanvasW) * kCanvasH * 4, 0);   // white, alpha from the plane
    auto put = [&](size_t idx, uint8_t level, size_t run) {
        const uint8_t a = static_cast<uint8_t>(level * 17);
        for (size_t k = 0; k < run && idx + k < static_cast<size_t>(kW) * kH; ++k) {
            const size_t i = idx + k;
            const int x = kX + static_cast<int>(i % kW), y = kY + static_cast<int>(i / kW);
            uint8_t* p = &px[(static_cast<size_t>(y) * kCanvasW + x) * 4];
            p[0] = p[1] = p[2] = 255;
            p[3] = a;
        }
    };
    size_t at = 0;
    for (size_t i = 0; i < rle.size() && at < static_cast<size_t>(kW) * kH;) {
        const uint8_t b = rle[i++];
        const uint8_t level = b >> 4;
        size_t run = b & 15;
        if (run == 15) {
            size_t extra = 0;
            int sh = 0;
            while (i < rle.size()) {
                const uint8_t e = rle[i++];
                extra |= static_cast<size_t>(e & 0x7F) << sh;
                sh += 7;
                if (!(e & 0x80)) break;
            }
            run = 15 + extra;
        }
        if (level) put(at, level, run);
        at += run;
    }
    if (patch.size() >= static_cast<size_t>(kPatchW) * kPatchH * 4) {   // the coloured pixels (the little face): copied as they are
        for (int y = 0; y < kPatchH; ++y)
            for (int x = 0; x < kPatchW; ++x) {
                const uint8_t* s = &patch[(static_cast<size_t>(y) * kPatchW + x) * 4];
                uint8_t* d = &px[(static_cast<size_t>(kPatchY + y) * kCanvasW + (kPatchX + x)) * 4];
                std::memcpy(d, s, 4);
            }
    }
    tex_ = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, kCanvasW, kCanvasH);
    if (!tex_) return false;
    SDL_UpdateTexture(tex_, nullptr, px.data(), kCanvasW * 4);
    SDL_SetTextureBlendMode(tex_, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(tex_, SDL_ScaleModeLinear);
    return true;
}

void BootLogo::draw(SDL_Renderer* r, int x, int y, int w, int h, Uint8 alpha, SDL_Color tint) const {
    if (!tex_) return;
    SDL_SetTextureColorMod(tex_, tint.r, tint.g, tint.b);
    SDL_SetTextureAlphaMod(tex_, alpha);
    const SDL_Rect dst{x, y, w, h};
    SDL_RenderCopy(r, tex_, nullptr, &dst);
}

bool EmblemLogo::load(SDL_Renderer* r) {
    if (tex_) return true;
    if (tried_ || !r) return false;
    tried_ = true;
    DdsImage img;
    if (!decodeImageAny(unbase64(originallogo::kHeartPngB64), img) || img.empty()) return false;
    tex_ = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, img.width, img.height);
    if (!tex_) return false;
    SDL_UpdateTexture(tex_, nullptr, img.rgba.data(), img.width * 4);
    SDL_SetTextureBlendMode(tex_, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(tex_, SDL_ScaleModeLinear);
    w_ = img.width;
    h_ = img.height;
    return true;
}

void EmblemLogo::reset() {
    if (tex_) SDL_DestroyTexture(tex_);
    tex_ = nullptr;
    w_ = h_ = 0;
    tried_ = false;
}

void EmblemLogo::draw(SDL_Renderer* r, int cx, int cy, int boxH, int timeMs, Uint8 alpha) const {
    if (!tex_ || h_ <= 0) return;
    const double ph = std::fmod(timeMs, 1300.0) / 1300.0;   // lub - dub
    const double beat = std::exp(-std::pow((ph - 0.10) / 0.055, 2)) + 0.65 * std::exp(-std::pow((ph - 0.30) / 0.055, 2));
    const double hh = boxH * (1.0 + 0.055 * beat);
    const double ww = hh * w_ / h_;
    const SDL_Rect dst{static_cast<int>(cx - ww / 2), static_cast<int>(cy - hh / 2), static_cast<int>(ww), static_cast<int>(hh)};
    SDL_SetTextureAlphaMod(tex_, alpha);
    SDL_RenderCopy(r, tex_, nullptr, &dst);
}

void drawOriginalBackdrop(Ui& ui, int timeMs) {
    ui.fill(Rect{0, 0, 640, 360}, Col{5, 5, 7, 255});
    const int pulse = 12 + static_cast<int>(4 * std::sin(timeMs / 650.0));
    for (int i = 0; i < 6; ++i) ui.disc(320, 150, 230 - i * 32, 100 - i * 12, Col{150, 18, 26, static_cast<uint8_t>(pulse)});
}

void drawWineBackdrop(Ui& ui, int timeMs) {
    constexpr int kW = 640, kH = 360;
    for (int y = 0; y < kH; y += 2) {
        const double t = y / static_cast<double>(kH);
        const double glow = 0.5 + 0.5 * std::sin(timeMs / 1400.0 - t * 4.0);
        const int r = static_cast<int>(10 + 70 * t * t + 14 * glow * t);
        const int g = static_cast<int>(2 + 6 * t);
        const int b = static_cast<int>(8 + 16 * t);
        ui.fill(Rect{0, y, kW, 2}, Col{static_cast<uint8_t>(r), static_cast<uint8_t>(g), static_cast<uint8_t>(b), 255});
    }
}

void drawLoaderLoading(Ui& ui, BootLogo& logo, EmblemLogo* heart, int ageMs, const std::string& label) {
    constexpr int kW = 640;
    const Col warm{255, 150, 126, 255};
    const Uint8 fade = static_cast<Uint8>(255 * std::clamp(static_cast<float>(ageMs) / 500.0f, 0.0f, 1.0f));
    if (heart) {   // Original Mode
        drawOriginalBackdrop(ui, ageMs);
        if (!heart->tried()) heart->load(ui.r);
        if (heart->ok()) {
            heart->draw(ui.r, 320, 150, 210, ageMs, fade);
        } else {
            if (!logo.ok()) logo.load(ui.r);
            if (logo.ok()) logo.draw(ui.r, 0, 0, kW, 360, fade);
        }
        ui.text(8, 8, "ORIGINAL MODE", Col{200, 200, 204, 200});
    } else {
        drawWineBackdrop(ui, ageMs);
        for (int i = 0; i < 7; ++i) ui.disc(320, 160, 250 - i * 22, 118 - i * 10, Col{200, 30, 40, 12});
        if (!logo.ok()) logo.load(ui.r);
        if (logo.ok()) logo.draw(ui.r, 0, 0, kW, 360, fade);
    }
    const Rect bar{140, 314, 360, 7};
    ui.fill(bar, Col{36, 5, 10, 255});
    const int seg = 110;   // an indeterminate bar: the loader does not know how far a fight's data is
    const int x = bar.x + static_cast<int>(std::fmod(ageMs / 5.0, bar.w + seg)) - seg;
    const int x0 = std::max(bar.x, x), x1 = std::min(bar.x + bar.w, x + seg);
    if (x1 > x0) ui.fill(Rect{x0, bar.y, x1 - x0, bar.h}, Col{208, 30, 44, 255});
    ui.outline(bar, Col{255, 52, 52, 170});
    const std::string text = label + std::string(static_cast<size_t>((ageMs / 320) % 4), '.');
    ui.text((kW - Ui::textW(label + "...")) / 2, bar.y + 14, text, warm);
}

}  // namespace zengine
