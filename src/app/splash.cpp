// splash.cpp - see splash.h
#include "splash.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <filesystem>

#include "dds.h"

namespace zengine {

namespace {
constexpr int kBombFrameMs = 110;     // 9 frames: the "LOADING..." text flickers, the bomb sways
constexpr int kSlideMs = 1300;        // one line drawing
constexpr int kSlideFadeMs = 450;     // cross-fade between two drawings
constexpr float kSlideAlpha = 1.0f;   // the PC game draws the line art at full brightness
constexpr float kSlideScale = 1.5f;   // PC: the 688x336 drawing fills ~1030x505 of the 1280x720 canvas
constexpr float kSlideX = 120.0f, kSlideY = 14.0f;   // top-left of the scaled drawing (measured on the PC build)
constexpr int kSlideDelayMs = 650;    // first the bomb and "LOADING..." alone on black, then the first drawing comes up
constexpr float kBombX = 758.0f, kBombY = 525.0f;    // top-left of the 512x240 "LOADING..." + bomb frame (lower right)
}  // namespace

void LoadingSplash::reset() {
    for (SDL_Texture* t : tex_)
        if (t) SDL_DestroyTexture(t);
    tex_.clear();
    atlas_.clear();
    atlas_.shrink_to_fit();
    spr_ = SprTiles{};
    ok_ = false;
    name_.clear();
}

bool LoadingSplash::adopt(SDL_Renderer* r, const std::string& stem, const std::vector<uint8_t>& msb, const std::vector<uint8_t>& dds) {
    SprTiles s;
    DdsImage img;
    std::string err;
    if (!parseSprTiles(msb, s, &err) || !decodeDds(dds, img) || img.empty()) {
        std::printf("[splash] %s: %s\n", stem.c_str(), err.empty() ? "cannot decode" : err.c_str());
        return false;
    }
    const SprAnim* bomb = nullptr;
    for (const SprAnim& a : s.anims)
        if (a.name.rfind("bomb", 0) == 0) bomb = &a;
    const SprAnim* slides = s.anim("slideshow");
    if (!bomb) return false;
    reset();
    r_ = r;
    spr_ = std::move(s);
    atlas_ = std::move(img.rgba);
    atlasW_ = img.width;
    atlasH_ = img.height;
    bombFirst_ = static_cast<int>(bomb->first);
    bombCount_ = static_cast<int>(bomb->count);
    slideFirst_ = slides ? static_cast<int>(slides->first) : 0;
    slideCount_ = slides ? static_cast<int>(slides->count) : 0;
    tex_.assign(spr_.frames.size(), nullptr);
    name_ = stem;
    ok_ = true;
    std::printf("[splash] %s: %zu frames (%d bomb, %d slideshow), atlas %dx%d\n", stem.c_str(), spr_.frames.size(), bombCount_, slideCount_,
                atlasW_, atlasH_);
    return true;
}

bool LoadingSplash::load(SDL_Renderer* r, const Vfs& vfs, const std::string& lang) {
    reset();
    std::vector<std::string> cands;
    if (!lang.empty() && lang != "jp") cands.push_back("loading_" + lang);
    cands.push_back("loading_en");
    for (const std::string& stem : cands) {
        std::vector<uint8_t> msb, dds;
        if (!vfs.read(stem + ".spr.msb", msb) || !vfs.read(stem + ".dds", dds)) continue;
        if (adopt(r, stem, msb, dds)) return true;
    }
    return false;
}

namespace {
std::string lowerName(const std::string& s) {
    std::string o = s;
    for (char& c : o) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return o;
}
bool readWhole(const std::string& path, std::vector<uint8_t>& out) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    const long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    bool ok = n > 0;
    if (ok) {
        out.resize(static_cast<size_t>(n));
        ok = std::fread(out.data(), 1, out.size(), f) == out.size();
    }
    std::fclose(f);
    return ok;
}
}  // namespace

bool LoadingSplash::loadFiles(SDL_Renderer* r, const std::string& msbPath, const std::string& ddsPath) {
    std::vector<uint8_t> msb, dds;
    if (!readWhole(msbPath, msb) || !readWhole(ddsPath, dds)) return false;
    std::string stem = lowerName(std::filesystem::path(msbPath).filename().string());
    if (const size_t dot = stem.find('.'); dot != std::string::npos) stem.resize(dot);
    return adopt(r, stem, msb, dds);
}

