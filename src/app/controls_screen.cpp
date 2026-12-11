// controls_screen.cpp - see controls_screen.h.
#include "controls_screen.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace zengine {
namespace controls {

namespace {

constexpr int kTabY = 36, kTabH = 18, kTabW = 104;
constexpr int kGridY = 82, kRowH = 18;
constexpr int kActionX = 24, kActionW = 132;
constexpr int kCellX[5] = {160, 240, 320, 402, 510};
constexpr int kCellW[5] = {78, 78, 78, 106, 106};
constexpr int kCaptureMs = 8000;
constexpr int kBtnBack = 7101, kBtnKeys = 7102, kBtnPad = 7103, kBtnTouch = 7104;

const Col kBack{16, 16, 22, 255};

std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

}  // namespace

void ControlsScreen::begin(const std::string& lang, int tab) {
    lang_ = lang.empty() ? "en" : lang;
    {
        const char* f = std::getenv("ZDROID_TOUCH");
        touch_ = SDL_GetNumTouchDevices() > 0 || (f && *f && *f != '0');
    }
    tab_ = std::clamp(tab, 0, 2);
    row_ = col_ = 0;
    capture_ = Capture::None;
    captureMs_ = 0;
    toast_.clear();
    toastMs_ = 0;
    prevL1_ = prevR1_ = false;
}

std::string ControlsScreen::actionName(int a) const {
    static const char* const abbr[pcin::kActionCount] = {"", "", "", "", "LP ", "MP ", "HP ", "LK ", "MK ", "HK ", ""};
    return std::string(abbr[a]) + pcin::actionLabel(a, es());
}

std::string ControlsScreen::cellText(int a, int col) const {
    const pcin::Bindings& b = pchost::config().player[player()];
    if (col < pcin::kKeySlots) {
        const int sc = b.key[a][col];
        if (sc == pcin::sc::kNone) return "-";
        const char* n = SDL_GetScancodeName(static_cast<SDL_Scancode>(sc));
        return n && *n ? n : "?";
    }
    const int bind = b.pad[a][col - pcin::kKeySlots];
    return bind == pcin::kNoPad ? "-" : pcin::padBindName(bind);
}

void ControlsScreen::save() {
    if (!pchost::saveConfig()) say(tr("Could not save the controls.", "No se pudieron guardar los controles."));
}

void ControlsScreen::beginCapture() {
    if (tab_ == 2) return;
    capture_ = col_ < pcin::kKeySlots ? Capture::Key : Capture::Pad;
    captureMs_ = kCaptureMs;
}

void ControlsScreen::cancelCapture() {
    capture_ = Capture::None;
    captureMs_ = 0;
}

bool ControlsScreen::onBack() {
    if (capture_ == Capture::None) return false;
    cancelCapture();
    return true;
}

std::string ControlsScreen::applyKey(int scancode) {
    cancelCapture();
    pcin::Config& cfg = pchost::config();
    const int lost = pcin::setKey(cfg, player(), row_, col_, scancode);
    if (lost == -2) return tr("That key is reserved (Esc, Backspace, Del, F1-F3, F11, F12).", "Esa tecla está reservada (Esc, Retroceso, Supr, F1-F3, F11, F12).");
    save();
    if (lost >= 0) return std::string(pcin::actionLabel(lost, es())) + tr(" lost that key.", " perdió esa tecla.");
    return "";
}

std::string ControlsScreen::applyPad(int bind) {
    cancelCapture();
    pcin::Config& cfg = pchost::config();
    const int slot = col_ - pcin::kKeySlots;
    const int lost = pcin::setPad(cfg, player(), row_, slot, bind);
    if (lost == -2) return tr("That input cannot be used.", "Esa entrada no se puede usar.");
    save();
    if (lost >= 0) return std::string(pcin::actionLabel(lost, es())) + tr(" lost that button.", " perdió ese botón.");
    return "";
}

std::string ControlsScreen::clearCell() {
    pcin::Config& cfg = pchost::config();
    if (col_ < pcin::kKeySlots) pcin::clearKey(cfg, player(), row_, col_);
    else pcin::clearPad(cfg, player(), row_, col_ - pcin::kKeySlots);
    save();
    return "";
}

std::string ControlsScreen::heldText(uint16_t bits) const {
    std::string s;
    for (int a = 0; a < pcin::kActionCount; ++a)
        if (bits & (1u << a)) s += (s.empty() ? "" : " ") + upper(pcin::actionId(a));
    return s.empty() ? "-" : s;
}

std::string ControlsScreen::padChoiceText(int p) const {
    const std::string& id = pchost::config().padId[p];
    const auto nameOf = [&](int i) { return i >= 0 && pads_ && i < static_cast<int>(pads_->pads().size()) ? pads_->pads()[static_cast<size_t>(i)].name : std::string(tr("none", "ninguno")); };
    if (id == "none") return tr("None", "Ninguno");
    if (id.empty()) return std::string(tr("Auto", "Auto")) + " (" + nameOf(pads_ ? pads_->assigned(p) : -1) + ")";
    if (pads_)
        for (const pchost::PadInfo& pi : pads_->pads())
            if (pi.id == id) return pi.name;
    return id.substr(0, 8) + ".. " + tr("(not connected)", "(sin conectar)");
}

void ControlsScreen::stepPadChoice(int p, int dir) {
    pcin::Config& cfg = pchost::config();
    std::vector<std::string> ids = {"", "none"};
    if (pads_)
        for (const pchost::PadInfo& pi : pads_->pads()) ids.push_back(pi.id);
    int idx = 0;
    for (size_t i = 0; i < ids.size(); ++i)
        if (ids[i] == cfg.padId[p]) idx = static_cast<int>(i);
    const int n = static_cast<int>(ids.size());
    idx = ((idx + dir) % n + n) % n;
    cfg.padId[p] = ids[static_cast<size_t>(idx)];
    const int other = 1 - p;
    if (!cfg.padId[p].empty() && cfg.padId[p] != "none" && cfg.padId[other] == cfg.padId[p]) cfg.padId[other].clear();   // one pad, one player
    save();
}

Out ControlsScreen::frame(Ui& ui, SDL_Renderer*, int dtMs) {
    Out out;
    Input& in = ui.in;
    toastMs_ = std::max(0, toastMs_ - dtMs);

    const bool l1 = in.gpL1, r1 = in.gpR1;
    const bool l1Edge = l1 && !prevL1_, r1Edge = r1 && !prevR1_;
    prevL1_ = l1;
    prevR1_ = r1;

    if (capture_ != Capture::None) {
        // the input this frame is what is being waited for: nothing else may use it
        captureMs_ -= dtMs;
        if (captureMs_ <= 0) {
            cancelCapture();
        } else if (capture_ == Capture::Key && in.keyCaptured >= 0 && in.keyCaptured != pcin::sc::Escape) {
            say(applyKey(in.keyCaptured));
        } else if (capture_ == Capture::Pad && in.padCaptured != pcin::kNoPad) {
            say(applyPad(in.padCaptured));
        } else if (in.pressed) {
            cancelCapture();   // a click anywhere else
        }
    } else {
        // ---- tabs
        int tab = tab_;
        if (in.tab || r1Edge) tab = (tab_ + 1) % 3;
        if (l1Edge) tab = (tab_ + 2) % 3;
        if (in.pressed)
            for (int t = 0; t < 3; ++t)
                if (Rect{kActionX + t * (kTabW + 4), kTabY, kTabW, kTabH}.contains(in.pmx, in.pmy)) tab = t;
        if (tab != tab_) {
            tab_ = tab;
            row_ = col_ = 0;
        }

        if (tab_ != 2) {
            if (in.keyDown) row_ = (row_ + 1) % pcin::kActionCount;
            if (in.keyUp) row_ = (row_ + pcin::kActionCount - 1) % pcin::kActionCount;
            if (in.right) col_ = std::min(col_ + 1, kCols - 1);
            if (in.left) col_ = std::max(col_ - 1, 0);
            if (in.enter) beginCapture();
            if (in.backspace || in.keyCaptured == pcin::sc::Delete) say(clearCell());
            if (in.pressed)
                for (int a = 0; a < pcin::kActionCount; ++a)
                    for (int c = 0; c < kCols; ++c)
                        if (Rect{kCellX[c], kGridY + a * kRowH, kCellW[c], kRowH - 2}.contains(in.pmx, in.pmy)) {
                            row_ = a;
                            col_ = c;
                            beginCapture();
                        }
        } else {
            if (in.keyDown) row_ = std::min(row_ + 1, 2);
            if (in.keyUp) row_ = std::max(row_ - 1, 0);
            const int dir = (in.right || in.enter ? 1 : 0) - (in.left ? 1 : 0);
            if (dir) {
                if (row_ < 2) stepPadChoice(row_, dir);
                else {
                    pcin::Config& cfg = pchost::config();
                    cfg.axisThreshold = std::clamp(cfg.axisThreshold + dir * 1000, 4000, 30000);
                    save();
                }
            }
            if (in.pressed)
                for (int r = 0; r < 3; ++r) {
                    const Rect row{24, 156 + r * 24, 592, 20};
                    if (!row.contains(in.pmx, in.pmy)) continue;
                    row_ = r;
                    const int d = in.pmx < row.x + row.w / 2 ? -1 : 1;
                    if (r < 2) stepPadChoice(r, d);
                    else {
                        pcin::Config& cfg = pchost::config();
                        cfg.axisThreshold = std::clamp(cfg.axisThreshold + d * 1000, 4000, 30000);
                        save();
                    }
                }
        }
    }

    // ---- draw
    ui.fill(Rect{0, 0, 640, 360}, kBack);
    ui.text(kActionX, 10, tr("Controls", "Controles"), kAccent, 2);
    const char* tabs[3] = {tr("Player 1", "Jugador 1"), tr("Player 2", "Jugador 2"), tr("Gamepads", "Mandos")};
    for (int t = 0; t < 3; ++t) {
        const Rect r{kActionX + t * (kTabW + 4), kTabY, kTabW, kTabH};
        ui.fill(r, t == tab_ ? Col{150, 48, 86, 255} : kPanel2);
        ui.outline(r, t == tab_ ? kAccent : kLine);
        ui.textIn(r, tabs[t], t == tab_ ? kText : kDim, true);
    }
    ui.text(kActionX + 3 * (kTabW + 4) + 8, kTabY + 5, tr("TAB / L1 R1: switch page", "TAB / L1 R1: cambiar de página"), kDim);

    if (tab_ == 2) drawPads(ui, out);
    else drawPlayer(ui, out);

    // ---- bottom line: what is going on / the keys
    const std::string hint = capture_ == Capture::Key   ? tr("Press the new key for this action...  (Esc cancels)", "Pulsa la nueva tecla para esta acción...  (Esc cancela)")
                             : capture_ == Capture::Pad ? tr("Press the new gamepad button or stick direction...  (wait to cancel)", "Pulsa el nuevo botón o dirección del mando...  (espera para cancelar)")
                             : tab_ == 2                ? tr("UP/DOWN pick   LEFT/RIGHT change   ESC back", "ARRIBA/ABAJO elegir   IZQ/DER cambiar   ESC atrás")
                             : touch_                   ? tr("Tap a cell, then press the key / pad button   (for a keyboard or gamepad)", "Toca una celda y pulsa la tecla / botón   (para teclado o mando)")
                                                        : tr("Arrows move  ENTER/click: set  DEL: clear  ESC back",
                                                             "Flechas mover  ENTER/clic: asignar  SUPR: borrar  ESC atrás");
    ui.text(kActionX, 322, Ui::fit(hint, 592), capture_ != Capture::None ? kWarn : kDim);
    if (toastMs_ > 0 && !toast_.empty()) {
        const std::string t = Ui::fit(toast_, 580);
        const Rect r{kActionX, 336, Ui::textW(t) + 12, 16};
        ui.fill(r, Col{10, 10, 16, 240});
        ui.outline(r, kWarn);
        ui.text(r.x + 6, r.y + 4, t, kText);
    }
    if (in.back && capture_ == Capture::None) out.done = true;
    return out;
}

void ControlsScreen::drawPlayer(Ui& ui, Out& out) {
    // column titles
    ui.text(kActionX, kGridY - 12, tr("Action", "Acción"), kDim);
    for (int c = 0; c < kCols; ++c) {
        const std::string t = c < pcin::kKeySlots ? std::string(tr("Key ", "Tecla ")) + std::to_string(c + 1) : std::string(tr("Pad ", "Mando ")) + std::to_string(c - pcin::kKeySlots + 1);
        ui.text(kCellX[c], kGridY - 12, t, kDim);
    }
    for (int a = 0; a < pcin::kActionCount; ++a) {
        const int y = kGridY + a * kRowH;
        if (a == row_) ui.fill(Rect{kActionX - 4, y - 1, 600 + 8, kRowH}, Col{30, 30, 44, 255});
        ui.text(kActionX, y + 4, Ui::fit(actionName(a), kActionW), a == row_ ? kText : kDim);
        for (int c = 0; c < kCols; ++c) {
            const Rect cell{kCellX[c], y, kCellW[c], kRowH - 2};
            const bool sel = a == row_ && c == col_;
            const bool waiting = sel && capture_ != Capture::None;
            ui.fill(cell, waiting ? kAccent : Col{22, 22, 32, 255});
            ui.outline(cell, sel ? kAccent : kLine);
            const std::string t = waiting ? "..." : cellText(a, c);
            ui.textIn(cell, t, t == "-" ? Col{96, 96, 112, 255} : kText, true);
        }
    }
    // footer buttons
    const Rect bk{kActionX, 290, 150, 20}, bp{kActionX + 156, 290, 150, 20}, bb{616 - 96, 290, 96, 20};
    if (ui.button(kBtnKeys, bk, tr("Default keys", "Teclas por defecto"))) {
        pcin::restoreKeys(pchost::config(), player());
        save();
        say(tr("Keys restored.", "Teclas restauradas."));
    }
    if (ui.button(kBtnPad, bp, tr("Default pad", "Mando por defecto"))) {
        pcin::restorePad(pchost::config(), player());
        save();
        say(tr("Gamepad buttons restored.", "Botones del mando restaurados."));
    }
    if (touch_ && ui.button(kBtnTouch, Rect{kActionX + 312, 290, 150, 20}, tr("Touch layout", "Pad táctil"))) out.touchLayout = true;
    if (ui.button(kBtnBack, bb, tr("Back", "Volver"))) out.done = true;
}

void ControlsScreen::drawPads(Ui& ui, Out& out) {
    const pcin::Config& cfg = pchost::config();
    const size_t n = pads_ ? pads_->pads().size() : 0;
    ui.text(kActionX, 66, std::string(tr("Gamepads found: ", "Mandos encontrados: ")) + std::to_string(n), kText);
    for (size_t i = 0; i < n && i < 4; ++i) {
        const pchost::PadInfo& pi = pads_->pads()[i];
        ui.text(kActionX + 8, 80 + static_cast<int>(i) * 12,
                Ui::fit(std::to_string(i + 1) + ". " + pi.name + (pi.standard ? "" : tr("  (generic layout)", "  (disposición genérica)")), 580), kDim);
    }
    if (n == 0) ui.text(kActionX + 8, 80, tr("None. Plug one in: it is picked up at once.", "Ninguno. Conecta uno: se detecta al instante."), kDim);

    const char* names[3] = {tr("Player 1 uses", "Jugador 1 usa"), tr("Player 2 uses", "Jugador 2 usa"), tr("Stick sensitivity", "Sensibilidad del stick")};
    for (int r = 0; r < 3; ++r) {
        const Rect row{kActionX, 156 + r * 24, 592, 20};
        const bool sel = r == row_;
        ui.fill(row, sel ? Col{40, 34, 52, 255} : Col{22, 22, 32, 255});
        ui.outline(row, sel ? kAccent : kLine);
        ui.text(row.x + 8, row.y + 6, names[r], sel ? kText : kDim);
        std::string v;
        if (r < 2) v = padChoiceText(r);
        else v = std::to_string(cfg.axisThreshold) + tr("  (lower = more sensitive)", "  (menos = más sensible)");
        ui.text(row.x + 190, row.y + 6, Ui::fit("< " + v + " >", row.w - 198), sel ? kText : kDim);
    }

    // live read-out: what each player's pad is pressing right now (the same bits the match reads)
    ui.text(kActionX, 238, tr("Test (press buttons on a pad):", "Prueba (pulsa botones en un mando):"), kDim);
    for (int p = 0; p < pcin::kPlayers; ++p) {
        const uint16_t bits = pads_ ? pads_->held(p) : 0;
        ui.text(kActionX + 8, 254 + p * 14, Ui::fit((p == 0 ? "P1: " : "P2: ") + heldText(bits), 580), bits ? kGood : kDim);
    }
    if (touch_ && ui.button(kBtnTouch, Rect{kActionX, 290, 150, 20}, tr("Touch layout", "Pad táctil"))) out.touchLayout = true;
    if (ui.button(kBtnBack, Rect{616 - 96, 290, 96, 20}, tr("Back", "Volver"))) out.done = true;
}

}  // namespace controls
}  // namespace zengine
