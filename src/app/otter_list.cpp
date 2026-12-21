// otter_list.cpp - see otter_list.h.
#include "otter_list.h"

#include <SDL.h>

#include <algorithm>
#include <cmath>

#include "game_ui.h"
#include "otter_host.h"
#include "vfs.h"

namespace zengine {

namespace {


// States read from the scene's animations (zdroid_gbs --keys MediumOptions ChoiceDeselect rgb ...):
constexpr uint32_t kIdleText = 0xFFC0C0C0;      // ChoiceDeselect / AdvDeselect: label and value tint C0C0C0
constexpr uint32_t kSelectedText = 0xFFFFFFFF;  // ChoiceSelect / AdvSelect: no tint
constexpr uint32_t kDisabledText = 0xFF606060;
constexpr uint32_t kEditValue = 0xFFFF0000;     // ChoiceActivate: ChoiceOptTxt rgb FF0000
constexpr float kEditLabelX = 45;               // ChoiceActivate: ChoiceTxt slides from x 54 to x 45
constexpr uint32_t kArrowLit = 0xFFFFFFFF;      // ShowLArrow / ShowRArrow
constexpr uint32_t kArrowDim = 0xFF404040;      // HideLArrow / HideRArrow
constexpr int kPulseTicks = 40;                 // ChoiceHighlightOn: RemapHighlight alpha 92 -> 0 over 40 ticks, looping
constexpr int kPulseAlpha = 92;
constexpr int kFlashMs = 140;

}  // namespace

struct OtterList::Impl {
    using Ctl = OtterHost::Ctl;
    struct Slot {
        Ctl root, selector, label, value, lOff, lOn, rOff, rOn, remap;
        int row = -1;
        OtterList::Row::Kind kind = OtterList::Row::Kind::Choice;
    };

    GameUi gui;
    OtterHost host;
    bool open = false;
    std::string error;
    std::string scene = "Options.gbs", view = "MediumOptions", menuNode = "Menu", titleNode = "TitleTxt";
    Ctl tplChoice, tplAction, titleBig, titleSmall, upGrp, downGrp, menu;
    Ctl slotGrp[kVisible];
    float slotX[kVisible] = {}, slotY[kVisible] = {}, slotW = 507, slotH = 38;
    std::vector<Slot> slots;
    std::vector<OtterList::Row> rows;
    int selected = 0, first = 0;
    bool editing = false, listening = false;
    int flashDir = 0, flashMs = 0;
    double ticks = 0;
    float ox = 0, oy = 0, scale = 1;   // where the last draw() put the canvas (drawNote needs it)
    int upState = -1, downState = -1;   // last scroll-arrow animation played (0 off, 1 on), -1 = none yet
    bool dirty = true;

    void clearSlots() {
        for (Slot& s : slots) host.removeControl(s.root);
        slots.clear();
    }

    Ctl byName(Ctl under, const char* n) const { return host.find(under, n); }

    bool buildSlot(int i, int rowIndex) {
        const OtterList::Row& r = rows[static_cast<size_t>(rowIndex)];
        const bool choice = r.kind == OtterList::Row::Kind::Choice;
        Ctl clone = host.cloneControl(choice ? tplChoice : tplAction);
        if (!clone || !slotGrp[i] || !host.moveInto(clone, slotGrp[i])) return false;
        host.setTopLeft(clone, 0, 0);
        host.setEnabled(clone, true);
        Slot s;
        s.root = clone;
        s.row = rowIndex;
        s.kind = r.kind;
        for (const char* n : {"Copy of Copy of Selector_Grp", "Selector_Grp", "Copy of Selector_Grp"})
            if (!s.selector) s.selector = byName(clone, n);
        if (choice) {
            s.label = byName(clone, "ChoiceTxt");
            s.value = byName(clone, "ChoiceOptTxt");
            s.lOff = byName(clone, "LArrowOff");
            s.lOn = byName(clone, "LArrowOn");
            s.rOff = byName(clone, "RArrowOff");
            s.rOn = byName(clone, "RArrowOn");
            s.remap = byName(clone, "RemapHighlight");
        } else {
            s.label = byName(clone, "AdvTxt");
        }
        host.setText(s.label, r.label);
        if (choice) host.setText(s.value, r.value.empty() ? std::string(" ") : r.value);   // an empty text would leave the template's own placeholder showing
        slots.push_back(s);
        return true;
    }

