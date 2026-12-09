// otter_host.h - the real OtterUI runtime (third_party/otterui) driven from the app: scenes are loaded from the Vfs, drawn with SDL_RenderGeometry,
// their sound actions come out as a list of cues.  Only built with ZDROID_OTTERUI (CMake option, on by default); the app's own .gbs reader
// (src/core/gbs_*, src/app/game_ui.*) stays the fallback everywhere else.
//
// What the runtime does here, and what it does not:
//  * It runs the scene exactly as the engine of the game does: view activation, animation channels, labels and their glyph layout (including
//    the "{lp}" style image glyphs), sprites, 9-slice, groups, tables.  Nothing is guessed: positions, colours and texture coordinates come out of
//    the runtime as finished vertices (EnablePreTransformVerts).
//  * It knows no music.  Its only audio interface is ISoundSystem (load / play a sound); the cues land in takeCues().
//  * Stencil masks (the one Mask control, in InGame.gbs) are ignored: SDL's renderer has no stencil buffer.
//  * Time is in animation frames: update(1.0f) is one 60 Hz tick, the same clock the .gbs files are authored at.
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

struct SDL_Renderer;
struct SDL_Texture;

namespace zengine {

class OtterHost {
public:
    struct Cue {
        std::string sound;   // scene-style path ("UISound/front.boom.wav")
        float volume = 1;    // 0..1 (the scene stores a percentage)
    };
    // Gives back the SDL texture of a scene texture path ("Textures/Title Screen/FC_Logo01.png", "Fonts\\Dialogue Text_0.png"); the owner keeps it.
    using TextureLoader = std::function<SDL_Texture*(const std::string& scenePath)>;

    OtterHost();
    ~OtterHost();
    OtterHost(const OtterHost&) = delete;
    OtterHost& operator=(const OtterHost&) = delete;

    // `canvasW` x `canvasH` is the size the scene is authored for (1280 x 720 for every Skullgirls scene).
    bool init(SDL_Renderer* renderer, TextureLoader loader, int canvasW = 1280, int canvasH = 720);

    // Parses a scene file's bytes (the runtime copies them).  False (with error()) when it is not an OtterUI scene or is damaged.
    bool loadScene(const std::vector<uint8_t>& gbs);
    void unloadScene();
    bool hasScene() const;

    std::vector<std::string> viewNames() const;
    bool hasView(const std::string& view) const;
    // Activates a view (it plays its "OnActivate" animation itself) / deactivates it / deactivates every view.
    bool activateView(const std::string& view);
    bool deactivateView(const std::string& view);
    void deactivateAll();
    // Animation names of a view, and playing one by name (false when the view or the animation does not exist).
    std::vector<std::string> animationNames(const std::string& view) const;
    bool playAnimation(const std::string& view, const std::string& anim);
    // Length in frames of an animation (0 when unknown).
    int animationLength(const std::string& view, const std::string& anim) const;

    // Advances the scene `frames` animation frames (1.0 = one 60 Hz tick).
    void update(float frames);
    // Draws every active view on the renderer's current target: canvas (x, y) lands on (originX + x * scale, originY + y * scale).
    void draw(float originX = 0, float originY = 0, float scale = 1);

    // Sounds the scene asked for since the last call.
    std::vector<Cue> takeCues();
    // Number of triangles / batches of the last draw (a cheap "did it draw anything" for tests and the comparator).
    int lastBatchCount() const;
    const std::string& error() const;

private:
    struct Impl;
    std::unique_ptr<Impl> p_;
};

}  // namespace zengine