SDL_Texture* LoadingSplash::frameTex(size_t k) const {
    if (k >= tex_.size()) return nullptr;
    if (tex_[k]) return tex_[k];
    std::vector<uint8_t> px;
    int w = 0, h = 0;
    if (!composeSprFrame(spr_, k, atlas_.data(), atlasW_, atlasH_, px, w, h)) return nullptr;
    SDL_Texture* t = SDL_CreateTexture(r_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h);
    if (!t) return nullptr;
    SDL_UpdateTexture(t, nullptr, px.data(), w * 4);
    SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
    tex_[k] = t;
    return t;
}

int LoadingSplash::quads(int ms, Quad out[3]) const {
    int n = 0;
    // slideshow: the frame's own offset places it (it is 688x336 at (320,154): the middle of the screen)
    if (slideCount_ > 0) {
        const int cur = (ms / kSlideMs) % slideCount_;
        const int into = ms % kSlideMs;
        const float fadeOut = into > kSlideMs - kSlideFadeMs ? static_cast<float>(into - (kSlideMs - kSlideFadeMs)) / kSlideFadeMs : 0.0f;
        const float fadeIn = std::clamp(static_cast<float>(ms - kSlideDelayMs) / 600.0f, 0.0f, 1.0f);  // the first drawing comes up from black
        for (int pass = 0; pass < 2; ++pass) {
            const int k = pass == 0 ? cur : (cur + 1) % slideCount_;
            const float a = (pass == 0 ? 1.0f - fadeOut : fadeOut) * kSlideAlpha * fadeIn;
            if (a <= 0.01f) continue;
            const size_t fi = static_cast<size_t>(slideFirst_ + k);
            if (SDL_Texture* t = frameTex(fi)) {
                const SprFrame& f = spr_.frames[fi];
                // additive: the black of the .dds must not cover what is behind
                out[n++] = Quad{t, kSlideX, kSlideY, static_cast<float>(f.cols * spr_.tileW) * kSlideScale,
                                static_cast<float>(f.rows * spr_.tileH) * kSlideScale, a, true};
            }
        }
    }
    // bomb + "LOADING...": lower right corner, like the PC game
    if (bombCount_ > 0) {
        const size_t fi = static_cast<size_t>(bombFirst_ + (ms / kBombFrameMs) % bombCount_);
        if (SDL_Texture* t = frameTex(fi)) {
            const SprFrame& f = spr_.frames[fi];
            out[n++] = Quad{t, kBombX, kBombY, static_cast<float>(f.cols * spr_.tileW), static_cast<float>(f.rows * spr_.tileH), 1.0f, true};
        }
    }
    return n;
}

void LoadingSplash::draw(GameUi& ui, int ms) const {
    ui.fillRect(0, 0, 1280, 720, Col{0, 0, 0, 255});
    if (!ok_) return;
    Quad q[3];
    const int n = quads(ms, q);
    for (int i = 0; i < n; ++i)
        ui.drawTexture(q[i].tex, q[i].x, q[i].y, q[i].w, q[i].h, 0, 0, 0, false, false, Col{255, 255, 255, 255}, q[i].alpha, q[i].additive);
}

void LoadingSplash::drawRaw(SDL_Renderer* r, int ms, float scale) const {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
    SDL_RenderClear(r);
    if (!ok_) return;
    Quad q[3];
    const int n = quads(ms, q);
    for (int i = 0; i < n; ++i) {
        // (on black, "additive" and normal blending give the same picture; ADD is what GameUi does on top of the slideshow)
        SDL_SetTextureBlendMode(q[i].tex, q[i].additive ? SDL_BLENDMODE_ADD : SDL_BLENDMODE_BLEND);
        SDL_SetTextureColorMod(q[i].tex, 255, 255, 255);
        SDL_SetTextureAlphaMod(q[i].tex, static_cast<Uint8>(std::clamp(q[i].alpha, 0.0f, 1.0f) * 255.0f + 0.5f));
        const SDL_FRect dst{q[i].x * scale, q[i].y * scale, q[i].w * scale, q[i].h * scale};
        SDL_RenderCopyF(r, q[i].tex, nullptr, &dst);
    }
}

}  // namespace zengine