    void rebuild() {
        clearSlots();
        const int n = static_cast<int>(rows.size());
        first = std::max(0, std::min(first, std::max(0, n - kVisible)));
        if (selected >= 0 && selected < n) {
            if (selected < first) first = selected;
            if (selected >= first + kVisible) first = selected - kVisible + 1;
        }
        for (int i = 0; i < kVisible && first + i < n; ++i) buildSlot(i, first + i);
        dirty = false;
        applyStates();
    }

    void tintSprites(Ctl group, uint32_t argb) {
        for (int i = 0, n = host.childCount(group); i < n; ++i) host.setSpriteColor(host.childAt(group, i), argb);
    }

    void applyStates() {
        for (size_t k = 0; k < slots.size(); ++k) {
            Slot& s = slots[k];
            const OtterList::Row& r = rows[static_cast<size_t>(s.row)];
            const bool sel = s.row == selected;
            const uint32_t text = r.disabled ? kDisabledText : (sel ? kSelectedText : kIdleText);
            host.setEnabled(s.selector, sel);
            if (sel) tintSprites(s.selector, 0xFFFFFFFF);   // the scene fades the bar in with ChoiceSelect (alpha 255); a copy rests transparent
            host.setLabelColor(s.label, text);
            if (s.kind == OtterList::Row::Kind::Choice) {
                const bool edit = sel && editing;
                host.setLabelColor(s.value, edit ? kEditValue : text);
                float x = 0, y = 0;
                if (host.position(s.label, x, y)) host.setPosition(s.label, edit ? kEditLabelX : 54.0f, y);
                // arrows: only on the selected row; the off-sprite is the idle arrow, the on-sprite the pressed one
                const bool lit = sel && !r.disabled;
                const bool flashL = lit && flashMs > 0 && flashDir < 0, flashR = lit && flashMs > 0 && flashDir > 0;
                host.setEnabled(s.lOff, lit && !flashL);
                host.setEnabled(s.rOff, lit && !flashR);
                host.setEnabled(s.lOn, flashL);
                host.setEnabled(s.rOn, flashR);
                host.setSpriteColor(s.lOff, r.left ? kArrowLit : kArrowDim);
                host.setSpriteColor(s.rOff, r.right ? kArrowLit : kArrowDim);
                host.setEnabled(s.remap, sel && listening);
            }
        }
    }

    void pulse() {
        for (Slot& s : slots) {
            if (!s.remap || s.row != selected || !listening) continue;
            const double ph = std::fmod(ticks, static_cast<double>(kPulseTicks)) / (kPulseTicks - 1);
            const uint32_t a = static_cast<uint32_t>(std::max(0.0, std::min(255.0, kPulseAlpha * (1.0 - ph))));
            host.setSpriteColor(s.remap, (a << 24) | 0x00FFFF00u);
        }
    }

    void arrows() {
        const int n = static_cast<int>(rows.size());
        const int up = first > 0 ? 1 : 0, down = first + kVisible < n ? 1 : 0;
        if (up != upState) {
            upState = up;
            host.playAnimation(view, up ? "P1MenuUpOn" : "P1MenuUpOff");
        }
        if (down != downState) {
            downState = down;
            host.playAnimation(view, down ? "P1MenuDownOn" : "P1MenuDownOff");
        }
    }

