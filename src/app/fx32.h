// fx32.h - the effect pictures an object shows instead of its .art frame (slot FX32 = the name hash of a sheet
// sprites/<name>.spr.msb + .dds, FX32FRAME = its frame): hearts, flames, glows.  Their .art frame is an empty placeholder, so
// without this they are invisible.  Presentation only; the files are the user's own, nothing of them is shipped.
//
// A sheet pixel is one stage unit, and the frame's offset (.spr.msb) is the hot spot that lands on the object.  The picture's
// colour is added in full over what is behind it (ONE / INVSRCALPHA, a glow) unless the object clears FX32BLEND.
#pragma once
#include <SDL.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "vfs.h"

namespace zengine {
namespace fx {

struct Fx32Look {
    double x = 0, y = 0;        // where the hot spot lands, canvas pixels
    double unit = 1;            // canvas pixels per stage unit
    double xscale = 1, yscale = 1, alpha = 1;
    float rotation = 0;         // degrees, counter-clockwise (y up)
    bool faceRight = true;
    bool glow = true;           // FX32BLEND
    float tint[3] = {1, 1, 1};  // colour multiplier (the dark stage of a super)
};

struct Fx32Quad {
    SDL_FRect dst{0, 0, 0, 0};
    SDL_FPoint centre{0, 0};    // rotation centre, relative to dst
    double angle = 0;           // SDL: degrees clockwise
    SDL_RendererFlip flip = SDL_FLIP_NONE;
};
// Where a picture of texW x texH with hot spot (hotX, hotY) lands.  Pure: tests use it.
Fx32Quad placeFx32(const Fx32Look& look, int texW, int texH, float hotX, float hotY);

class Fx32Sheets {
public:
    static constexpr size_t kBudget = 48u << 20;   // bytes of composed frames kept before the least recently used sheet goes

    Fx32Sheets() = default;
    ~Fx32Sheets() = default;   // no SDL calls: the owner calls release() while the renderer is alive
    Fx32Sheets(const Fx32Sheets&) = delete;
    Fx32Sheets& operator=(const Fx32Sheets&) = delete;

    void release(bool sdlAlive = true);
    // Loads the sheet named by `hash` if it is not loaded yet.  False = the user's data has no such sheet.
    bool prepare(SDL_Renderer* r, const Vfs& vfs, uint32_t hash);
    // Draws one frame.  False = nothing was drawn (no such sheet, or a frame past its end).
    bool draw(SDL_Renderer* r, const Vfs& vfs, uint32_t hash, int frame, const Fx32Look& look);

private:
    struct Frame {
        SDL_Texture* tex = nullptr;    // the picture (straight alpha)
        SDL_Texture* rest = nullptr;   // renderers without custom blend modes: colour x (1 - alpha), added as a second pass
        int w = 0, h = 0;
        float hotX = 0, hotY = 0;
    };
    struct Sheet {
        std::vector<Frame> frames;
        size_t bytes = 0;
        uint64_t used = 0;
        bool ok = false;
    };
    void indexNames(const Vfs& vfs);
    void drop(Sheet& s, bool sdlAlive);
    void evict(uint32_t keep);
    Sheet* sheet(SDL_Renderer* r, const Vfs& vfs, uint32_t hash);

    std::unordered_map<uint32_t, std::string> names_;   // name hash -> sheet name, from the Vfs
    std::unordered_map<uint32_t, Sheet> sheets_;
    SDL_Renderer* owner_ = nullptr;
    const Vfs* indexed_ = nullptr;
    SDL_BlendMode glow_ = SDL_BLENDMODE_INVALID;   // ONE / INVSRCALPHA, or invalid when the renderer cannot
    bool glowKnown_ = false;
    size_t bytes_ = 0;
    uint64_t clock_ = 0;
};

}  // namespace fx
}  // namespace zengine
