// logo_reel.h - the maker-logo reel of the original game: the views of FrontCredits.gbs played one after another, a tick at a time.
//
// FrontCredits.gbs holds the rating cards (ESRB, CERO), the Japanese start-up card and the publisher / middleware logo views
// (Credits, Credits_MAQL, Credits_ARC, Credits_M2 ...).  Each view has a long animation that fades its logos in and out.  The reel runs that
// animation on the scene's own 60 Hz clock (1 tick = 1 frame) so a recorder can render it frame by frame: nothing here reads the clock.
//
// The Mods / loader never shows these cards in the app (the README says so); the reel exists to record them for reference (the viewer's
// --logos-video option) and to compare a replacement against.
#pragma once
#include <string>
#include <vector>

#include "game_ui.h"
#include "gbs_anim.h"

namespace zengine {

class LogoReel {
public:
    struct Clip {
        std::string view;   // the view's name in the scene
        std::string anim;   // its long animation ("Credits", "ESRB", "JPStartupAnim" ...)
        int ticks = 0;      // the length of that animation
    };
    struct Cue {
        int tick = 0;       // tick of the clip it fired in
        std::string sound;  // scene-style name ("UISound/....wav"), "" when the id is not in the scene's table
        float volume = 1;
    };

    // Loads FrontCredits.gbs through `ui` and lists its logo views in file order (the photosensitivity card is not a logo).  False when the
    // scene is not in the mounted data.
    bool load(GameUi& ui);
    const std::vector<Clip>& clips() const { return clips_; }

    // Starts clip `i` at tick 0 (its OnActivate pose first, then the long animation).  False when `i` is out of range.
    bool start(size_t i);
    int tick() const { return tick_; }
    int length() const { return cur_ >= 0 ? clips_[static_cast<size_t>(cur_)].ticks : 0; }
    // One tick forward.  False once the animation's last tick has been reached (the frame of that tick is still drawn).
    bool step();
    // Draws the current tick on the 1280x720 canvas (viewport 0,0,0.5: the 640x360 logical target).
    void draw(GameUi& ui);
    // Sound cues crossed since the last call.
    std::vector<Cue> takeCues(GameUi& ui);

private:
    const GbsSceneView* viewOf(GameUi& ui) const;

    std::vector<Clip> clips_;
    GbsAnimPlayer player_;
    int cur_ = -1;
    int tick_ = 0;
    bool fresh_ = false;   // start() was called: the next draw() binds the view and starts the animations
};

}  // namespace zengine
