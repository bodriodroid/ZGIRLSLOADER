#include "otter_scene.h"

#include <cmath>

#include "game_ui.h"
#include "otter_host.h"
#include "vfs.h"

namespace zengine {

struct OtterScene::Impl {
    GameUi gui;   // only its texture cache: the runtime asks for the scene's textures by path
    OtterHost host;
    bool open = false;
    std::string error, view, anim;
    double ticks = 0;
    int length = 0;
};

OtterScene::OtterScene() : p_(new Impl) {}
OtterScene::~OtterScene() { close(); }

bool OtterScene::open(const Vfs& vfs, SDL_Renderer* ren, const std::string& scene, const std::string& view, const std::string& anim) {
    close();
    Impl& d = *p_;
    d.error.clear();
    std::vector<uint8_t> bytes;
    if (!ren || !vfs.read(scene, bytes)) {
        d.error = scene + " is not in the mounted data";
        return false;
    }
    d.gui.attach(ren, &vfs);
    d.host.init(ren, [&d](const std::string& p) {
        std::string n = p;
        for (char& c : n)
            if (c == '\\') c = '/';
        return d.gui.texture(n);
    });
    if (!d.host.loadScene(bytes)) {
        d.error = d.host.error();
        return false;
    }
    if (!d.host.hasView(view)) {
        d.error = view + " is not in " + scene;
        d.host.unloadScene();
        return false;
    }
    d.view = view;
    d.anim = anim;
    d.host.deactivateAll();
    d.host.activateView(view);
    if (!anim.empty() && !d.host.playAnimation(view, anim)) {
        d.error = anim + " is not an animation of " + view;
        d.host.unloadScene();
        return false;
    }
    d.length = anim.empty() ? 0 : d.host.animationLength(view, anim);
    d.host.update(1);   // the activation animations place everything
    d.ticks = 1;
    d.open = true;
    return true;
}

void OtterScene::close() {
    Impl& d = *p_;
    if (d.host.hasScene()) d.host.unloadScene();
    d.open = false;
    d.ticks = 0;
}

bool OtterScene::isOpen() const { return p_->open; }
const std::string& OtterScene::error() const { return p_->error; }

bool OtterScene::setText(const std::string& label, const std::string& utf8) {
    Impl& d = *p_;
    if (!d.open) return false;
    const OtterHost::Ctl c = d.host.find(d.view, label);
    return c && d.host.setText(c, utf8);
}

void OtterScene::update(int dtMs) {
    Impl& d = *p_;
    if (!d.open || dtMs <= 0) return;
    d.ticks += dtMs * 0.06;
    d.host.update(static_cast<float>(dtMs) * 0.06f);
}

void OtterScene::draw(float originX, float originY, float scale) {
    Impl& d = *p_;
    if (d.open) d.host.draw(originX, originY, scale);
}

std::vector<std::string> OtterScene::takeCues() {
    std::vector<std::string> out;
    for (const OtterHost::Cue& c : p_->host.takeCues()) out.push_back(c.sound);
    return out;
}

int OtterScene::ticks() const { return static_cast<int>(std::floor(p_->ticks)); }
int OtterScene::length() const { return p_->length; }

}  // namespace zengine
