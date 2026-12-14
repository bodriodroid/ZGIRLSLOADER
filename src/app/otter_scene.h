// otter_scene.h - one view of a game scene (.gbs) played through the real OtterUI runtime: load the scene, activate a view, play one of its
// animations, put text into its labels, advance it on the 60 Hz clock the scenes are authored at, draw it.  It is the small sibling of OtterList
// (which builds the option lists): the screens that are only "a view with an animation and some text" (the photosensitivity warning ...) use this
// instead of the app's own .gbs reader, so what is drawn is what the game's engine draws.
//
// Only with ZDROID_OTTERUI.  When the scene, the view or the data is missing open() returns false and the caller keeps its own drawing.
#pragma once
#include <memory>
#include <string>
#include <vector>

struct SDL_Renderer;

namespace zengine {

class Vfs;

class OtterScene {
public:
    OtterScene();
    ~OtterScene();
    OtterScene(const OtterScene&) = delete;
    OtterScene& operator=(const OtterScene&) = delete;

    // Loads `scene` ("FrontCredits.gbs") from `vfs`, shows only `view` and plays `anim` on it (empty = the view's own OnActivate only).
    bool open(const Vfs& vfs, SDL_Renderer* ren, const std::string& scene, const std::string& view, const std::string& anim = {});
    void close();
    bool isOpen() const;
    const std::string& error() const;

    // Text of the first label called `label` in the view (UTF-8).  False when there is no such label.
    bool setText(const std::string& label, const std::string& utf8);
    // Advances by real time (the scene's clock is 60 ticks a second) / draws: canvas (1280 x 720) -> screen = origin + canvas * scale.
    void update(int dtMs);
    void draw(float originX, float originY, float scale);
    // Sound cues the scene asked for since the last call (scene-style paths such as "UISound/front.boom.wav").
    std::vector<std::string> takeCues();
    // Ticks played so far and the animation's length in ticks (0 when unknown).
    int ticks() const;
    int length() const;

private:
    struct Impl;
    std::unique_ptr<Impl> p_;
};

}  // namespace zengine
