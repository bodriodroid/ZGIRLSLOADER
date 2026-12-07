// opening.h - the loader's opening: a few slides on white (the images in android/branding/opening/, packed by tools/gen_opening.py into
// opening_slides.h) that fade in and out one after another.  It takes the place the maker-logo cards of the original game had
// (FrontCredits.gbs: see logo_reel.h): after the legal notice and before the photosensitivity warning.  No game data is involved, so it plays
// even when the data is not (yet) mounted.  Any tap / key (or Android back) skips it.
//
// The timeline is plain arithmetic (frameAt), so it is tested without a window.
#pragma once
#include <SDL.h>

#include <vector>

namespace zengine {
namespace opening {

inline constexpr int kLeadMs = 250;   // the white comes in (from black) before the first slide
inline constexpr int kFadeMs = 450;   // a slide fades in, and later out, over this long
inline constexpr int kGapMs = 120;    // bare white between two slides
inline constexpr int kTailMs = 250;   // the white goes out (to black) after the last slide

int slideCount();
int holdMs(int slide);                // fully visible time of a slide
int slideStartMs(int slide);          // when the slide starts to fade in
int totalMs();

struct Frame {
    int slide = -1;       // the slide on screen at that time, -1 = bare white (or nothing)
    float alpha = 0;      // its opacity 0..1 (eased)
    float backdrop = 0;   // the white behind it 0..1
};
Frame frameAt(int tMs);

}  // namespace opening

class Opening {
public:
    ~Opening() { reset(); }
    // Decodes the embedded slides into textures (once).  false = the renderer or a decoder refused one (the opening is then skipped).
    bool load(SDL_Renderer* r);
    void reset();
    bool ok() const { return !tex_.empty(); }

    // `atMs` jumps into the timeline (smoke runs); a normal start is 0.
    void begin(int atMs = 0);
    void update(int dtMs) { t_ += dtMs; }
    void skip() { t_ = opening::totalMs(); }
    bool finished() const { return t_ >= opening::totalMs(); }
    int timeMs() const { return t_; }
    // The slide that has started since the last call, or -1 (the sound of a slide).
    int takeStarted();
    // Draws the current moment over the 640x360 logical picture.
    void draw(SDL_Renderer* r) const;

private:
    std::vector<SDL_Texture*> tex_;
    bool tried_ = false;
    int t_ = 0;
    int announced_ = -1;   // the last slide takeStarted() reported
};

}  // namespace zengine
