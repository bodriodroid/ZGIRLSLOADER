#include "mods_screen.h"
#include "zloc.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>

namespace zengine {
namespace modsui {

namespace {
constexpr int kRowH = 36;
constexpr Rect kListBox{12, 66, 364, 234};
constexpr Rect kDetailBox{384, 66, 244, 234};
constexpr int kListInnerH = 234 - 4;
constexpr int kSwitchW = 64;
constexpr int kDetailCols = (244 - 16) / 8;

const char* kindOf(Tab t) { return t == Tab::Packs ? "pack" : t == Tab::Mods ? "mod" : "stage"; }
bool hasSwitch(Tab t) { return t == Tab::Packs || t == Tab::Mods || t == Tab::Stages; }

std::string cap(std::string s) {
    if (!s.empty()) s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
    return s;
}

// The first `n` glyphs of `s` (UTF-8); `rest` gets what is left.
std::string takeGlyphs(const std::string& s, int n, std::string* rest) {
    size_t i = 0;
    for (int k = 0; k < n && i < s.size(); ++k) Ui::nextCodepoint(s, i);
    if (rest) *rest = s.substr(i);
    return s.substr(0, i);
}

// `s` clipped to `widthPx` keeping its END (a path: the folder's own name matters more than where it lives).
std::string fitTail(const std::string& s, int widthPx) {
    const int cols = widthPx / 8;
    const int n = Ui::glyphCount(s);
    if (n <= cols || cols < 3) return Ui::fit(s, widthPx);
    size_t i = 0;
    for (int k = 0; k < n - (cols - 2); ++k) Ui::nextCodepoint(s, i);
    return ".." + s.substr(i);
}

Col statusCol(Status s) {
    switch (s) {
        case Status::Loaded: return kGood;
        case Status::PendingOn:
        case Status::PendingOff:
        case Status::Idle: return kWarn;
        case Status::Blocked: return kBad;
        case Status::Off: return Col{96, 96, 120, 255};
        default: return kLine;
    }
}
}  // namespace

std::vector<std::string> wrap(const std::string& s, int cols) {
    std::vector<std::string> out;
    if (cols < 1) return out;
    size_t pos = 0;
    while (true) {   // paragraph by paragraph
        size_t nl = s.find('\n', pos);
        if (nl == std::string::npos) nl = s.size();
        const std::string para = s.substr(pos, nl - pos);
        std::string line;
        int lw = 0;
        size_t p = 0;
        while (p < para.size()) {
            size_t sp = para.find(' ', p);
            if (sp == std::string::npos) sp = para.size();
            std::string word = para.substr(p, sp - p);
            p = sp + 1;
            if (word.empty()) continue;
            int wl = Ui::glyphCount(word);
            while (wl > cols) {   // longer than a line: cut it
                if (lw > 0) {
                    out.push_back(line);
                    line.clear();
                    lw = 0;
                }
                std::string rest;
                out.push_back(takeGlyphs(word, cols, &rest));
                word = rest;
                wl -= cols;
            }
            if (lw == 0) {
                line = word;
                lw = wl;
            } else if (lw + 1 + wl <= cols) {
                line += ' ' + word;
                lw += 1 + wl;
            } else {
                out.push_back(line);
                line = word;
                lw = wl;
            }
        }
        out.push_back(line);   // an empty paragraph is an empty line
        if (nl >= s.size()) break;
        pos = nl + 1;
    }
    return out;
}

// ---------------------------------------------------------------------------------------------------------------- model
void ModsScreen::setReport(const modsdir::Report* rep, const std::string& dataRoot) {
    rep_ = rep;
    dataRoot_ = dataRoot;
    want_.clear();
    leaveWarned_ = false;
}

void ModsScreen::begin(const std::string& lang) {
    lang_ = lang.empty() ? "en" : lang;
    toast_.clear();
    toastMs_ = 0;
    leaveWarned_ = false;
    sel_ = 0;
    scroll_ = 0;
    dragged_ = false;
    tab_ = Tab::Packs;   // open on the first tab that has something in it
    for (Tab t : {Tab::Packs, Tab::Mods, Tab::Stages}) {
        if (!rows(t).empty()) {
            tab_ = t;
            break;
        }
    }
}

void ModsScreen::setTab(Tab t) {
    if (t == tab_) return;
    tab_ = t;
    sel_ = 0;
    scroll_ = 0;
}

void ModsScreen::reloaded() {
    leaveWarned_ = false;
    say(zloc::tr("RELOADED: THE DATA WAS READ AGAIN", "RECARGADO: SE LEYERON LOS DATOS DE NUEVO"));
}

std::string ModsScreen::root() const {
    if (rep_ && !rep_->root.empty()) return rep_->root;
    return dataRoot_ + "/mods";
}

bool ModsScreen::enabledNow(const modsdir::Item& m) const {
    const auto it = want_.find(m.kind + ":" + m.id);
    return it != want_.end() ? it->second : m.enabled;
}

int ModsScreen::pending() const {
    int n = 0;
    if (rep_)
        for (const modsdir::Item& m : rep_->items) n += enabledNow(m) != m.enabled;
    return n;
}

Status ModsScreen::statusOf(const modsdir::Item& m) const {
    const bool now = enabledNow(m);
    if (m.blocked) return Status::Blocked;
    if (now && !m.enabled) return Status::PendingOn;
    if (!now && m.enabled) return Status::PendingOff;
    if (!now) return Status::Off;
    return m.mounted ? Status::Loaded : Status::Idle;
}

bool ModsScreen::toggle(const std::string& key) {
    if (!rep_) return false;
    for (const modsdir::Item& m : rep_->items) {
        if (m.kind + ":" + m.id != key) continue;
        const bool now = !enabledNow(m);
        if (!modsdir::setItemEnabled(dataRoot_, m, now)) {   // the folder is read-only: nothing changed
            say(zloc::tr("THE MODS FOLDER IS NOT WRITABLE", "NO SE PUEDE ESCRIBIR EN LA CARPETA DE MODS"));
            return false;
        }
        want_[key] = now;
        leaveWarned_ = false;
        return true;
    }
    return false;
}

int ModsScreen::setAll(Tab t, bool on) {
    if (!rep_ || !hasSwitch(t)) return 0;
    int n = 0;
    for (const modsdir::Item& m : rep_->items) {
        if (m.kind != kindOf(t) || enabledNow(m) == on) continue;
        if (toggle(m.kind + ":" + m.id)) ++n;
    }
    return n;
}

std::vector<Row> ModsScreen::rows(Tab t) const {
    std::vector<Row> out;
    if (!rep_) return out;
    const modsdir::Report& rep = *rep_;
    if (hasSwitch(t)) {
        for (const modsdir::Item& m : rep.items) {
            if (m.kind != kindOf(t)) continue;
            Row r;
            r.key = m.kind + ":" + m.id;
            r.item = &m;
            r.title = m.name.empty() ? m.id : m.name;
            std::string sub;
            auto add = [&](const std::string& part) {
                if (!sub.empty()) sub += " / ";
                sub += part;
            };
            if (!m.version.empty() && m.version != "0.1") add("v" + m.version);
            add(std::to_string(m.files) + " " + zloc::tr("files", "archivos"));
            if (!m.author.empty()) add(std::string(zloc::tr("by ", "de ")) + m.author);
            r.sub = sub;
            r.status = statusOf(m);
            out.push_back(std::move(r));
        }
        return out;
    }
    if (t == Tab::Colours) {
        size_t i = 0;
        while (i < rep.pal.entries.size()) {   // one row per character; its colours are the detail
            const std::string ch = rep.pal.entries[i].character;
            Row r;
            r.title = cap(ch);
            size_t n = 0;
            for (; i < rep.pal.entries.size() && rep.pal.entries[i].character == ch; ++i, ++n) r.lines.push_back(rep.pal.entries[i].label);
            r.sub = std::to_string(n) + " " + (n == 1 ? zloc::tr("colour", "color") : zloc::tr("colours", "colores"));
            out.push_back(std::move(r));
        }
        return out;
    }

    // ---- Info
    auto info = [&](const std::string& title, const std::string& sub, std::vector<std::string> lines, Status st = Status::ReadOnly) {
        Row r;
        r.title = title;
        r.sub = sub;
        r.lines = std::move(lines);
        r.status = st;
        out.push_back(std::move(r));
    };
    info(zloc::tr("Folder", "Carpeta"), root(),
         {root(), std::string(zloc::tr("Load order, the last one wins:", "Orden de carga, gana el último:")) + "\ngame < packs < mods < stages < sdvoice_japanese"});
    info("Mods", rep.allEnabled ? zloc::tr("enabled", "activados") : zloc::tr("OFF (mods.ini)", "APAGADOS (mods.ini)"),
         {rep.allEnabled ? zloc::tr("Every folder with its switch on is loaded.", "Se carga cada carpeta con su interruptor en Sí.")
                         : zloc::tr("mods.ini has \"enabled = 0\": no folder is loaded, whatever its switch says.",
                              "mods.ini tiene \"enabled = 0\": no se carga ninguna carpeta, diga lo que diga su interruptor.")},
         rep.allEnabled ? Status::ReadOnly : Status::Idle);
    {
        std::vector<std::string> lines = rep.log;
        if (lines.empty()) lines.push_back(zloc::tr("Nothing was loaded.", "No se cargó nada."));
        info(zloc::tr("Loaded", "Cargados"),
             std::to_string(rep.packs) + " " + zloc::tr("packs", "paquetes") + " / " + std::to_string(rep.mods) + " mods / " + std::to_string(rep.stages) + " " +
                 zloc::tr("stages", "escenarios"),
             lines);
    }
    info(zloc::tr("Japanese voices", "Voces en japonés"), std::to_string(rep.voiceFiles) + " " + zloc::tr("files", "archivos"),
         {zloc::tr("Files of mods/sdvoice_japanese. They are only loaded while the voice language is Japanese.",
             "Archivos de mods/sdvoice_japanese. Solo se cargan con la voz en japonés.")});
    if (!rep.conflicts.empty()) {
        std::vector<std::string> lines;
        lines.push_back(zloc::tr("Files that two or more folders hold. The one that loads last wins.", "Archivos que tienen dos o más carpetas. Gana la que carga última."));
        size_t shown = 0;
        for (const modcheck::Conflict& c : rep.conflicts) {
            if (++shown > 40) break;
            std::string l = c.path + "\n  " + zloc::tr("wins: ", "gana: ") + c.winner + (c.mixed ? zloc::tr(" (mixed in)", " (mezclado)") : "") + "\n  " + zloc::tr("loses: ", "pierde: ");
            for (size_t k = 0; k < c.overridden.size(); ++k) l += (k ? ", " : "") + c.overridden[k];
            lines.push_back(l);
        }
        if (rep.conflicts.size() > 40) lines.push_back("... " + std::to_string(rep.conflicts.size() - 40) + " " + zloc::tr("more", "más"));
        info(zloc::tr("Shared files", "Archivos compartidos"), std::to_string(rep.conflicts.size()) + " " + zloc::tr("held by several folders", "en varias carpetas"), lines,
             Status::Idle);
    }
    for (const std::string& w : rep.warnings) info(zloc::tr("Warning", "Aviso"), w, {w}, Status::Idle);
    for (const std::string& w : rep.pal.warnings)
        if (std::find(rep.warnings.begin(), rep.warnings.end(), w) == rep.warnings.end()) info(zloc::tr("Colour file", "Archivo de color"), w, {w}, Status::Idle);
    return out;
}

bool ModsScreen::onBack() {
    const int n = pending();
    if (n > 0 && !leaveWarned_) {
        leaveWarned_ = true;
        say(std::string(zloc::tr("NOT APPLIED YET", "SIN APLICAR")) + " (" + std::to_string(n) + "): " + zloc::tr("BACK AGAIN TO LEAVE", "ATRAS DE NUEVO PARA SALIR"));
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------------------------------------------- drawing
void ModsScreen::drawBackdrop(Ui& ui) const {
    for (int y = 0; y < 360; y += 4) {
        const float f = static_cast<float>(y) / 360.0f;
        ui.fill(Rect{0, y, 640, 4}, Col{static_cast<Uint8>(26 - 10 * f), static_cast<Uint8>(24 - 10 * f), static_cast<Uint8>(40 - 18 * f), 255});
    }
}

void ModsScreen::drawSwitch(Ui& ui, Rect r, bool on, bool enabled) const {
    const Col track = !enabled ? Col{40, 40, 52, 255} : on ? Col{48, 112, 72, 255} : Col{52, 52, 68, 255};
    ui.fill(r, track);
    ui.outline(r, on && enabled ? kGood : kLine);
    const int kw = r.h - 6;
    const Rect knob{on ? r.x + r.w - kw - 3 : r.x + 3, r.y + 3, kw, kw};
    ui.fill(knob, enabled ? (on ? kText : kDim) : Col{70, 70, 86, 255});
    const std::string t = on ? zloc::tr("ON", "SI") : "NO";
    ui.text(on ? r.x + 6 : r.x + r.w - 6 - Ui::textW(t), r.y + (r.h - 8) / 2, t, enabled ? (on ? Col{210, 255, 224, 255} : kDim) : Col{70, 70, 86, 255});
}

void ModsScreen::ensureVisible(size_t n) {
    if (n == 0) return;
    sel_ = std::clamp(sel_, 0, static_cast<int>(n) - 1);
    const float top = static_cast<float>(sel_ * kRowH);
    if (top < scroll_) scroll_ = top;
    if (top + kRowH > scroll_ + kListInnerH) scroll_ = top + kRowH - kListInnerH;
}

void ModsScreen::drawEmpty(Ui& ui, Rect area) const {
    std::string what, where;
    switch (tab_) {
        case Tab::Packs: what = zloc::tr("No resource packs yet", "Aún no hay paquetes de recursos"); where = "resourcepacks/"; break;
        case Tab::Mods: what = zloc::tr("No game mods yet", "Aún no hay mods de juego"); where = "modscustom/"; break;
        case Tab::Stages: what = zloc::tr("No custom stages yet", "Aún no hay escenarios"); where = "stages/"; break;
        case Tab::Colours: what = zloc::tr("No custom colours yet", "Aún no hay colores"); where = "pal/<Character>/"; break;
        default: what = zloc::tr("Nothing to show", "Nada que mostrar"); break;
    }
    int y = area.y + 40;
    ui.text(area.x + (area.w - Ui::textW(what)) / 2, y, what, kText);
    y += 20;
    if (!where.empty()) {
        std::string hint = zloc::tr("Drop one folder (or a .zip) into", "Pon una carpeta (o un .zip) en");
        if (tab_ == Tab::Colours) hint = zloc::tr("Put .pal files into", "Pon archivos .pal en");
        for (const std::string& l : wrap(hint, area.w / 8 - 2)) {
            ui.text(area.x + (area.w - Ui::textW(l)) / 2, y, l, kDim);
            y += 12;
        }
        for (const std::string& l : wrap(root() + "/" + where, area.w / 8 - 2)) {
            ui.text(area.x + (area.w - Ui::textW(l)) / 2, y, l, kWarn);
            y += 12;
        }
    }
}

void ModsScreen::drawList(Ui& ui, const std::vector<Row>& rows) {
    ui.fill(kListBox, kPanel);
    ui.outline(kListBox, kLine);
    const int n = static_cast<int>(rows.size());
    if (n == 0) {
        drawEmpty(ui, kListBox);
        return;
    }
    const bool sw = hasSwitch(tab_);
    const float maxScroll = static_cast<float>(std::max(0, n * kRowH - kListInnerH));

    // ---- scroll by dragging or the wheel; a press that did not move is a tap
    if (ui.in.pressed && kListBox.contains(ui.in.pmx, ui.in.pmy)) dragged_ = false;
    if (ui.in.down && kListBox.contains(ui.in.pmx, ui.in.pmy)) {
        if (std::abs(ui.in.my - ui.in.pmy) > 8) dragged_ = true;
        if (dragged_) scroll_ -= static_cast<float>(ui.in.dragDy);
    }
    if (kListBox.contains(ui.in.mx, ui.in.my)) scroll_ -= static_cast<float>(ui.in.wheel * kRowH);
    if (ui.in.keyDown) {
        ++sel_;
        ensureVisible(rows.size());
    }
    if (ui.in.keyUp) {
        --sel_;
        ensureVisible(rows.size());
    }
    if (ui.in.released && !dragged_ && kListBox.contains(ui.in.pmx, ui.in.pmy) && kListBox.contains(ui.in.mx, ui.in.my)) {
        const int idx = static_cast<int>((static_cast<float>(ui.in.pmy - kListBox.y - 2) + scroll_) / kRowH);
        if (idx >= 0 && idx < n) {
            sel_ = idx;
            if (sw && ui.in.pmx >= kListBox.x + kListBox.w - 8 - kSwitchW) toggle(rows[static_cast<size_t>(idx)].key);
        }
    }
    if (ui.in.enter && sw && sel_ >= 0 && sel_ < n) toggle(rows[static_cast<size_t>(sel_)].key);
    scroll_ = std::clamp(scroll_, 0.0f, maxScroll);
    sel_ = std::clamp(sel_, 0, n - 1);

    // ---- the rows (clipped to the box)
    const SDL_Rect clip{kListBox.x + 1, kListBox.y + 1, kListBox.w - 2, kListBox.h - 2};
    SDL_RenderSetClipRect(ui.r, &clip);
    const int first = static_cast<int>(scroll_) / kRowH;
    for (int i = first; i < n; ++i) {
        const int y = kListBox.y + 2 + i * kRowH - static_cast<int>(scroll_);
        if (y > kListBox.y + kListBox.h) break;
        const Row& r = rows[static_cast<size_t>(i)];
        const Rect b{kListBox.x + 4, y, kListBox.w - 8 - 6, kRowH - 3};
        const bool on = i == sel_;
        ui.fill(b, on ? Col{54, 34, 52, 255} : kPanel2);
        ui.outline(b, on ? kAccent : kLine);
        ui.fill(Rect{b.x, b.y, 4, b.h}, statusCol(r.status));
        const int textW = b.w - 14 - (sw ? kSwitchW : 0);
        ui.text(b.x + 12, b.y + 6, Ui::fit(r.title, textW), kText);
        std::string tag;
        if (r.status == Status::PendingOn || r.status == Status::PendingOff) tag = zloc::tr("PENDING ", "PENDIENTE ");
        else if (r.status == Status::Blocked) tag = zloc::tr("REFUSED ", "RECHAZADO ");
        else if (r.status == Status::Idle && sw) tag = zloc::tr("NOT LOADED ", "NO CARGADO ");
        int sx = b.x + 12;
        if (!tag.empty()) {
            ui.text(sx, b.y + 19, tag, statusCol(r.status));
            sx += Ui::textW(tag);
        }
        ui.text(sx, b.y + 19, Ui::fit(r.sub, std::max(0, b.x + 12 + textW - sx)), kDim);
        if (sw && r.item) {
            const bool now = enabledNow(*r.item);
            drawSwitch(ui, Rect{b.x + b.w - kSwitchW + 8, b.y + (b.h - 20) / 2, kSwitchW - 14, 20}, now, true);
        }
    }
    SDL_RenderSetClipRect(ui.r, nullptr);

    if (maxScroll > 0) {   // the scroll bar
        const int barH = kListBox.h - 4;
        const int knobH = std::max(16, static_cast<int>(barH * (static_cast<float>(kListInnerH) / (n * kRowH))));
        const int knobY = kListBox.y + 2 + static_cast<int>((barH - knobH) * (scroll_ / maxScroll));
        ui.fill(Rect{kListBox.x + kListBox.w - 6, kListBox.y + 2, 4, barH}, Col{22, 22, 30, 255});
        ui.fill(Rect{kListBox.x + kListBox.w - 6, knobY, 4, knobH}, kDim);
    }
}

void ModsScreen::drawDetail(Ui& ui, const std::vector<Row>& rows) {
    ui.fill(kDetailBox, kPanel);
    ui.outline(kDetailBox, kLine);
    if (rows.empty() || sel_ < 0 || sel_ >= static_cast<int>(rows.size())) {   // nothing to show: say what this tab is for
        std::string help;
        switch (tab_) {
            case Tab::Packs: help = zloc::tr("Textures, sounds and texts that replace the game's own. The original files are never touched.", "Texturas, sonidos y textos que reemplazan a los del juego. Los archivos originales nunca se tocan."); break;
            case Tab::Mods: help = zloc::tr("Mods that change the game. They load over the resource packs.", "Mods que cambian el juego. Se cargan sobre los paquetes de recursos."); break;
            case Tab::Stages: help = zloc::tr("Stages from mods/stages. They show up in the stage list.", "Escenarios de mods/stages. Aparecen en la lista de escenarios."); break;
            case Tab::Colours: help = zloc::tr("The .pal files of mods/pal: extra colours after the game's own for each fighter.", "Los archivos .pal de mods/pal: colores extra después de los del juego para cada luchador."); break;
            default: break;
        }
        int hy = kDetailBox.y + 10;
        for (const std::string& l : wrap(help, kDetailCols)) {
            ui.text(kDetailBox.x + 8, hy, l, kDim);
            hy += 11;
        }
        return;
    }
    const Row& r = rows[static_cast<size_t>(sel_)];
    const int x = kDetailBox.x + 8, bottom = kDetailBox.y + kDetailBox.h - 6;
    int y = kDetailBox.y + 8;
    auto put = [&](const std::string& text, Col c, int maxLines = 99) {
        int n = 0;
        for (const std::string& l : wrap(text, kDetailCols)) {
            if (y + 8 > bottom || n >= maxLines) return;
            ui.text(x, y, l, c);
            y += 11;
            ++n;
        }
    };
    put(r.title, kText, 2);
    ui.fill(Rect{x, y, kDetailBox.w - 16, 1}, kAccent);
    y += 6;

    if (!r.item) {   // colours / info: the lines as they are
        const SDL_Rect clip{kDetailBox.x + 1, kDetailBox.y + 1, kDetailBox.w - 2, kDetailBox.h - 2};
        SDL_RenderSetClipRect(ui.r, &clip);
        if (!r.sub.empty() && tab_ == Tab::Colours) put(r.sub, kDim);
        for (const std::string& l : r.lines) {
            put(l, tab_ == Tab::Colours ? kText : Col{200, 200, 214, 255});
            if (tab_ != Tab::Colours) y += 4;
        }
        SDL_RenderSetClipRect(ui.r, nullptr);
        return;
    }

    const modsdir::Item& m = *r.item;
    switch (r.status) {
        case Status::Loaded: put(zloc::tr("LOADED", "CARGADO"), kGood); break;
        case Status::Off: put(zloc::tr("OFF", "DESACTIVADO"), kDim); break;
        case Status::PendingOn: put(zloc::tr("WILL LOAD WHEN YOU APPLY", "SE CARGARÁ AL APLICAR"), kWarn); break;
        case Status::PendingOff: put(zloc::tr("WILL BE LEFT OUT WHEN YOU APPLY", "SE QUITARÁ AL APLICAR"), kWarn); break;
        case Status::Idle:
            put(rep_ && !rep_->allEnabled ? zloc::tr("ON, BUT MODS ARE OFF IN MODS.INI", "ACTIVADO, PERO LOS MODS ESTÁN APAGADOS EN MODS.INI")
                                          : zloc::tr("ON, BUT THERE IS NOTHING TO LOAD", "ACTIVADO, PERO NO HAY NADA QUE CARGAR"),
                kWarn);
            break;
        case Status::Blocked: put(zloc::tr("REFUSED, NOT LOADED", "RECHAZADO, NO SE CARGA"), kBad); break;
        default: break;
    }
    y += 3;
    if (!m.problem.empty()) {
        put(m.problem, kBad, 4);
        y += 3;
    }
    if (!m.description.empty()) {
        put(m.description, Col{200, 200, 214, 255}, 6);
        y += 3;
    }
    put("ID: " + m.id, kDim, 1);
    if (!m.version.empty()) put(std::string(zloc::tr("Version: ", "Versión: ")) + m.version, kDim, 1);
    if (!m.author.empty()) put(std::string(zloc::tr("Author: ", "Autor: ")) + m.author, kDim, 2);
    put(std::string(zloc::tr("Files: ", "Archivos: ")) + std::to_string(m.files) + "   " + zloc::tr("Priority: ", "Prioridad: ") + std::to_string(m.priority), kDim, 1);
    if (m.mode == "rules") put(zloc::tr("Edits the game's files with its changes.lua.", "Edita los archivos del juego con su changes.lua."), kDim, 3);
    else if (m.mode == "name") put(zloc::tr("Its files replace the game's files of the same name.", "Sus archivos reemplazan a los del juego con el mismo nombre."), kDim, 3);
    if (m.merged > 0) put(std::to_string(m.merged) + " " + zloc::tr("files mixed into the game's own.", "archivos mezclados con los del juego."), kDim, 2);

    if (rep_) {   // what it wins and loses against other folders
        const std::string key = m.kind + ":" + m.id;
        size_t wins = 0, loses = 0;
        std::string wonPath, lostPath;
        for (const modcheck::Conflict& c : rep_->conflicts) {
            if (c.winner == key) {
                if (!wins++) wonPath = c.path;
            } else if (std::find(c.overridden.begin(), c.overridden.end(), key) != c.overridden.end()) {
                if (!loses++) lostPath = c.path;
            }
        }
        if (wins || loses) {
            y += 3;
            if (wins) put(std::string(zloc::tr("Wins ", "Gana ")) + std::to_string(wins) + " " + zloc::tr("shared files, e.g. ", "archivos compartidos, p. ej. ") + wonPath, kGood, 3);
            if (loses) put(std::string(zloc::tr("Loses ", "Pierde ")) + std::to_string(loses) + " " + zloc::tr("shared files, e.g. ", "archivos compartidos, p. ej. ") + lostPath, kWarn, 3);
        }
    }
}

Out ModsScreen::frame(Ui& ui, SDL_Renderer*, int dtMs) {
    Out out;
    toastMs_ = std::max(0, toastMs_ - dtMs);
    drawBackdrop(ui);

    // ---- title and state
    ui.text(16, 10, zloc::tr("MODS", "MODS"), kAccent, 2);
    if (rep_ && !rep_->allEnabled) ui.text(84, 14, zloc::tr("OFF IN MODS.INI (enabled = 0)", "APAGADOS EN MODS.INI (enabled = 0)"), kWarn);
    else if (!rep_ || !rep_->layoutOk) ui.text(84, 14, zloc::tr("THE MODS FOLDER IS NOT AVAILABLE", "LA CARPETA DE MODS NO ESTÁ DISPONIBLE"), kBad);

    // ---- keys: left / right change the tab
    if (ui.in.left && tab_ != Tab::Packs) setTab(static_cast<Tab>(static_cast<int>(tab_) - 1));
    if (ui.in.right && tab_ != Tab::Info) setTab(static_cast<Tab>(static_cast<int>(tab_) + 1));

    // ---- the tabs
    {
        const char* names[5] = {zloc::tr("PACKS", "PAQUETES"), "MODS", zloc::tr("STAGES", "ESCENARIOS"), zloc::tr("COLOURS", "COLORES"), "INFO"};
        for (int i = 0; i < 5; ++i) {
            const Tab t = static_cast<Tab>(i);
            std::string label = names[i];
            if (hasSwitch(t) || t == Tab::Colours) {
                const size_t n = rows(t).size();
                label += " " + std::to_string(n);
            } else if (rep_ && !(rep_->warnings.empty() && rep_->pal.warnings.empty())) {
                label += " !";
            }
            if (ui.button(100 + i, Rect{12 + i * 124, 36, 120, 24}, label, true, t == tab_)) setTab(t);
        }
    }

    // ---- all on / all off (the three folder tabs)
    const std::vector<Row> body = rows(tab_);   // after the tabs: a tap on one may have changed the tab
    if (hasSwitch(tab_)) {
        const bool any = !body.empty();
        if (ui.button(120, Rect{484, 8, 70, 22}, zloc::tr("ALL ON", "TODOS SI"), any)) {
            const int n = setAll(tab_, true);
            say(n ? std::to_string(n) + " " + zloc::tr("SWITCHED ON", "ACTIVADOS") : zloc::tr("ALL WERE ON ALREADY", "YA ESTABAN TODOS ACTIVADOS"));
        }
        if (ui.button(121, Rect{558, 8, 70, 22}, zloc::tr("ALL OFF", "TODOS NO"), any)) {
            const int n = setAll(tab_, false);
            say(n ? std::to_string(n) + " " + zloc::tr("SWITCHED OFF", "DESACTIVADOS") : zloc::tr("ALL WERE OFF ALREADY", "YA ESTABAN TODOS DESACTIVADOS"));
        }
    }

    // ---- body
    drawList(ui, body);
    drawDetail(ui, body);

    // ---- footer: back, the folder (or a message), apply
    if (ui.button(130, Rect{12, 310, 100, 34}, zloc::tr("BACK", "ATRAS"))) {
        if (!onBack()) out.done = true;
    }
    if (toastMs_ > 0) {   // up to two lines between the two buttons
        int ty = 316;
        int shown = 0;
        for (const std::string& l : wrap(toast_, 32)) {
            if (shown++ == 2) break;
            ui.text(120, ty, l, kWarn);
            ty += 12;
        }
    } else {
        const std::string p = fitTail(root(), 256);
        ui.text(120, 318, zloc::tr("FOLDER", "CARPETA"), kDim);
        ui.text(120, 330, p, kDim);
    }
    const int pend = pending();
    std::string apply = zloc::tr("APPLY AND RELOAD", "APLICAR Y RECARGAR");
    if (pend > 0) apply += " (" + std::to_string(pend) + ")";
    if (ui.button(131, Rect{388, 310, 240, 34}, apply, true, pend > 0)) out.apply = true;
    return out;
}

}  // namespace modsui
}  // namespace zengine
