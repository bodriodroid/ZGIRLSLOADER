#include "replays_screen.h"
#include "zloc.h"

#include <algorithm>
#include <cstdio>

namespace zengine {
namespace replayui {

namespace {
constexpr int kRowH = 28, kListX = 8, kListY = 36, kListW = 408, kListH = 292;
const Col kBg{16, 14, 22, 255}, kPanel{28, 26, 38, 255}, kLine{70, 64, 92, 255}, kGold{236, 214, 168, 255}, kText{220, 216, 230, 255},
    kDim{140, 134, 160, 255}, kSel{64, 52, 86, 255}, kBad{240, 120, 110, 255}, kBlue{150, 200, 255, 255};

std::string stageOf(const replay::Header& h, bool es) { return h.stage.empty() ? std::string(zloc::tr("(test stage)", "(escenario de prueba)")) : h.stage; }

std::string team(const replay::Team& t) {
    std::string s = t.fighter[0];
    for (int k = 1; k < t.n && k < 3; ++k) s += " + " + t.fighter[k];
    return s;
}
}  // namespace

void ReplaysScreen::begin(const std::string& lang) {
    lang_ = lang;
    list_ = replay::list(dir_);
    sel_ = 0;
    scroll_ = 0;
    askDelete_ = false;
    toast_.clear();
    toastMs_ = 0;
}

bool ReplaysScreen::onBack() {
    if (!askDelete_) return false;
    askDelete_ = false;
    return true;
}

std::string ReplaysScreen::missing(const replay::Entry& e) const {
    if (!has_) return std::string();
    std::string out;
    for (const replay::Team& t : e.head.side)
        for (int k = 0; k < t.n && k < 3; ++k)
            if (!has_(t.fighter[k]) && out.find(t.fighter[k]) == std::string::npos) out += (out.empty() ? "" : ", ") + t.fighter[k];
    return out;
}

bool ReplaysScreen::removeSelected() {
    if (list_.empty()) return false;
    const bool ok = replay::remove(dir_, list_[static_cast<size_t>(sel_)].number);
    list_ = replay::list(dir_);
    select(sel_);
    askDelete_ = false;
    return ok;
}

Out ReplaysScreen::playSelected() {
    Out o;
    if (list_.empty()) return o;
    const replay::Entry& e = list_[static_cast<size_t>(sel_)];
    if (const std::string m = missing(e); !m.empty()) {
        say(std::string(zloc::tr("Missing from the data: ", "Falta en los datos: ")) + m);
        return o;
    }
    if (!replay::load(dir_, e.number, o.head, o.frames)) {
        say(zloc::tr("This replay is damaged", "Este replay está dañado"));
        o = Out{};
        return o;
    }
    o.kind = Out::Kind::Play;
    o.number = e.number;
    return o;
}

void ReplaysScreen::ensureVisible() {
    const float top = static_cast<float>(sel_ * kRowH), bottom = top + kRowH;
    if (top < scroll_) scroll_ = top;
    if (bottom > scroll_ + kListH) scroll_ = bottom - kListH;
    scroll_ = std::max(0.f, scroll_);
}

Out ReplaysScreen::frame(Ui& ui, SDL_Renderer* r, int dtMs) {
    (void)r;
    Out out;
    toastMs_ = std::max(0, toastMs_ - dtMs);
    const int n = static_cast<int>(list_.size());
    const Rect list{kListX, kListY, kListW, kListH};
    const float maxScroll = static_cast<float>(std::max(0, n * kRowH - kListH));

    // ---- input
    if (ui.in.keyUp && sel_ > 0) { select(sel_ - 1); ensureVisible(); }
    if (ui.in.keyDown && sel_ + 1 < n) { select(sel_ + 1); ensureVisible(); }
    if (ui.in.enter && n > 0) out = playSelected();
    if (ui.in.pressed && list.contains(ui.in.mx, ui.in.my)) dragged_ = false;
    if (ui.in.down && list.contains(ui.in.pmx, ui.in.pmy)) {
        if (std::abs(ui.in.my - ui.in.pmy) > 6) dragged_ = true;
        if (dragged_) scroll_ -= static_cast<float>(ui.in.dragDy);
    }
    if (list.contains(ui.in.mx, ui.in.my)) scroll_ -= static_cast<float>(ui.in.wheel * 24);
    scroll_ = std::clamp(scroll_, 0.f, maxScroll);

    // ---- backdrop and title
    ui.fill(Rect{0, 0, 640, 360}, kBg);
    ui.text(10, 10, zloc::tr("REPLAYS", "REPLAYS"), kGold, 2);
    const std::string cnt = std::to_string(n) + (zloc::tr(" saved", " guardados"));
    ui.text(630 - Ui::textW(cnt), 16, cnt, kDim);
    ui.fill(list, kPanel);
    ui.outline(list, kLine);

    // ---- the list
    if (n == 0) {
        ui.textIn(Rect{list.x + 10, list.y + 90, list.w - 20, 12}, zloc::tr("No replays yet.", "Todavía no hay replays."), kText, true);
        ui.textIn(Rect{list.x + 10, list.y + 110, list.w - 20, 12},
                  zloc::tr("Every match against a person or the CPU is saved here when it ends.", "Cada combate contra una persona o la CPU se guarda aquí al terminar."),
                  kDim, true);
    }
    int clicked = -1;
    for (int i = 0; i < n; ++i) {
        const int y = list.y + i * kRowH - static_cast<int>(scroll_);
        if (y + kRowH < list.y || y > list.y + list.h) continue;
        const replay::Entry& e = list_[static_cast<size_t>(i)];
        // rows are clipped to the list by drawing the text only where the whole row is inside
        const Rect row{list.x + 1, y, list.w - 2, kRowH - 2};
        if (y < list.y || y + kRowH > list.y + list.h) continue;
        if (i == sel_) ui.fill(row, kSel);
        else if (row.contains(ui.in.mx, ui.in.my) && !ui.in.touchPointer) ui.fill(row, Col{40, 36, 56, 255});
        char id[16];
        std::snprintf(id, sizeof id, "#%04d", e.number);
        ui.text(row.x + 6, row.y + 3, id, kDim);
        const bool lacks = !missing(e).empty();
        ui.textIn(Rect{row.x + 56, row.y + 3, row.w - 62, 8}, team(e.head.side[0]) + (zloc::tr(" vs ", " contra ")) + team(e.head.side[1]), lacks ? kBad : kText);
        const int secs = static_cast<int>(e.head.ticks / 60);
        char len[16];
        std::snprintf(len, sizeof len, "%d:%02d", secs / 60, secs % 60);
        const std::string res = e.head.winner == 0 ? (zloc::tr("P1 wins", "gana J1")) : e.head.winner == 1 ? (zloc::tr("P2 wins", "gana J2")) : (zloc::tr("no result", "sin resultado"));
        ui.textIn(Rect{row.x + 56, row.y + 14, row.w - 62, 8}, stageOf(e.head, es()) + "  " + len + "  " + res + "  " + e.head.stamp, kDim);
        if (ui.in.released && !dragged_ && row.contains(ui.in.mx, ui.in.my) && row.contains(ui.in.pmx, ui.in.pmy)) clicked = i;
    }
    if (clicked >= 0) {
        if (clicked == sel_ && !askDelete_) out = playSelected();   // a second tap on the selected row plays it
        else select(clicked);
    }
    if (ui.in.released) dragged_ = false;

    // ---- the details of the selected replay
    const Rect det{424, kListY, 208, kListH};
    ui.fill(det, kPanel);
    ui.outline(det, kLine);
    if (n > 0) {
        const replay::Entry& e = list_[static_cast<size_t>(sel_)];
        const replay::Header& h = e.head;
        int y = det.y + 8;
        const auto line = [&](const std::string& label, const std::string& value, Col c = kText) {
            ui.text(det.x + 8, y, label, kDim);
            ui.textIn(Rect{det.x + 8, y + 10, det.w - 16, 8}, value, c);
            y += 24;
        };
        char id[24];
        std::snprintf(id, sizeof id, "round_%04d", e.number);
        line(zloc::tr("Replay", "Replay"), id, kBlue);
        line(zloc::tr("Player 1", "Jugador 1"), team(h.side[0]));
        line(zloc::tr("Player 2", "Jugador 2"), team(h.side[1]));
        line(zloc::tr("Stage", "Escenario"), stageOf(h, es()));
        line(zloc::tr("Rounds to win", "Rondas para ganar"), std::to_string(h.roundsToWin));
        line(zloc::tr("Round clock", "Reloj de ronda"), h.timeLimitSec > 0 ? std::to_string(h.timeLimitSec) + " s" : std::string(zloc::tr("Infinite", "Infinito")));
        line(zloc::tr("Saved", "Guardado"), h.stamp);
        if (const std::string m = missing(e); !m.empty()) {
            ui.text(det.x + 8, y, zloc::tr("Missing from the data:", "Falta en los datos:"), kBad);
            ui.textIn(Rect{det.x + 8, y + 10, det.w - 16, 8}, m, kBad);
        }
    }

    // ---- the buttons
    if (ui.button(900, Rect{8, 334, 120, 22}, zloc::tr("Watch", "Ver"), n > 0)) out = playSelected();
    if (ui.button(901, Rect{136, 334, 120, 22}, askDelete_ ? zloc::tr("Sure? Delete", "¿Seguro? Borrar") : zloc::tr("Delete", "Borrar"), n > 0, askDelete_)) {
        if (askDelete_) {
            if (removeSelected()) say(zloc::tr("Replay deleted", "Replay borrado"));
            else say(zloc::tr("Could not delete it", "No se pudo borrar"));
        } else {
            askDelete_ = true;
        }
    }
    if (ui.button(902, Rect{264, 334, 120, 22}, zloc::tr("< Back", "< Atrás"))) out.kind = Out::Kind::Back;

    if (toastMs_ > 0 && !toast_.empty()) {
        const int w = Ui::textW(toast_) + 16;
        const Rect t{(640 - w) / 2, 304, w, 20};
        ui.fill(t, Col{0, 0, 0, 220});
        ui.outline(t, kGold);
        ui.textIn(t, toast_, kText, true);
    }
    return out;
}

}  // namespace replayui
}  // namespace zengine
