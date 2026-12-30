// fx32.cpp - effect sheets an object shows instead of its .art frame (see fx32.h).
#include "fx32.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "dds.h"
#include "palfx.h"
#include "spr_tiles.h"

namespace zengine {
namespace fx {

namespace {

SDL_Texture* upload(SDL_Renderer* r, const std::vector<uint8_t>& px, int w, int h, SDL_BlendMode mode) {
    SDL_Texture* t = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h);
    if (!t) return nullptr;
    SDL_UpdateTexture(t, nullptr, px.data(), w * 4);
    SDL_SetTextureBlendMode(t, mode);
    SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
    return t;
}

}  // namespace

Fx32Quad placeFx32(const Fx32Look& look, int texW, int texH, float hotX, float hotY) {
    Fx32Quad q;
    const bool mirrorX = (!look.faceRight) != (look.xscale < 0);
    const bool mirrorY = look.yscale < 0;
    const double sx = look.unit * std::abs(look.xscale), sy = look.unit * std::abs(look.yscale);
    const double hx = (mirrorX ? texW - hotX : hotX) * sx, hy = (mirrorY ? texH - hotY : hotY) * sy;
    q.dst = SDL_FRect{static_cast<float>(look.x - hx), static_cast<float>(look.y - hy), static_cast<float>(texW * sx), static_cast<float>(texH * sy)};
    q.centre = SDL_FPoint{static_cast<float>(hx), static_cast<float>(hy)};
    // counter-clockwise with y up = clockwise on screen with a minus; a fighter facing left turns the other way (mirrored picture)
    q.angle = look.faceRight ? -look.rotation : look.rotation;
    q.flip = static_cast<SDL_RendererFlip>((mirrorX ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE) | (mirrorY ? SDL_FLIP_VERTICAL : SDL_FLIP_NONE));
    return q;
}

void Fx32Sheets::drop(Sheet& s, bool sdlAlive) {
    for (Frame& f : s.frames) {
        if (sdlAlive && f.tex) SDL_DestroyTexture(f.tex);
        if (sdlAlive && f.rest) SDL_DestroyTexture(f.rest);
        f.tex = f.rest = nullptr;
    }
    bytes_ -= std::min(bytes_, s.bytes);
    s.bytes = 0;
    s.ok = false;
}

void Fx32Sheets::release(bool sdlAlive) {
    for (auto& kv : sheets_) drop(kv.second, sdlAlive);
    sheets_.clear();
    bytes_ = 0;
    owner_ = nullptr;
    glowKnown_ = false;
}

void Fx32Sheets::evict(uint32_t keep) {
    while (bytes_ > kBudget) {
        auto victim = sheets_.end();
        for (auto it = sheets_.begin(); it != sheets_.end(); ++it) {
            if (it->first == keep || it->second.bytes == 0) continue;
            if (victim == sheets_.end() || it->second.used < victim->second.used) victim = it;
        }
        if (victim == sheets_.end()) return;
        drop(victim->second, true);
        sheets_.erase(victim);
    }
}

void Fx32Sheets::indexNames(const Vfs& vfs) {
    names_.clear();
    static const std::string kSuffix = ".spr.msb";
    for (const std::string& path : vfs.listByExt(".msb")) {
        const size_t slash = path.find_last_of("/\\");
        std::string base = path.substr(slash == std::string::npos ? 0 : slash + 1);
        if (base.size() <= kSuffix.size()) continue;
        std::string tail = base.substr(base.size() - kSuffix.size());
        std::transform(tail.begin(), tail.end(), tail.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (tail != kSuffix) continue;
        base.resize(base.size() - kSuffix.size());
        std::string lower = base;
        std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        names_.emplace(palfx::nameHash(lower), lower);
    }
}

Fx32Sheets::Sheet* Fx32Sheets::sheet(SDL_Renderer* r, const Vfs& vfs, uint32_t hash) {
    if (!r || hash == 0) return nullptr;
    if (owner_ != r || indexed_ != &vfs) {   // a new renderer (its textures went with it) or other game data
        const bool sameRenderer = owner_ == r;
        release(sameRenderer);
        owner_ = r;
        indexed_ = &vfs;
        indexNames(vfs);
    }
    auto it = sheets_.find(hash);
    if (it != sheets_.end()) {
        it->second.used = ++clock_;
        return it->second.ok ? &it->second : nullptr;
    }
    Sheet& sh = sheets_[hash];
    sh.used = ++clock_;
    const auto n = names_.find(hash);
    if (n == names_.end()) {
        if (std::getenv("ZDROID_FX_LOG")) std::printf("[fx32] no sheet has the name hash %08x\n", hash);
        return nullptr;
    }
    const std::string& name = n->second;
    std::vector<uint8_t> msb, dds;
    if ((!vfs.read("sprites/" + name + ".spr.msb", msb) && !vfs.read(name + ".spr.msb", msb)) ||
        (!vfs.read("sprites/" + name + ".dds", dds) && !vfs.read(name + ".dds", dds))) {
        std::printf("[fx32] %s: files not found\n", name.c_str());
        return nullptr;
    }
    SprTiles s;
    DdsImage img;
    std::string err;
    if (!parseSprTiles(msb, s, &err) || !decodeDds(dds, img) || img.empty()) {
        std::printf("[fx32] %s: %s\n", name.c_str(), err.empty() ? "cannot decode" : err.c_str());
        return nullptr;
    }
    if (!glowKnown_) {
        glowKnown_ = true;
        const SDL_BlendMode want = SDL_ComposeCustomBlendMode(SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD,
                                                              SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD);
        SDL_Texture* probe = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, 1, 1);
        glow_ = probe && SDL_SetTextureBlendMode(probe, want) == 0 ? want : SDL_BLENDMODE_INVALID;
        if (probe) SDL_DestroyTexture(probe);
    }
    for (size_t k = 0; k < s.frames.size(); ++k) {
        Frame f;
        std::vector<uint8_t> px;
        int w = 0, h = 0;
        if (composeSprFrame(s, k, img.rgba.data(), img.width, img.height, px, w, h)) {
            int x0 = w, y0 = h, x1 = -1, y1 = -1;   // crop to what is not fully transparent
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                    if (px[(static_cast<size_t>(y) * w + x) * 4 + 3] != 0) {
                        x0 = std::min(x0, x);
                        x1 = std::max(x1, x);
                        y0 = std::min(y0, y);
                        y1 = std::max(y1, y);
                    }
            if (x1 >= x0 && y1 >= y0) {
                const int cw = x1 - x0 + 1, ch = y1 - y0 + 1;
                std::vector<uint8_t> crop(static_cast<size_t>(cw) * ch * 4);
                for (int y = 0; y < ch; ++y)
                    std::memcpy(crop.data() + static_cast<size_t>(y) * cw * 4, px.data() + (static_cast<size_t>(y0 + y) * w + x0) * 4, static_cast<size_t>(cw) * 4);
                for (size_t i = 0; i < crop.size(); i += 4)
                    if (crop[i + 3] == 0) crop[i] = crop[i + 1] = crop[i + 2] = 0;   // invisible colour must not glow
                f.tex = upload(r, crop, cw, ch, SDL_BLENDMODE_BLEND);
                if (f.tex) {
                    f.w = cw;
                    f.h = ch;
                    f.hotX = s.frames[k].offsetX - static_cast<float>(x0);
                    f.hotY = s.frames[k].offsetY - static_cast<float>(y0);
                    sh.bytes += static_cast<size_t>(cw) * ch * 4;
                    if (glow_ == SDL_BLENDMODE_INVALID) {
                        for (size_t i = 0; i < crop.size(); i += 4) crop[i + 3] = static_cast<uint8_t>(crop[i + 3] ? 255 - crop[i + 3] : 0);
                        f.rest = upload(r, crop, cw, ch, SDL_BLENDMODE_ADD);
                        if (f.rest) sh.bytes += static_cast<size_t>(cw) * ch * 4;
                    }
                }
            }
        }
        sh.frames.push_back(f);   // an empty frame keeps the index
    }
    sh.ok = sh.bytes > 0;
    bytes_ += sh.bytes;
    if (std::getenv("ZDROID_FX_LOG")) std::printf("[fx32] %s: %zu frames, %.1f MB\n", name.c_str(), sh.frames.size(), static_cast<double>(sh.bytes) / 1048576.0);
    evict(hash);
    const auto again = sheets_.find(hash);
    return again != sheets_.end() && again->second.ok ? &again->second : nullptr;
}

bool Fx32Sheets::prepare(SDL_Renderer* r, const Vfs& vfs, uint32_t hash) { return sheet(r, vfs, hash) != nullptr; }

bool Fx32Sheets::draw(SDL_Renderer* r, const Vfs& vfs, uint32_t hash, int frame, const Fx32Look& look) {
    Sheet* sh = sheet(r, vfs, hash);
    if (!sh || frame < 0 || static_cast<size_t>(frame) >= sh->frames.size()) return false;
    const Frame& f = sh->frames[static_cast<size_t>(frame)];
    if (!f.tex) return false;
    const Fx32Quad q = placeFx32(look, f.w, f.h, f.hotX, f.hotY);
    const double a = std::clamp(look.alpha, 0.0, 1.0);
    const auto byte = [](double v) { return static_cast<Uint8>(std::lround(std::clamp(v, 0.0, 1.0) * 255)); };
    const auto pass = [&](SDL_Texture* t, SDL_BlendMode mode, double passAlpha) {
        SDL_SetTextureBlendMode(t, mode);
        SDL_SetTextureColorMod(t, byte(look.tint[0]), byte(look.tint[1]), byte(look.tint[2]));
        SDL_SetTextureAlphaMod(t, byte(passAlpha));
        SDL_RenderCopyExF(r, t, nullptr, &q.dst, q.angle, &q.centre, q.flip);
    };
    if (!look.glow) {
        pass(f.tex, SDL_BLENDMODE_BLEND, a);
    } else if (glow_ != SDL_BLENDMODE_INVALID) {
        pass(f.tex, glow_, a);   // colour in full + what is behind x (1 - alpha x the object's ALPHA)
    } else if (f.rest) {
        // the same sum in passes: colour x alpha x A over the background, + colour x (1 - alpha), + colour x alpha x (1 - A)
        pass(f.tex, SDL_BLENDMODE_BLEND, a);
        pass(f.rest, SDL_BLENDMODE_ADD, 1.0);
        if (a < 1.0) pass(f.tex, SDL_BLENDMODE_ADD, 1.0 - a);
    } else {
        pass(f.tex, SDL_BLENDMODE_BLEND, a);
    }
    return true;
}

}  // namespace fx
}  // namespace zengine
