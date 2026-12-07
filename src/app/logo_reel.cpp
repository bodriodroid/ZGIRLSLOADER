// logo_reel.cpp - see logo_reel.h.
#include "logo_reel.h"

#include <algorithm>

#include "ui.h"

namespace zengine {

namespace {
constexpr const char* kScene = "FrontCredits.gbs";

bool isLogoView(const GbsSceneView& v) { return v.name != "PhotosensativeWarning" && !v.anims.empty(); }

// The animation that carries the picture: the longest one that is not a transition.
const GbsAnim* longAnim(const GbsSceneView& v) {
    const GbsAnim* best = nullptr;
    for (const GbsAnim& a : v.anims) {
        if (a.name == "OnActivate" || a.name == "OnDeactivate") continue;
        if (!best || a.length > best->length) best = &a;
    }
    return best;
}
}  // namespace

bool LogoReel::load(GameUi& ui) {
    clips_.clear();
    cur_ = -1;
    if (!ui.loadScene(kScene) || !ui.scene()) return false;
    for (const GbsSceneView& v : ui.scene()->views) {
        if (!isLogoView(v)) continue;
        const GbsAnim* a = longAnim(v);
        if (!a) continue;
        clips_.push_back(Clip{v.name, a->name, std::max(1, a->length)});
    }
    return !clips_.empty();
}

const GbsSceneView* LogoReel::viewOf(GameUi& ui) const {
    if (cur_ < 0 || !ui.loadScene(kScene) || !ui.scene()) return nullptr;
    return ui.scene()->view(clips_[static_cast<size_t>(cur_)].view);
}

bool LogoReel::start(size_t i) {
    if (i >= clips_.size()) return false;
    cur_ = static_cast<int>(i);
    tick_ = 0;
    player_.clear();
    fresh_ = true;
    return true;
}

bool LogoReel::step() {
    if (cur_ < 0) return false;
    ++tick_;
    player_.tick();
    return tick_ < length();
}

void LogoReel::draw(GameUi& ui) {
    ui.fillRect(0, 0, 1280, 720, Col{0, 0, 0, 255});
    const GbsSceneView* v = viewOf(ui);
    if (!v) return;
    if (fresh_) {   // first frame of the clip: bind the view and start its animations
        fresh_ = false;
        player_.bind(v);
        player_.play("OnActivate");
        player_.play(clips_[static_cast<size_t>(cur_)].anim);
    }
    ui.setViewport(0, 0, 0.5f);
    ui.setJapanese(false);
    // the scenes of the Otter runtime position nodes by their pivot (the menu and the Attract Mode do the same)
    const bool prevPivot = ui.otterPivot();
    ui.setOtterPivot(true);
    ui.setAnimPlayer(&player_);
    ui.drawView(*v, [](const GbsNode&, NodeState&) {});
    ui.setAnimPlayer(nullptr);
    ui.setOtterPivot(prevPivot);
}

std::vector<LogoReel::Cue> LogoReel::takeCues(GameUi& ui) {
    std::vector<Cue> out;
    const std::vector<GbsSoundCue> cues = player_.takeCues();
    if (cues.empty() || !ui.loadScene(kScene) || !ui.scene()) return out;
    for (const GbsSoundCue& c : cues) out.push_back(Cue{c.t, ui.scene()->soundName(c.soundId), c.volume});
    return out;
}

}  // namespace zengine
