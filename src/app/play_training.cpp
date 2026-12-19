// play_training.cpp - Training Mode: the dummy, the meter, the input display (the options the game keeps in trainingopt.ini).
//
// What the exe has (strings and menu inis of SkullGirls.exe): OPT_STR_TRAINING_CPU_DIFFICULTY, TrainingKeepMeter, the Training Options page
// (trainingopt.ini / trainingoptInGame.ini) and the in-game training HUD.  Those inis are not in the data this loader runs on, so the page
// here is the loader's own: it keeps the options that can be done with the fight engine as it is.  Not done: dummy that blocks after the first
// hit, counter-hit / tech settings, health that regenerates after a pause (the engine's training mode tops life up every tick), hunger and
// ammo options of Umbrella and Black Dahlia.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "play.h"
#include "savini.h"

namespace zengine {
namespace play {

namespace {
constexpr float kCanvas = 0.5f;   // 1280x720 canvas -> 640x360 logical
constexpr int kRowPitch = 39;

struct Row {
    const char* key;                 // SavIni "training" key
    const char* en;
    const char* es;
    int n;                           // choices
    const char* choiceEn[6];
    const char* choiceEs[6];
};
const Row kRows[] = {
    {"dummy", "Dummy", "Maniquí", 6,
     {"CPU", "Stand", "Crouch", "Jump", "Block (standing)", "Block (crouching)"},
     {"CPU", "De pie", "Agachado", "Salta", "Bloquea (de pie)", "Bloquea (agachado)"}},
    {"cpudiff", "CPU difficulty", "Dificultad de la CPU", 3, {"Easy", "Normal", "Hard"}, {"Fácil", "Normal", "Difícil"}},
    {"meter", "Super meter", "Barra de super", 3, {"Normal", "P1 full", "Both full"}, {"Normal", "J1 llena", "Ambos llenas"}},
    {"inputs", "Input display", "Entradas en pantalla", 2, {"Off", "Player 1"}, {"No", "Jugador 1"}},
    {"boxes", "Hit boxes", "Cajas de golpe", 2, {"Off", "On"}, {"No", "Sí"}},
};
constexpr int kRowCount = static_cast<int>(sizeof(kRows) / sizeof(kRows[0]));

std::string upperText(std::string s) {
    for (char& c : s)
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);
    return s;
}
}  // namespace

int PlayScreen::trainGet(int row) const {
    switch (row) {
        case 0: return train_.dummy;
        case 1: return train_.cpuDiff;
        case 2: return train_.meter;
        case 3: return train_.inputs;
        case 4: return showBoxes_ ? 1 : 0;
    }
    return 0;
}

void PlayScreen::trainSet(int row, int v) {
    v = std::clamp(v, 0, kRows[row].n - 1);
    switch (row) {
        case 0: train_.dummy = v; break;
        case 1: train_.cpuDiff = v; difficulty_ = v; break;
        case 2: train_.meter = v; break;
        case 3: train_.inputs = v; inputHist_.clear(); break;
        case 4: showBoxes_ = v != 0; break;
    }
    SavIni::shared().setInt("training", kRows[row].key, v);
}

void PlayScreen::loadTrainOpts() {
    SavIni& s = SavIni::shared();
    train_.dummy = std::clamp(s.getInt("training", "dummy", 0), 0, kRows[0].n - 1);
    train_.cpuDiff = std::clamp(s.getInt("training", "cpudiff", difficulty_), 0, 2);
    train_.meter = std::clamp(s.getInt("training", "meter", 0), 0, kRows[2].n - 1);
    train_.inputs = std::clamp(s.getInt("training", "inputs", 0), 0, 1);
    // capture aids: ZDROID_TRAIN_DUMMY / _METER / _INPUTS override what the page has saved
    if (const char* e = std::getenv("ZDROID_TRAIN_DUMMY")) train_.dummy = std::clamp(std::atoi(e), 0, kRows[0].n - 1);
    if (const char* e = std::getenv("ZDROID_TRAIN_METER")) train_.meter = std::clamp(std::atoi(e), 0, kRows[2].n - 1);
    if (const char* e = std::getenv("ZDROID_TRAIN_INPUTS")) train_.inputs = std::clamp(std::atoi(e), 0, 1);
    if (const int b = s.getInt("training", "boxes", -1); b >= 0) showBoxes_ = b != 0;   // what the page saved; none saved = the developer option's
    difficulty_ = train_.cpuDiff;
    inputHist_.clear();
}

// The pad the second fighter gets in Training: what the Dummy row says, or the CPU's own when it says CPU.
uint16_t PlayScreen::trainingDummyPad(uint16_t cpuPad) const {
    using namespace fight;
    if (!training_ || lessonMode_ || train_.dummy == 0) return cpuPad;
    const Fighter& a = st_.p[1];
    const Fighter& b = st_.p[0];
    // "back" is the direction away from the other fighter (the same sign convention the CPU's own block uses)
    const uint16_t away = fromFixed(b.x - a.x) > 0 ? kLeft : kRight;
    switch (train_.dummy) {
        case 1: return 0;                                   // stand
        case 2: return kDown;                               // crouch
        case 3: return a.airborne ? uint16_t(0) : kUp;      // jump again as soon as it lands
        case 4: return away;                                // block, standing
        case 5: return static_cast<uint16_t>(away | kDown); // block, crouching
    }
    return cpuPad;
}

// Every tick of the fight: keep the bars up and write the input history.
void PlayScreen::trainingTick(uint16_t p1) {
    if (!training_ || lessonMode_ || !foitMode_ || !foit_ || !foit_->fighting()) return;
    if (train_.meter >= 1) foit_->fillMeter(0);
    if (train_.meter >= 2) foit_->fillMeter(1);
    if (!train_.inputs) return;
    if (!inputHist_.empty() && inputHist_.back().pad == p1) {
        ++inputHist_.back().ticks;
    } else {
        if (inputHist_.empty() && p1 == 0) return;   // nothing pressed since the start
        inputHist_.push_back({p1, 1});
        if (inputHist_.size() > 16) inputHist_.erase(inputHist_.begin());
    }
}

// The input history, numpad notation (5 = neutral, 6 = towards the other fighter) with the buttons after it.
void PlayScreen::drawTrainingInputs(Ui& ui) {
    if (!training_ || lessonMode_ || !train_.inputs || overlay_ != Overlay::None) return;
    using namespace fight;
    const int x = 6, y0 = 96, pitch = 11;
    const int n = static_cast<int>(inputHist_.size());
    ui.fill(Rect{x - 3, y0 - 3, 112, std::max(1, n) * pitch + 6}, Col{0, 0, 0, 120});
    for (int i = 0; i < n; ++i) {
        const InputPress& e = inputHist_[static_cast<size_t>(n - 1 - i)];   // the newest on top
        const bool l = e.pad & kLeft, r = e.pad & kRight, u = e.pad & kUp, d = e.pad & kDown;
        const bool faceRight = st_.p[0].x <= st_.p[1].x;    // P1's own "forward"
        const bool fwd = faceRight ? r : l, back = faceRight ? l : r;
        int dir = 5;
        if (d) dir = fwd ? 3 : back ? 1 : 2;
        else if (u) dir = fwd ? 9 : back ? 7 : 8;
        else if (fwd) dir = 6;
        else if (back) dir = 4;
        std::string t(1, static_cast<char>('0' + dir));
        static const struct { uint16_t bit; const char* n; } kBtn[] = {{kLP, "LP"}, {kMP, "MP"}, {kHP, "HP"}, {kLK, "LK"}, {kMK, "MK"}, {kHK, "HK"}};
        for (const auto& b : kBtn)
            if (e.pad & b.bit) t += std::string(" ") + b.n;
        ui.text(x, y0 + i * pitch, t, i == 0 ? Col{255, 236, 150, 255} : Col{210, 210, 210, 255});
        const std::string f = std::to_string(std::min(e.ticks, 99));
        ui.text(x + 100 - Ui::textW(f), y0 + i * pitch, f, Col{150, 150, 160, 255});
    }
}

// The Training Options page (the same dialog as the developer options).
void PlayScreen::drawTrainingOpts(Ui& ui, SDL_Renderer* r) {
    hudInit(r);
    const bool es = lang_ == "es";
    const GbsSceneView* v = hudOk_ && hud_.scene() ? hud_.scene()->view("MediumOptions1P") : nullptr;
    float rowX = 388, rowY = 176, rowW = 507;
    if (v) {
        hud_.setViewport(0, 0, kCanvas);
        const std::string title = es ? "MODO ENTRENAMIENTO" : "TRAINING OPTIONS";
        hud_.drawView(*v, [&](const GbsNode& n, NodeState& st) {
            if (n.name == "BGFade") st.fallback = Col{0, 0, 0, 160};
            else if (n.name == "ChoiceGRP" || n.name == "AdvanceGRP" || n.name == "ConfirmGRP" || n.name == "SlotGRP" ||
                     n.name == "ArrowGroup" || n.name == "P2Menu" || n.name == "ActionFrame" || n.name == "Copy of ActionFrame")
                st.hide = true;
            else if (n.name == "Header_Text" || n.name == "Player1Label") { st.hasText = true; st.text = "TRAINING"; }
            else if (n.name == "P1TitleTxt") st.hide = true;
        });
        if (const GbsFont* f = hud_.fontNamed("Big Options w Wings")) {
            const float sc = 0.40f, w = hud_.textWidth(*f, title, sc);
            hud_.drawLine(*f, title, 642 - w / 2, 151 - f->lineHeight * sc / 2, Col{255, 255, 255, 255}, sc);
        }
    } else {
        ui.fill(Rect{0, 0, 640, 360}, Col{0, 0, 0, 170});
        ui.fill(Rect{177, 92, 288, 202}, Col{10, 8, 12, 245});
        ui.outline(Rect{177, 92, 288, 202}, Col{190, 120, 90, 255});
    }
    constexpr float kLArrow = 292, kValueC = 392, kRArrow = 468;
    const int n = kRowCount + 1;   // the options + Back
    trainSel_ = std::clamp(trainSel_, 0, n - 1);
    int act = -1, step = 0;
    if (ui.in.keyDown) trainSel_ = (trainSel_ + 1) % n;
    if (ui.in.keyUp) trainSel_ = (trainSel_ + n - 1) % n;
    if (ui.in.left) step = -1;
    if (ui.in.right) step = +1;
    if (ui.in.enter) act = trainSel_;
    const auto rowAt = [&](int px, int py) {
        for (int i = 0; i < n; ++i) {
            const Rect rr{static_cast<int>((rowX - 10) * kCanvas), static_cast<int>((rowY + i * kRowPitch) * kCanvas),
                          static_cast<int>((rowW + 20) * kCanvas), static_cast<int>(kRowPitch * kCanvas)};
            if (rr.contains(px, py)) return i;
        }
        return -1;
    };
    if (ui.in.pressed)
        if (const int rI = rowAt(ui.in.mx, ui.in.my); rI >= 0) trainSel_ = rI;
    if (ui.in.released && overlayT_ > 8) {
        const int r0 = rowAt(ui.in.pmx, ui.in.pmy), r1 = rowAt(ui.in.mx, ui.in.my);
        if (r0 >= 0 && r0 == r1) {
            trainSel_ = r0;
            if (r0 < kRowCount) {   // a value row: the left half of the value column lowers, the right half raises
                const float cx = static_cast<float>(ui.in.mx) / kCanvas - rowX;
                step = cx >= kLArrow - 30 && cx < kValueC ? -1 : +1;
            } else {
                act = r0;
            }
        }
    }
    if (trainSel_ < kRowCount && step != 0) trainSet(trainSel_, trainGet(trainSel_) + step);
    else if (trainSel_ < kRowCount && act == trainSel_) trainSet(trainSel_, (trainGet(trainSel_) + 1) % kRows[trainSel_].n);   // Enter cycles
    if (act == kRowCount) {   // Back
        openOverlay(Overlay::Pause);
        menuSel_ = 3;
        return;
    }
    for (int i = 0; i < n; ++i) {
        const float y = rowY + static_cast<float>(i) * kRowPitch;
        const bool on = i == trainSel_;
        const bool isBack = i == kRowCount;
        const std::string label = isBack ? tr("Back", "Back") : std::string(es ? kRows[i].es : kRows[i].en);
        if (!hudOk_) {
            ui.text(190, 108 + i * 18, (on ? "> " : "  ") + label, kText);
            continue;
        }
        drawMenuRow(rowX, y, rowW, label, on, true);
        if (isBack) continue;
        const int idx = trainGet(i);
        SDL_Texture* arrow = hud_.texture(on ? "Textures/MainMenu/arrow02.png" : "Textures/MainMenu/arrow01.png");
        if (arrow) {
            if (idx > 0) hud_.drawTexture(arrow, rowX + kLArrow, y + 4, 21, 29, 0, 0, 0, true, false);
            if (idx < kRows[i].n - 1) hud_.drawTexture(arrow, rowX + kRArrow, y + 4, 21, 29);
        }
        if (const GbsFont* f = hud_.fontNamed("Dialogue Text")) {
            const std::string t = es ? kRows[i].choiceEs[idx] : kRows[i].choiceEn[idx];
            const float w = hud_.textWidth(*f, t, 1.0f);
            hud_.drawLine(*f, t, rowX + kValueC - w / 2, y + 3, on ? Col{255, 255, 255, 255} : Col{226, 222, 212, 255}, 1.0f);
        }
    }
}

}  // namespace play
}  // namespace zengine
