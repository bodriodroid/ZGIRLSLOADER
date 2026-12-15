// boot_splash.h - the loader's own start-up logo (boot_logo.h: line art on a transparent 1600x900 canvas, packed by
// tools/gen_boot_logo.py).  It is decoded once into a texture and drawn over the whole 640x360 logical screen.  No game data is
// involved, so it can be on screen from the very first frame, while the data is still being indexed.
#pragma once
#include <SDL.h>

#include <string>

#include "ui.h"

namespace zengine {

class BootLogo {
public:
    ~BootLogo() { reset(); }
    // Decodes the embedded logo into a texture (once).  false = the renderer refused it (the caller draws text instead).
    bool load(SDL_Renderer* r);
    void reset();
    bool ok() const { return tex_ != nullptr; }
    // Draws it over (x, y, w, h) with alpha 0..255 and `tint` (white = as drawn).
    void draw(SDL_Renderer* r, int x, int y, int w, int h, Uint8 alpha, SDL_Color tint = SDL_Color{255, 255, 255, 255}) const;

private:
    SDL_Texture* tex_ = nullptr;
    bool tried_ = false;
};

// The original logo (Original Mode): the heart of the game's .exe, packed in original_logo.h by tools/gen_original_logo.py (it is also the launcher icon of
// the "Original" alias on Android).
class EmblemLogo {
public:
    ~EmblemLogo() { reset(); }
    // Decodes the packed heart into a texture (once per reset).  false = the renderer refused it.
    bool load(SDL_Renderer* r);
    void reset();
    bool ok() const { return tex_ != nullptr; }
    bool tried() const { return tried_; }
    // Centred on (cx, cy), `boxH` tall (the width follows the picture), with a slow double heartbeat.
    void draw(SDL_Renderer* r, int cx, int cy, int boxH, int timeMs, Uint8 alpha) const;

private:
    SDL_Texture* tex_ = nullptr;
    int w_ = 0, h_ = 0;
    bool tried_ = false;
};

// Near-black with a faint dark-red glow: the backdrop of Original Mode's start-up screen and loading screen (the wine one is the loader's own look).
void drawOriginalBackdrop(Ui& ui, int timeMs);
// Black -> wine-red gradient with a slow moving glow: the loader's own look (start-up splash, notice, and the loader's loading screen).  Drawn
// from the very first frame, before any game data is loaded, so it only uses what is built in.
void drawWineBackdrop(Ui& ui, int timeMs);
// The loader's own loading screen (the "ZGirlsLoader" choice of the developer option "Loading screen"): the backdrop, a red glow, the logo
// fading in over `ageMs`, an indeterminate bar and `label` (+ moving dots) under it.  Used by the fight's loading.
// `heart` != nullptr = Original Mode: the game's heart instead of the loader's logo.
void drawLoaderLoading(Ui& ui, BootLogo& logo, EmblemLogo* heart, int ageMs, const std::string& label);

}  // namespace zengine