    void measure() {
        for (int i = 0; i < kVisible; ++i) host.absolutePosition(slotGrp[i], slotX[i], slotY[i]);
        float w = 0, h = 0;
        if (host.size(slotGrp[0], w, h) && w > 0 && h > 0) {
            slotW = w;
            slotH = h;
        }
    }
};

OtterList::OtterList() : p_(new Impl) {}
OtterList::~OtterList() { close(); }

bool OtterList::open(const Vfs& vfs, SDL_Renderer* ren, const std::string& header, const std::string& title) {
    return open(vfs, ren, header, title, Spec{});
}

bool OtterList::open(const Vfs& vfs, SDL_Renderer* ren, const std::string& header, const std::string& title, const Spec& spec) {
    close();
    Impl& d = *p_;
    d.error.clear();
    d.scene = spec.scene;
    d.view = spec.view;
    d.menuNode = spec.menu;
    d.titleNode = spec.title;
    const std::string& kScene = d.scene;
    const std::string& kView = d.view;
    std::vector<uint8_t> bytes;
    if (!ren || !vfs.read(kScene, bytes)) {
        d.error = std::string(kScene) + " is not in the mounted data";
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
    if (!d.host.hasView(kView)) {
        d.error = std::string(kView) + " is not in " + kScene;
        d.host.unloadScene();
        return false;
    }
    OtterHost& h = d.host;
    d.tplChoice = h.find(kView, "ChoiceGRP");
    d.tplAction = h.find(kView, "AdvanceGRP");
    d.titleBig = h.find(kView, d.titleNode);
    d.titleSmall = h.find(kView, "Header_Text");
    d.menu = h.find(kView, d.menuNode);
    d.upGrp = h.find(kView, "UpArrowGrp");
    d.downGrp = h.find(kView, "DownArrowGRP");
    bool ok = d.tplChoice && d.tplAction && d.menu;
    for (int i = 0; i < kVisible; ++i) {
        d.slotGrp[i] = h.find(kView, "P1Slot" + std::to_string(i + 1));
        ok = ok && d.slotGrp[i];
    }
    if (!ok) {
        d.error = d.view + " has not the controls the list needs (ChoiceGRP / AdvanceGRP / P1Slot1..11)";
        h.unloadScene();
        return false;
    }
    h.deactivateAll();
    h.activateView(kView);
    h.playAnimation(kView, "P1MenuIntro");
    h.update(1);   // the activation animations place everything; measure after them
    d.measure();
    d.open = true;
    d.rows.clear();
    d.selected = d.first = 0;
    d.editing = d.listening = false;
    d.upState = d.downState = -1;
    d.ticks = 0;
    d.dirty = true;
    setTitle(header, title);
    return true;
}

void OtterList::close() {
    Impl& d = *p_;
    if (d.host.hasScene()) {
        d.slots.clear();   // the scene owns the controls; unloading frees them with it
        d.host.unloadScene();
    }
    d.open = false;
}

bool OtterList::isOpen() const { return p_->open; }
const std::string& OtterList::error() const { return p_->error; }

void OtterList::setTitle(const std::string& header, const std::string& title) {
    Impl& d = *p_;
    if (!d.open) return;
    d.host.setText(d.titleSmall, header);
    d.host.setText(d.titleBig, title);
}

void OtterList::setRows(const std::vector<Row>& rows) {
    Impl& d = *p_;
    bool sameShape = !d.dirty && rows.size() == d.rows.size();
    for (size_t i = 0; sameShape && i < rows.size(); ++i) sameShape = rows[i].kind == d.rows[i].kind;
    const bool changed = [&] {
        for (size_t i = 0; i < rows.size() && i < d.rows.size(); ++i) {
            const Row &a = rows[i], &b = d.rows[i];
            if (a.label != b.label || a.value != b.value || a.left != b.left || a.right != b.right || a.disabled != b.disabled) return true;
        }
        return rows.size() != d.rows.size();
    }();
    if (!changed) return;
    d.rows = rows;
    d.selected = rows.empty() ? 0 : std::max(0, std::min(d.selected, static_cast<int>(rows.size()) - 1));
    if (!sameShape) {
        d.dirty = true;
        return;
    }
    // same rows, other texts (a value changed, a pad was pressed): write the new texts into the slots that are already there
    for (Impl::Slot& s : d.slots) {
        const Row& r = d.rows[static_cast<size_t>(s.row)];
        d.host.setText(s.label, r.label);
        if (s.kind == Row::Kind::Choice) d.host.setText(s.value, r.value.empty() ? std::string(" ") : r.value);
    }
    d.applyStates();
}

void OtterList::setSelected(int index) {
    Impl& d = *p_;
    const int n = static_cast<int>(d.rows.size());
    index = n == 0 ? 0 : std::max(0, std::min(index, n - 1));
    if (index == d.selected) return;
    d.selected = index;
    d.editing = false;
    d.listening = false;
    d.dirty = true;   // the window may have to move; applyStates alone would do when it does not, rebuild is cheap
}

int OtterList::selected() const { return p_->selected; }
int OtterList::rowCount() const { return static_cast<int>(p_->rows.size()); }

void OtterList::setEditing(bool on) {
    if (p_->editing == on) return;
    p_->editing = on;
    p_->applyStates();
}

void OtterList::setListening(bool on) {
    if (p_->listening == on) return;
    p_->listening = on;
    p_->ticks = 0;
    p_->applyStates();
}

void OtterList::flashArrow(int dir) {
    p_->flashDir = dir;
    p_->flashMs = kFlashMs;
    p_->applyStates();
}

void OtterList::scroll(int rows) {
    Impl& d = *p_;
    const int n = static_cast<int>(d.rows.size());
    const int f = std::max(0, std::min(d.first + rows, std::max(0, n - kVisible)));
    if (f == d.first) return;
    d.first = f;
    if (d.selected < f) d.selected = f;
    if (d.selected >= f + kVisible) d.selected = f + kVisible - 1;
    d.dirty = true;
}

int OtterList::firstVisible() const { return p_->first; }

void OtterList::update(int dtMs) {
    Impl& d = *p_;
    if (!d.open) return;
    if (d.dirty) {
        d.rebuild();
        d.arrows();
    }
    if (d.flashMs > 0) {
        d.flashMs -= dtMs;
        if (d.flashMs <= 0) {
            d.flashMs = 0;
            d.applyStates();
        }
    }
    d.ticks += dtMs * 0.06;
    d.host.update(static_cast<float>(dtMs) * 0.06f);
    d.pulse();
}

void OtterList::draw(float originX, float originY, float scale) {
    Impl& d = *p_;
    if (!d.open) return;
    if (d.dirty) {
        d.rebuild();
        d.arrows();
    }
    d.ox = originX;
    d.oy = originY;
    d.scale = scale;
    d.host.draw(originX, originY, scale);
}

void OtterList::drawNote(const std::string& utf8, float centreX, float y, uint32_t argb, float scale, bool plate) {
    Impl& d = *p_;
    if (!d.open || utf8.empty()) return;
    d.gui.loadScene(d.scene);
    const GbsFont* f = d.gui.fontNamed("Dialogue Text");
    if (!f) return;
    d.gui.setViewport(d.ox, d.oy, d.scale);
    const float w = d.gui.textWidth(*f, utf8, scale);
    const Col c{static_cast<uint8_t>(argb >> 16), static_cast<uint8_t>(argb >> 8), static_cast<uint8_t>(argb), static_cast<uint8_t>(argb >> 24)};
    if (plate) d.gui.fillRect(centreX - w * 0.5f - 16, y - 6, w + 32, static_cast<float>(f->lineHeight) * scale + 12, Col{0, 0, 0, 200});
    d.gui.drawLine(*f, utf8, centreX - w * 0.5f, y, c, scale);
}

bool OtterList::rowRect(int index, float& x, float& y, float& w, float& h) const {
    const Impl& d = *p_;
    const int i = index - d.first;
    if (!d.open || i < 0 || i >= kVisible || index >= static_cast<int>(d.rows.size())) return false;
    x = d.slotX[i];
    y = d.slotY[i];
    w = d.slotW;
    h = d.slotH;
    return true;
}

int OtterList::rowAt(float cx, float cy) const {
    const Impl& d = *p_;
    for (int i = 0; i < kVisible && d.first + i < static_cast<int>(d.rows.size()); ++i)
        if (cx >= d.slotX[i] && cx < d.slotX[i] + d.slotW && cy >= d.slotY[i] && cy < d.slotY[i] + d.slotH) return d.first + i;
    return -1;
}

bool OtterList::panelRect(float& x, float& y, float& w, float& h) const {
    const Impl& d = *p_;
    const OtterHost::Ctl frame = d.host.find(d.menu, "Frame");
    if (!d.open || !frame || !d.host.absolutePosition(frame, x, y)) return false;
    return d.host.size(frame, w, h);
}

std::vector<std::string> OtterList::takeSounds() {
    std::vector<std::string> out;
    for (const OtterHost::Cue& c : p_->host.takeCues()) out.push_back(c.sound);
    return out;
}

int OtterList::lastBatchCount() const { return p_->host.lastBatchCount(); }

}  // namespace zengine
