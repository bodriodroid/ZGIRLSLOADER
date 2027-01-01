// charselect.cpp - see charselect.h
#include "charselect.h"
#include "image_any.h"
#include "zloc.h"
#include "text_formats.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>

#include "art.h"
#include "char_voices.h"
#include "vfs.h"

namespace zengine {
namespace menu {

namespace {

constexpr float kCanvasW = 1280.0f, kCanvasH = 720.0f;
constexpr float kScale = 0.5f;  // canvas -> logical

// roster index -> character id.  Order recovered from the icon grid of a real screenshot and the cell table of the exe.
const char* const kNames[CharSelect::kRoster] = {"filia",   "cerebella", "peacock", "parasoul",    "msfortune", "painwheel",
                                                 "valentine", "double",   "squigly", "bigband",     "fukua",     "eliza",
                                                 "beowulf", "robofortune", "annie",  "umbrella", "blackdahlia", "marie"};

// cell (row * 3 + column) -> roster index, -1 = "Random!", >= kRoster = slot the game reserves but has no character for.
// Copied from the select screen's constructor (SkullGirls.exe 0x5e6dce..0x5e6eae).
const int kCellTable[CharSelect::kCells] = {18, 17, 19,   //
                                            8,  9,  11,   //
                                            4,  2,  5,    //
                                            0,  -1, 1,    //
                                            6,  3,  7,    //
                                            10, 12, 13,   //
                                            15, 14, 16,   //
                                            22, 20, 21};

constexpr float kStandHeight = 150.0f;   // canvas pixels a mod fighter's pose is drawn at on the pedestal

float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
bool findAbs(const std::vector<GbsNode>& nodes, const std::string& name, float ox, float oy, float& x, float& y, float& w, float& h) {
    for (const GbsNode& n : nodes) {
        const float ax = ox + n.x, ay = oy + n.y;
        if (n.name == name) {
            x = ax;
            y = ay;
            w = n.w;
            h = n.h;
            return true;
        }
        if (findAbs(n.kids, name, ax, ay, x, y, w, h)) return true;
    }
    return false;
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
std::string upper(std::string s) {
    for (char& c : s)
        if (static_cast<unsigned char>(c) < 128) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

// "Press {selg} to cancel" -> "Press B to cancel": the {tokens} are button glyphs the original draws from its icon font.
std::string plainTokens(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '{') {
            const size_t e = s.find('}', i);
            if (e == std::string::npos) break;
            const std::string tok = s.substr(i + 1, e - i - 1);
            if (tok == "selg" || tok == "bkXB") out += "B";
            else if (tok == "bkPS") out += "O";
            else if (tok == "bkSW") out += "B";
            i = e;
        } else {
            out += s[i];
        }
    }
    return out;
}

std::string charTex(const std::string& what, const std::string& name, const char* tail = "01") {
    return "Textures/charselect/" + what + name + tail + ".png";
}

// When core/stages.ini is absent, retain the normal order, level aliases and alternate groups.
std::vector<StageEntry> fallbackStages() {
    return {
        {"New_Meridian", "new_meridian_3d", "stage_new_meridian", {}},
        {"River_King", "river_king_casino", "stage_casino", {}},
        {"Medici_Tower", "medici_office_3d", "stage_medici_office", {}},
        {"Meridian_Rooftops", "rooftops_day_3d", "stage_rooftops_day", {}},
        {"Rooftops_Night", "rooftops_night_3d", "stage_rooftops_night", {}},
        {"Arena", "arena", "stage_arena", {}},
        {"Arena_SGCS2024", "arena_SGCS2024", "arena_SGCS2024", {"IsAlt>Arena"}},
        {"Arena_Evo", "arena_Evo", "arena_Evo", {"IsAlt>Arena"}},
        {"_Empty_Arena", "arena_empty", "stage_arena_empty", {}},
        {"Bathhouse", "bathhouse_3d", "stage_bathhouse", {}},
        {"Bathhouse_Sekh", "bathhouseblood_3d", "stage_bathhouse_sekh", {}},
        {"Under_the_Bridge", "under_the_bridge", "stage_under_the_bridge", {}},
        {"Training_Stage", "training_3d", "stage_training_stage", {}},
        {"Innsmouth_Day", "innsmouth_day_3d", "stage_innsmouthday", {}},
        {"Innsmouth_Night", "innsmouth_night_3d", "stage_innsmouth_night", {"IsAlt>Innsmouth_Day"}},
        {"ASG_Lab", "asg_labs_3d", "stage_asg_labs", {}},
        {"_Empty_Lab8", "asg_labs_empty_3d", "stage_asg_labs_empty", {"IsAlt>ASG_Lab"}},
        {"Maple_Crest", "maple_crest_3d", "stage_maple_crest", {}},
        {"Maple_Crest_Mare", "maple_crest_mare_3d", "stage_nightmare_crest", {}},
        {"Cathedral", "cathedral_3d", "stage_cathedral", {}},
        {"_Empty_Cathedral", "cathedral_empty_3d", "stage_cathedral_empty", {"IsAlt>Cathedral"}},
        {"Falling_Wreckage", "falling_wreckage", "stage_falling_wreckage", {}},
        {"Gehenna", "gehenna_3d", "stage_gehenna", {}},
        {"Glass_Canopy", "atrium", "stage_atrium", {}},
        {"Wasteland", "wasteland_3d", "stage_wasteland", {}},
        {"Sound_Stage", "sound_stage_3d", "stage_sound_stage", {}},
        {"Boardwalk", "boardwalk_3d", "stage_boardwalk", {}},
        {"Speakeasy", "speakeasy_3d", "stage_speakeasy", {}},
        {"HilgardCastle", "hilgardcastle_3d", "stage_hilgardcastle", {}},
        {"Arena_SGCS", "arena_SGCS", "arena_SGCS", {"IsAlt>Arena"}},
        {"HilgardCastle_Nightmare", "hilgardcastle_nightmare_3d", "stage_hilgardcastle_nightmare", {}},
        {"Class_Notes", "class_notes_3d", "stage_class_notes", {}},
    };
}

}  // namespace

const char* CharSelect::rosterName(int idx) { return (idx >= 0 && idx < kRoster) ? kNames[idx] : ""; }
int CharSelect::cellRoster(int cell) { return (cell >= 0 && cell < kCells) ? kCellTable[cell] : -2; }

int CharSelect::extraCell(int k) {
    if (k < 0) return -1;
    int n = 0;
    for (int c = 0; c < kCells; ++c)
        if (kCellTable[c] >= kRoster) {
            if (n == k) return c;
            ++n;
        }
    return -1;
}

bool CharSelect::isBaseName(const std::string& name) {
    if (name == "bossmarie" || name == "hitspark") return true;
    for (int i = 0; i < kRoster; ++i)
        if (name == kNames[i]) return true;
    return false;
}

int CharSelect::extraAt(int cell) const {
    for (int k = 0; k < static_cast<int>(extra_.size()); ++k)
        if (extraCell(k) == cell) return k;
    return -1;
}

CharSelect::Extra* CharSelect::extraNamed(const std::string& name) {
    for (auto& e : extra_)
        if (e->f.name == name) return e.get();
    return nullptr;
}

std::vector<std::string> CharSelect::customNames() const {
    std::vector<std::string> v;
    for (const auto& e : extra_) v.push_back(e->f.name);
    return v;
}

void CharSelect::setCustomFighters(std::vector<CustomFighter> v) {
    std::vector<CustomFighter> keep;
    for (CustomFighter& f : v) {
        if (static_cast<int>(keep.size()) >= kExtraMax) break;
        if (f.name.empty() || f.foit.empty() || isBaseName(f.name)) continue;
        bool dup = false;
        for (const CustomFighter& k : keep) dup = dup || k.name == f.name;
        if (!dup) keep.push_back(std::move(f));
    }
    bool same = keep.size() == extra_.size();
    for (size_t i = 0; same && i < keep.size(); ++i)
        same = keep[i].name == extra_[i]->f.name && keep[i].foit == extra_[i]->f.foit && keep[i].art == extra_[i]->f.art && keep[i].artPt == extra_[i]->f.artPt;
    if (same) return;   // the same fighters as last time: what was drawn for them stays
    releaseCustom();
    extra_.clear();
    for (CustomFighter& f : keep) {
        auto e = std::make_unique<Extra>();
        e->f = std::move(f);
        extra_.push_back(std::move(e));
    }
    extraDirty_ = !extra_.empty();
}

void CharSelect::releaseCustom() {
    for (auto& e : extra_) {
        e->pose.close();
        e->paintedPath.clear();
        e->failed = false;
    }
    extraDirty_ = !extra_.empty();
}

std::string CharSelect::palPathOf(const std::string& name, int idx) const {
    const auto it = pals_.find(name);
    if (it == pals_.end() || it->second.empty()) return std::string();
    return it->second[static_cast<size_t>(std::clamp(idx, 0, static_cast<int>(it->second.size()) - 1))].path;
}

// Draws the pictures of every mod fighter (needs the Charselect scene current: its font writes the names).  One that cannot be drawn
// (no colour, no standing pose) leaves its cell empty.
void CharSelect::buildExtras(GameUi& gfx) {
    extraDirty_ = false;
    for (auto& up : extra_) {
        Extra& e = *up;
        const Uint32 t0 = SDL_GetTicks();
        e.failed = true;
        e.pose.close();
        e.paintedPath.clear();
        const std::string pp = palPathOf(e.f.name, 0);
        std::vector<uint8_t> bytes;
        if (pp.empty() || !readFile(pp, bytes) || !decodePaletteImage(bytes, e.pal) || e.pal.bands < 2) {
            std::printf("[charselect] %s: no colours (<name>_1p.dds), left out of the grid\n", e.f.name.c_str());
            continue;
        }
        e.palFile = pp;
        if (!e.pose.openArt(gfx, e.f.foit, e.f.art, e.f.artPt, e.pal)) {
            std::printf("[charselect] %s: no standing pose in its .foit / .art, left out of the grid\n", e.f.name.c_str());
            continue;
        }
        e.paintedPath = pp;
        e.failed = !customcards::make(gfx, e.f.name, e.pose);
        for (int side = 0; side < 2; ++side) {
            for (int jp = 0; jp < 2; ++jp) {
                const std::string path = charvoice::confirmWav(e.f.name, side, false, jp != 0);
                e.confirm[side][jp] = gfx.vfs() && gfx.vfs()->exists(path) ? path : std::string();
            }
        }
        std::printf("[charselect] %s: %s (%u ms)\n", e.f.name.c_str(), e.failed ? "pictures could not be drawn" : "in the grid", static_cast<unsigned>(SDL_GetTicks() - t0));
    }
    for (Side& s : side_)
        if (!cellOk(s.cur)) s.cur = cellNamed("random");
}

bool CharSelect::paintExtra(GameUi& gfx, Extra& e, const std::string& palPath) {
    (void)gfx;
    if (!e.pose.isOpen()) return false;
    if (palPath == e.paintedPath) return true;
    if (palPath != e.palFile) {
        std::vector<uint8_t> bytes;
        Palette p;
        if (!readFile(palPath, bytes) || !decodePaletteImage(bytes, p) || p.bands < 2) return false;
        e.pal = std::move(p);
        e.palFile = palPath;
    }
    e.pose.paint(e.pal);
    e.paintedPath = palPath;
    return true;
}

bool CharSelect::drawExtra(GameUi& gfx, const std::string& name, const std::string& palPath, float hx, float hy, bool flip, float alpha, Rect* hit, float height) {
    Extra* e = extraNamed(name);
    if (!e || e->failed || !e->pose.isOpen()) return false;
    paintExtra(gfx, *e, palPath.empty() ? palPathOf(name, 0) : palPath);
    customcards::drawStanding(gfx, e->pose, hx, hy, height, flip, alpha);
    if (hit) {
        const SDL_FRect q = customcards::standingRect(e->pose, hx, hy, height, flip);
        *hit = Rect{static_cast<int>(q.x * kScale), static_cast<int>(q.y * kScale), static_cast<int>(q.w * kScale), static_cast<int>(q.h * kScale)};
    }
    return true;
}

bool CharSelect::cellOk(int cell) const {
    const int idx = cellRoster(cell);
    if (idx == -1) return true;  // Random!
    if (idx >= kRoster) {        // a slot the game reserves: a mod's fighter, when there is one
        const int k = extraAt(cell);
        return k >= 0 && !extra_[static_cast<size_t>(k)]->failed;
    }
    return idx >= 0 && art_[idx];
}

std::string CharSelect::nameAt(int cell) const {
    const int idx = cellRoster(cell);
    if (idx >= kRoster) {
        const int k = extraAt(cell);
        return k >= 0 ? extra_[static_cast<size_t>(k)]->f.name : std::string();
    }
    return idx == -1 ? "random" : rosterName(idx);
}

bool CharSelect::lockedAt(int cell) const {
    const int idx = cellRoster(cell);
    return idx >= 0 && idx < kRoster && locked_.count(kNames[idx]) > 0;
}

int CharSelect::enabledCount() const {
    int n = 0;
    for (int c = 0; c < kCells; ++c)
        if (cellOk(c)) ++n;
    return n;
}

bool CharSelect::Side::contains(const std::string& name) const {
    return std::any_of(team.begin(), team.end(), [&](const Member& m) { return m.name == name; });
}

void CharSelect::setPalettes(std::map<std::string, std::vector<PaletteChoice>> p) {
    Member current[2];
    for (int i = 0; i < 2; ++i) current[i] = {cursorName(i), palPathOf(cursorName(i), side_[i].palIdx)};
    pals_ = std::move(p);
    for (int i = 0; i < 2; ++i) side_[i].palIdx = paletteFor(current[i]);
}

int CharSelect::paletteFor(const Member& m) const {
    const auto it = pals_.find(m.name);
    if (it != pals_.end())
        for (size_t j = 0; j < it->second.size(); ++j)
            if (it->second[j].path == m.pal) return static_cast<int>(j);
    return 0;
}

std::string CharSelect::cursorName() const { return cursorName(player()); }

std::string CharSelect::paletteLabel() const {
    const auto it = pals_.find(cursorName());
    const int idx = paletteIndex();
    if (it == pals_.end() || idx < 0 || idx >= static_cast<int>(it->second.size())) return {};
    return it->second[static_cast<size_t>(idx)].label;
}

void CharSelect::setPaletteIndex(int i) {
    const auto it = pals_.find(cursorName());
    side_[player()].palIdx = (it == pals_.end() || it->second.empty()) ? 0 : std::clamp(i, 0, static_cast<int>(it->second.size()) - 1);
}

bool CharSelect::stepPalette(Side& s, int dir) {
    const auto it = pals_.find(nameAt(s.cur));
    if (it == pals_.end() || it->second.size() < 2 || lockedAt(s.cur)) return false;
    const int n = static_cast<int>(it->second.size());
    s.palIdx = (s.palIdx + dir + n) % n;
    return true;
}

bool CharSelect::cursorLocked() const { return lockedAt(cursor()); }

int CharSelect::cellNamed(const std::string& name) const {
    for (int c = 0; c < kCells; ++c)
        if (cellOk(c) && nameAt(c) == name) return c;
    return -1;
}

bool CharSelect::canPick(const std::string& name) const {
    const int cell = cellNamed(name);
    return cell >= 0 && !lockedAt(cell);
}

bool CharSelect::pickName(const std::string& name) {
    const int cell = cellNamed(name);
    if (cell < 0) return false;
    Side& s = side_[player()];
    s.cur = cell;
    s.palIdx = 0;
    return true;
}

bool CharSelect::loadTeam(Team team) {
    const Side& s = side_[player()];
    if (step() != Step::Fighter || !s.team.empty() || static_cast<int>(team.size()) != s.teamSize) return false;
    std::set<std::string> unique;
    for (const Member& m : team)
        if (m.name == "random" || !canPick(m.name) || !unique.insert(m.name).second) return false;
    pickName(team.front().name);
    setPaletteIndex(paletteFor(team.front()));
    pendingTeam_ = std::move(team);
    return true;
}

std::set<std::string> CharSelect::parseLocked(const std::string& text) {
    std::set<std::string> out;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t e = text.find('\n', pos);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(pos, e - pos);
        pos = e + 1;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        auto trim = [](std::string s) {
            while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
            size_t i = 0;
            while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
            return s.substr(i);
        };
        const std::string key = lower(trim(line.substr(0, eq))), val = trim(line.substr(eq + 1));
        if (key.rfind("story", 0) == 0 && key.size() > 5 && val == "L") out.insert(key.substr(5));
    }
    return out;
}

// The scene's confirm cue names the announcer's sound event ("UISound/charconfirm.a.filia.txt": slot AnnouncerFilia_P1, pan left):
// that is the announcer saying the name.  The fighter's own line is "UISound/charconfirm.filia.p1.wav" ("charconfirm.b." = player 2,
// its own folder for Japanese): this gives its file, so the screen can have the name said first and the line right after.
std::string voiceFile(const std::string& cue, bool jp, const std::function<bool(const std::string&)>& altOf,
                      const std::function<bool(const std::string&)>& jpOf) {
    const std::string pre = "UISound/charconfirm.";
    if (cue.rfind(pre, 0) != 0 || cue.size() < 4 || cue.compare(cue.size() - 4, 4, ".txt") != 0) return cue;
    std::string rest = cue.substr(pre.size(), cue.size() - pre.size() - 4);   // "a.filia", "b.marie.playable"
    if (rest.size() < 3 || rest[1] != '.') return cue;
    const char side = rest[0];
    rest = rest.substr(2);
    for (const char* tag : {".playable", ".boss"}) {
        const std::string t = tag;
        if (rest.size() > t.size() && rest.compare(rest.size() - t.size(), t.size(), t) == 0) rest.resize(rest.size() - t.size());
    }
    // the fighters with an alternate voice pack play its recording when the player chose it (the Japanese folder has none);
    // the host's answer covers the game language as well
    jp = jpOf ? jpOf(rest) : jp;
    return charvoice::confirmWav(rest, side == 'b' ? 1 : 0, !jp && altOf && altOf(rest), jp);
}

// "{u}Original Voice Pack {d}": the game draws arrow glyphs for the tokens (up / down: here the pack is flipped with V instead), so they are dropped.
std::string packLabel(std::string s) {
    for (const char* tok : {"{u}", "{d}"})
        for (size_t at = s.find(tok); at != std::string::npos; at = s.find(tok)) s.erase(at, 3);
    while (!s.empty() && s.front() == ' ') s.erase(s.begin());
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s;
}

bool CharSelect::toggleAltVoice() { return toggleAltVoice(player()); }

bool CharSelect::toggleAltVoice(int pl) {
    const std::string name = cursorName(pl);
    if (!altGet_ || !altSet_ || !charvoice::hasAlt(name) || lockedAt(side_[pl].cur)) return false;
    const bool alt = !altGet_(name);
    altSet_(name, alt);
    if (alt) sounds_.emplace_back(charvoice::altChime(pl), 1.0f);
    sounds_.emplace_back(charvoice::confirmWav(name, pl, alt, jpGet_ ? jpGet_(name) : jpVoice_), 1.0f);   // the pack's line, as a preview
    return true;
}

bool CharSelect::load(GameUi& gfx, const std::string& restore) {
    ready_ = false;
    sprites_.clear();
    releaseCustom();   // the texture cache may have been rebuilt since: the mod fighters' pictures are drawn again
    bg_ = Layer{};
    fade_ = Layer{};
    fight_ = Layer{};
    for (Side& s : side_) s = Side{};
    stage_ = Layer{};
    stages_.clear();
    scene_ = nullptr;
    if (!gfx.loadScene("Charselect.gbs")) {
        gfx.loadScene(restore);
        return false;
    }
    const GbsScene* sc = gfx.scene();
    scene_ = sc;
    bg_.v = sc->view("CharSelectBackground_NEW");
    fight_.v = sc->view("CharSelectFighters");
    side_[0].portrait.v = sc->view("CharSelectPickFighterP1");
    side_[1].portrait.v = sc->view("CharSelectPickFighterP2");
    side_[0].size.v = sc->view("CharSelectTeamSizeP1");
    side_[1].size.v = sc->view("CharSelectTeamSizeP2");
    stage_.v = sc->view("CharSelectStage");
    fade_.v = sc->view("Fade");
    if (bg_.v && fight_.v && side_[0].portrait.v) {
        float x = 0, y = 0, w = 0, h = 0, x2 = 0, y2 = 0, w2 = 0, h2 = 0, x3 = 0, y3 = 0, w3 = 0, h3 = 0;
        const auto& fn = fight_.v->nodes;
        if (findAbs(fn, "TopRowFirst", 0, 0, x, y, w, h) && findAbs(fn, "TopRowSecond", 0, 0, x2, y2, w2, h2) &&
            findAbs(fn, "BottomRowFirst", 0, 0, x3, y3, w3, h3)) {
            gridX_ = x;
            gridY_ = y;
            stepX_ = x2 - x;
            stepY_ = y3 - y;
            cellW_ = w;
            cellH_ = h;
        }
        if (findAbs(fn, "TopRowFirstSelect", 0, 0, x, y, w, h)) {
            selX_ = x;
            selY_ = y;
        }
        for (int sd = 0; sd < 2; ++sd) {
            if (!findAbs(fn, sd == 0 ? "P1Selector" : "P2Selector", 0, 0, x, y, w, h)) continue;
            selRestX_[sd] = x;
            selRestY_[sd] = y;
        }
        for (int i = 0; i < kRoster; ++i) art_[i] = gfx.hasTexture(charTex("charselect_select_icons_", kNames[i]));
        side_[0].cur = cellNamed("filia");
        side_[1].cur = cellNamed("cerebella");
        for (Side& s : side_)
            if (s.cur < 0) s.cur = cellNamed("random");
        ready_ = side_[0].cur >= 0;
        buildStages(gfx);
    }
    gfx.loadScene(restore);
    return ready_;
}

void CharSelect::buildStages(GameUi& gfx) {
    stages_.clear();
    stageIdx_ = 0;
    if (!stage_.v) return;
    const Vfs* vfs = gfx.vfs();
    std::string text;
    std::vector<StageEntry> table;
    if (vfs && vfs->readText("stages.ini", text)) table = parseStages(text);
    if (table.empty()) table = fallbackStages();
    const auto parentOf = [](const StageEntry& e) {
        for (const std::string& opt : e.options)
            if (lower(opt).rfind("isalt>", 0) == 0) return lower(opt.substr(6));
        return std::string{};
    };
    const std::string dir = "Textures/charselect/stages/";
    const std::string dice = dir + "stage_random.png";
    std::map<std::string, int> bases;
    std::vector<std::string> parents;
    std::set<std::string> seen;
    auto add = [&](const std::string& id, const std::string& tex, const std::string& key,
                   const std::string& level, const std::string& parent) {
        if (id.empty() || !seen.insert(lower(id)).second) return;
        const int idx = stageCount();
        stages_.push_back({id, tex, key, level, idx});
        parents.push_back(lower(parent));
        if (parent.empty() && lower(id) != "random") {
            bases.emplace(lower(id), idx);
            bases.emplace(lower(key), idx);
            bases.emplace(lower(level), idx);
        }
    };
    if (gfx.hasTexture(dice)) add("random", dice, "Random", "", "");
    // Avoid advertising an alternate .lvl that is missing from a partial game install.
    const bool haveLevels = vfs && std::any_of(table.begin(), table.end(),
        [&](const StageEntry& e) { return vfs->exists(e.level + ".lvl"); });
    for (const StageEntry& e : table) {
        if (haveLevels && !vfs->exists(e.level + ".lvl")) continue;
        const std::string id = lower(e.picture).rfind("stage_", 0) == 0 ? e.picture.substr(6) : e.picture;
        std::string tex = dir + e.picture + ".png";
        if (!gfx.hasTexture(tex)) tex = dir + "stage_" + id + ".png";
        if (gfx.hasTexture(tex)) add(id, tex, e.locId, e.level, parentOf(e));
    }
    for (const CustomStage& cs : custom_) {
        std::string tex = "stage_" + cs.id + ".png";
        if (!gfx.hasTexture(tex)) tex = dice;
        std::string parent = cs.altOf;
        for (const StageEntry& e : table)
            if (parent.empty() && lower(e.level) == lower(cs.id)) parent = parentOf(e);
        add(cs.id, tex, cs.name.empty() ? cs.id : cs.name, cs.id, parent);
    }
    // Link after filtering so a missing parent leaves a standalone choice. Cyclic references
    // cannot consume an entry, since only declared base stages can be parents.
    for (size_t i = 0; i < stages_.size(); ++i) {
        const auto it = bases.find(parents[i]);
        if (!parents[i].empty() && it != bases.end()) stages_[i].base = it->second;
    }
    if (stages_.size() == 1 && stages_[0].id == "random") stages_.clear();
}

bool CharSelect::hasVariants() const {
    if (stages_.empty()) return false;
    const int base = stages_[stageIdx_].base;
    for (int i = 0; i < stageCount(); ++i)
        if (i != stageIdx_ && stages_[i].base == base) return true;
    return false;
}

std::string CharSelect::stageId() const {
    return stages_.empty() ? std::string{} : stages_[stageIdx_].id;
}

bool CharSelect::pickStage(const std::string& id) {
    const std::string want = lower(id);
    if (want.empty()) return false;
    for (int i = 0; i < stageCount(); ++i) {
        const StageInfo& s = stages_[i];
        if (lower(s.id) != want && lower(s.level) != want && lower(s.key) != want) continue;
        stageIdx_ = i;
        if (atStage_) showStage(false);
        return true;
    }
    return false;
}

bool CharSelect::moveStage(int dir, bool variant) {
    if (stages_.empty()) return false;
    const int base = stages_[stageIdx_].base;
    int i = variant ? stageIdx_ : base;
    for (int n = 1; n < stageCount(); ++n) {
        i = (i + dir + stageCount()) % stageCount();
        if (stages_[i].base != (variant ? base : i)) continue;
        stageIdx_ = i;
        showStage(true);
        stage_.p.play(dir < 0 ? "LeftPressed" : "RightPressed");
        return true;
    }
    return false;
}

Rect CharSelect::chipRect(int player, int n) {
    // the 1 / 2 / 3 medallions of the size panels (canvas centres measured on the PC edition: y 492; x 170 / 260 / 350 and 928 / 1018 / 1106)
    static const int cx[2][3] = {{170, 260, 350}, {928, 1018, 1106}};
    const int c = cx[player & 1][std::clamp(n, 1, 3) - 1] / 2;
    return Rect{c - 24, 246 - 24, 48, 48};
}

void CharSelect::enter(int nowMs, bool story) { enterAt(nowMs, story, Step::Size); }

void CharSelect::enterAt(int nowMs, bool story, Step first, bool twoPlayers, const std::string& firstPick) {
    story_ = story;
    twoPlayers_ = !story && twoPlayers;
    independent_ = false;
    atStage_ = !story && !stages_.empty() && first == Step::Stage;
    stageIdx_ = 0;
    pendingTeam_.clear();
    enterMs_ = lastMs_ = nowMs;
    acc_ = 0;
    holdMs_ = -1;
    holdFired_ = prevY_ = false;
    sounds_.clear();
    for (int sd = 0; sd < 2; ++sd) {
        Side& s = side_[sd];
        s.team.clear();
        s.teamSize = 1;
        s.moveMs = nowMs;
        s.palIdx = 0;
        s.spriteHit = {};
        s.step = !story && !sizeLocked_ && s.size.v && first == Step::Size ? Step::Size : Step::Fighter;
        if (!cellOk(s.cur)) s.cur = cellNamed("random");
        if (sd == 1 && !twoPlayers_) continue;
        if (atStage_ || (sd == 0 && twoPlayers_ && !firstPick.empty())) {
            if (sd == 0 && !firstPick.empty()) pickName(firstPick);
            s.team.push_back({nameAt(s.cur), palPathOf(nameAt(s.cur), 0), nowMs});
            s.step = Step::Ready;
        }
    }
    startLayers();
}

void CharSelect::changeStage(int nowMs, const std::string& id) {
    if (stages_.empty()) return;
    if (side_[0].team.empty() || story_) enterAt(nowMs, false, Step::Stage);
    else {
        lastMs_ = nowMs;
        holdMs_ = -1;
        pendingTeam_.clear();
        atStage_ = true;
        stage_.p.play("OnActivate");
        showStage(false);
    }
    pickStage(id);
}

void CharSelect::startLayers() {
    auto init = [](Layer& l) {
        if (!l.v) return;
        l.p.bind(l.v);
        l.p.play("OnActivate");
    };
    init(bg_);
    init(fight_);
    init(stage_);
    init(fade_);
    fade_.p.play("FadeIn");
    bg_.p.play("Lights");
    bg_.p.play("BG");
    bg_.p.play("Stage_Off");
    fight_.p.play("Intro");
    for (int sd = 0; sd < (twoPlayers_ ? 2 : 1); ++sd) {
        Side& s = side_[sd];
        init(s.portrait);
        init(s.size);
        if (s.step == Step::Size) {
            s.size.p.play("Intro");
            setSize(s, s.teamSize);
        } else {
            s.portrait.p.play("Intro");
            s.portrait.p.play("PortraitIntro");
            showName(sd, 0);
        }
    }
    if (atStage_) {
        fight_.p.playFrom("Outro", 14);
        stage_.p.play("OnActivate");
        showStage(false);
    }
}

void CharSelect::showName(int sd, int slot) {
    fight_.p.play("P" + std::to_string(sd + 1) + "_F" + std::to_string(slot + 1) + "_NameIntro");
}

void CharSelect::setSize(Side& s, int n) {
    n = std::clamp(n, 1, 3);
    if (n != s.teamSize) s.size.p.play("TeamSize" + std::to_string(s.teamSize) + "Deselect");
    s.teamSize = n;
    s.size.p.play("TeamSize" + std::to_string(n) + "Select");
}

void CharSelect::toFighter(int sd) {
    Side& s = side_[sd];
    if (s.step == Step::Size) s.size.p.play("Outro");
    s.step = Step::Fighter;
    s.portrait.p.play("Intro");
    s.portrait.p.play("PortraitIntro");
    showName(sd, static_cast<int>(s.team.size()));
}

void CharSelect::undoPick(int sd, int nowMs) {
    Side& s = side_[sd];
    if (s.team.empty()) return;
    const Member last = s.team.back();
    s.team.pop_back();
    const int c = cellNamed(last.name);
    if (c >= 0) s.cur = c;
    s.palIdx = paletteFor(last);
    s.moveMs = nowMs;
    s.spriteHit = {};
    s.step = Step::Fighter;
    s.portrait.p.play("PortraitIntro");
    showName(sd, static_cast<int>(s.team.size()));
}

void CharSelect::toStage() {
    atStage_ = true;
    for (int sd = 0; sd < (twoPlayers_ ? 2 : 1); ++sd) side_[sd].portrait.p.play("Outro");
    fight_.p.play("Outro");
    stage_.p.play("OnActivate");
    showStage(false);
}

// the stage picture goes into the background window (Stage_01 / Stage_02 of CharSelectBackground_NEW cross-fade)
void CharSelect::showStage(bool switching) {
    if (stages_.empty()) return;
    const std::string& tex = stages_[stageIdx_].tex;
    stage_.p.play(hasVariants() ? "AltStageArrows_On" : "AltStageArrows_Off");
    if (!switching) {
        slotTex_[0] = tex;
        slotUp_ = 0;
        bg_.p.play("Stage_Fade_Up");
    } else if (slotUp_ == 0) {   // Stage_02 fades in over Stage_01
        slotTex_[1] = tex;
        slotUp_ = 1;
        bg_.p.play("Stage_Switch_01");
    } else {                      // Stage_02 fades out and shows the new Stage_01 below it
        slotTex_[0] = tex;
        slotUp_ = 0;
        bg_.p.play("Stage_Switch_02");
    }
}

void CharSelect::tickClock(int nowMs) {
    if (lastMs_ < 0 || nowMs < lastMs_) lastMs_ = nowMs;
    acc_ += std::clamp(nowMs - lastMs_, 0, 250);
    lastMs_ = nowMs;
    constexpr double kTickMs = 1000.0 / 60.0;
    int n = 0;
    Layer* const layers[] = {&bg_, &fight_, &side_[0].portrait, &side_[0].size, &side_[1].portrait, &side_[1].size, &stage_, &fade_};
    while (acc_ >= kTickMs && n < 8) {
        acc_ -= kTickMs;
        ++n;
        for (Layer* l : layers)
            if (l->v) l->p.tick();
    }
    if (acc_ >= kTickMs) acc_ = 0;
    for (Layer* l : layers) {
        if (!l->v) continue;
        for (const GbsSoundCue& c : l->p.takeCues()) {
            const std::string cue = scene_ ? scene_->soundName(c.soundId) : std::string();
            const std::string nm = voiceFile(cue, jpVoice_, altGet_, jpGet_);
            if (nm != cue) sounds_.emplace_back(cue, c.volume);   // the announcer's call of the name goes first
            if (!nm.empty()) sounds_.emplace_back(nm, c.volume);
        }
    }
}

std::vector<std::pair<std::string, float>> CharSelect::takeSounds() {
    std::vector<std::pair<std::string, float>> out;
    out.swap(sounds_);
    return out;
}

bool CharSelect::stepCursor(Side& side, int dCol, int dRow) {
    const int col = side.cur % 3, row = side.cur / 3;
    if (dCol != 0) {
        for (int s = 1; s < 3; ++s) {
            const int c2 = ((col + dCol * s) % 3 + 3) % 3;
            if (cellOk(row * 3 + c2)) {
                side.cur = row * 3 + c2;
                return true;
            }
        }
    }
    if (dRow != 0) {
        const int rows = kCells / 3;
        for (int s = 1; s < rows; ++s) {
            const int r2 = ((row + dRow * s) % rows + rows) % rows;
            if (cellOk(r2 * 3 + col)) {
                side.cur = r2 * 3 + col;
                return true;
            }
        }
        // nothing in this column: take the nearest filled cell of the next occupied row
        for (int s = 1; s < rows; ++s) {
            const int r2 = ((row + dRow * s) % rows + rows) % rows;
            for (int k = 0; k < 3; ++k) {
                const int c2 = (col + k) % 3;
                if (cellOk(r2 * 3 + c2)) {
                    side.cur = r2 * 3 + c2;
                    return true;
                }
            }
        }
    }
    return false;
}

Rect CharSelect::cellRect(int cell) const {
    const int col = cell % 3, row = cell / 3;
    const float x = (gridX_ + stepX_ * col) * kScale, y = (gridY_ + stepY_ * row) * kScale;
    return Rect{static_cast<int>(std::lround(x - 0.5f)), static_cast<int>(std::lround(y - 0.5f)),
                static_cast<int>(std::lround(stepX_ * kScale)), static_cast<int>(std::lround(stepY_ * kScale))};
}

CharSelect::Out CharSelect::update(const Input& in, int nowMs) {
    Out out;
    if (!ready_) {
        if (in.back || in.enter || in.released) out.kind = Out::Kind::Back;
        return out;
    }
    tickClock(nowMs);
    independent_ = twoPlayers_ && in.second.connected;
    if (atStage_) return updateStage(in, nowMs);
    out = updateSide(player(), in, nowMs);
    // Process both sets of input before advancing. Confirming the final fighter cannot
    // also accept the stage, even when both players press A on the same frame.
    if (independent_ && out.kind != Out::Kind::Back && out.kind != Out::Kind::Edit) {
        Input other;
        other.left = in.second.left;
        other.right = in.second.right;
        other.keyUp = in.second.up;
        other.keyDown = in.second.down;
        other.enter = in.second.confirm;
        other.back = in.second.back;
        other.tab = in.second.palette;
        if (in.second.voice) other.text = "v";
        const Out p2 = updateSide(1, other, nowMs);
        if (out.kind == Out::Kind::None || p2.kind == Out::Kind::Duplicate || p2.kind == Out::Kind::Locked) out = p2;
    }
    if (!story_ && side_[0].step == Step::Ready && (!twoPlayers_ || side_[1].step == Step::Ready)) {
        if (stages_.empty()) out.kind = Out::Kind::Confirm;
        else {
            toStage();
            out.kind = Out::Kind::Step;
        }
    }
    return out;
}

CharSelect::Out CharSelect::updateStage(const Input& in, int nowMs) {
    Out out;
    auto hit = [&](Rect r) { return in.released && r.contains(in.mx, in.my) && r.contains(in.pmx, in.pmy); };
    const bool p2 = independent_ && in.second.back;
    if (in.back || p2 || hit({30, 90, 110, 200})) {
        atStage_ = false;
        stage_.p.play("StageSelectOutro");
        bg_.p.play("Stage_Off");
        fight_.p.stop("Outro");
        for (int sd = 0; sd < (twoPlayers_ ? 2 : 1); ++sd) side_[sd].portrait.p.stop("Outro");
        undoPick(p2 ? 1 : player(), nowMs);
        out.kind = Out::Kind::Step;
        return out;
    }
    const bool left = in.left || in.second.left || hit({150, 300, 74, 56});
    const bool right = in.right || in.second.right || hit({416, 300, 74, 56});
    const bool prev = in.keyUp || in.second.up || hit({295, 302, 50, 14});
    const bool buttons = hit({288, 269, 64, 33});
    const bool next = in.keyDown || in.second.down || hit({224, 316, 192, 42}) || buttons;
    if (left || right) {
        if (moveStage(left ? -1 : 1, false)) out.kind = Out::Kind::Moved;
    } else if (hasVariants() && (prev || next)) {
        if (moveStage(prev ? -1 : 1, true)) out.kind = Out::Kind::Moved;
    } else if (in.enter || in.second.confirm || (!buttons && hit({200, 70, 240, 230}))) {
        out.kind = Out::Kind::Confirm;
        out.stage = stageId();
        out.name = side_[0].team.empty() ? cursorName(0) : side_[0].team.front().name;
        out.teamSize = side_[0].teamSize;
        if (!side_[0].team.empty()) out.palette = paletteFor(side_[0].team.front());
        out.paletteLabel = paletteLabel();
    }
    return out;
}

CharSelect::Out CharSelect::updateSide(int sd, const Input& in, int nowMs) {
    Out o;
    Side& s = side_[sd];
    const bool primary = sd == player();
    const bool yEdge = primary && in.gpY && !prevY_;
    if (primary) prevY_ = in.gpY;
    auto hit = [&](Rect r) { return in.released && r.contains(in.mx, in.my) && r.contains(in.pmx, in.pmy); };
    const bool cancel = s.step == Step::Size ? hit({sd == 0 ? 70 : 440, 286, 130, 22}) : hit({sd == 0 ? 10 : 385, 334, 245, 25});
    if (in.back || cancel) {
        if (primary) {
            holdMs_ = -1;
            pendingTeam_.clear();
        }
        if (!s.team.empty()) {
            undoPick(sd, nowMs);
        } else if (s.step == Step::Fighter && !story_ && !sizeLocked_ && s.size.v) {
            s.step = Step::Size;
            s.portrait.p.play("Outro");
            s.size.p.play("Intro");
            setSize(s, s.teamSize);
        } else if (sd == 1) {
            if (independent_) return o;
            undoPick(0, nowMs);
        } else {
            o.kind = Out::Kind::Back;
            return o;
        }
        o.kind = Out::Kind::Step;
        return o;
    }
    if (s.step == Step::Ready) return o;
    if (s.step == Step::Size) {
        if (in.left || in.right) {
            const int n = std::clamp(s.teamSize + (in.right ? 1 : -1), 1, 3);
            if (n != s.teamSize) {
                setSize(s, n);
                o.kind = Out::Kind::Moved;
            }
        } else if (in.enter) {
            toFighter(sd);
            o.kind = Out::Kind::Step;
        } else if (in.released) {
            for (int n = 1; n <= 3; ++n) {
                if (!hit(chipRect(sd, n))) continue;
                if (n == s.teamSize) {
                    toFighter(sd);
                    o.kind = Out::Kind::Step;
                } else {
                    setSize(s, n);
                    o.kind = Out::Kind::Moved;
                }
                break;
            }
        }
        return o;
    }
    auto moved = [&] {
        s.palIdx = 0;
        s.moveMs = nowMs;
        s.spriteHit = {};
        s.portrait.p.play("PortraitIntro");
        showName(sd, static_cast<int>(s.team.size()));
        o.kind = Out::Kind::Moved;
    };
    const int dc = in.right ? 1 : in.left ? -1 : 0, dr = in.keyDown ? 1 : in.keyUp ? -1 : 0;
    if (dc || dr) {
        if (stepCursor(s, dc, dr)) moved();
        return o;
    }
    auto confirm = [&] {
        o.name = nameAt(s.cur);
        o.teamSize = s.teamSize;
        o.palette = s.palIdx;
        if (primary) o.paletteLabel = paletteLabel();
        if (!cellOk(s.cur) || lockedAt(s.cur)) {
            o.kind = Out::Kind::Locked;
            return;
        }
        if (!story_ && o.name == "random") {
            std::vector<std::string> pool;
            for (int c = 0; c < kCells; ++c) {
                if (!cellOk(c) || lockedAt(c) || cellRoster(c) == -1) continue;
                const std::string id = nameAt(c);
                if (!s.contains(id)) pool.push_back(id);
            }
            if (pool.empty()) {
                o.kind = Out::Kind::Duplicate;
                return;
            }
            o.name = pool[static_cast<size_t>(std::rand()) % pool.size()];
        }
        if (s.contains(o.name)) {
            o.kind = Out::Kind::Duplicate;
            return;
        }
        // the confirm sound + the announcer saying the name (the scene's own CharSelectSnd_<name>_1/_2 animation);
        // a mod fighter without that animation falls back to its own confirm voice for this side
        if (o.name != "random" && !fight_.p.play("CharSelectSnd_" + o.name + (sd ? "_2" : "_1"))) {
            if (const Extra* e = extraNamed(o.name)) {
                const int jp = (jpGet_ ? jpGet_(o.name) : jpVoice_) ? 1 : 0;
                const auto& files = e->confirm[sd];
                const auto& line = files[jp].empty() ? files[1 - jp] : files[jp];
                if (!line.empty()) sounds_.emplace_back(line, 1.0f);
            }
        }
        if (story_) {
            o.kind = Out::Kind::Confirm;
            return;
        }
        if (primary && !pendingTeam_.empty()) {
            s.team.swap(pendingTeam_);
            for (Member& m : s.team) m.idleStart = nowMs;
            for (int slot = 1; slot < s.teamSize; ++slot) showName(sd, slot);
        } else {
            s.team.push_back({o.name, palPathOf(o.name, s.palIdx), nameAt(s.cur) == "random" ? nowMs : s.moveMs});
        }
        s.spriteHit = {};
        o.kind = Out::Kind::Step;
        if (static_cast<int>(s.team.size()) == s.teamSize) {
            s.step = Step::Ready;
            s.cur = cellNamed(s.team.front().name);
            s.palIdx = paletteFor(s.team.front());
        } else {
            showName(sd, static_cast<int>(s.team.size()));
        }
    };
    if (primary && !pendingTeam_.empty()) {
        confirm();
        return o;
    }
    // hold the standing character (or press C): the colour editor
    if (primary && s.spriteHit.w > 0 && !lockedAt(s.cur)) {
        if (in.pressed) {
            holdMs_ = s.spriteHit.contains(in.pmx, in.pmy) ? nowMs : -1;
            holdFired_ = false;
        }
        if (holdMs_ >= 0 && in.down) {
            const bool still = s.spriteHit.contains(in.mx, in.my) && std::abs(in.mx - in.pmx) < 10 && std::abs(in.my - in.pmy) < 10;
            if (!still) {
                holdMs_ = -1;
            } else if (!holdFired_ && nowMs - holdMs_ >= kHoldMs) {
                holdFired_ = true;
                o.kind = Out::Kind::Edit;
                o.name = nameAt(s.cur);
                o.palette = s.palIdx;
                o.paletteLabel = paletteLabel();
                return o;
            }
        }
        if (in.text == "c" || in.text == "C") {
            o.kind = Out::Kind::Edit;
            o.name = nameAt(s.cur);
            o.palette = s.palIdx;
            o.paletteLabel = paletteLabel();
            return o;
        }
    }
    if (in.released) {
        const bool wasHold = holdFired_;
        holdFired_ = false;
        holdMs_ = -1;
        if (wasHold) return o;   // the release that ends a hold is not a tap
    }
    if (in.enter) {
        confirm();
        return o;
    }
    if ((in.text == "v" || in.text == "V" || yEdge) && toggleAltVoice(sd)) {   // "Original / Alternate Voice Pack" of the fighters that have one
        o.kind = Out::Kind::Moved;
        return o;
    }
    if (in.tab && stepPalette(s, 1)) {
        o.kind = Out::Kind::Moved;
        return o;
    }
    if (in.released) {
        if (s.spriteHit.w > 0 && s.spriteHit.contains(in.mx, in.my) && s.spriteHit.contains(in.pmx, in.pmy) && stepPalette(s, 1)) {
            o.kind = Out::Kind::Moved;
            return o;
        }
        for (int c = 0; c < kCells; ++c) {
            if (!cellOk(c)) continue;
            const Rect r = cellRect(c);
            if (!r.contains(in.mx, in.my) || !r.contains(in.pmx, in.pmy)) continue;
            if (c == s.cur) {
                confirm();
            } else {
                s.cur = c;
                moved();
            }
            break;
        }
    }
    return o;
}

void CharSelect::draw(GameUi& gfx, const Localization& loc, const std::string& lang, int nowMs, const std::string& restore) {
    if (!ready_ || !gfx.loadScene("Charselect.gbs")) {
        gfx.loadScene(restore);
        return;
    }
    gfx.setViewport(0, 0, kScale);
    gfx.setJapanese(lang == "jp");
    if (extraDirty_) buildExtras(gfx);
    const int sides = twoPlayers_ ? 2 : 1;
    const std::string pre = (lang == "en" || lang.empty()) ? "" : lang + ".";

    auto localised = [&](const std::string& base) {
        // "Textures/charselect/x.png" -> "Textures/charselect/<lang>.x.png" when the user's data has it
        if (pre.empty()) return base;
        const size_t slash = base.rfind('/');
        const std::string alt = base.substr(0, slash + 1) + pre + base.substr(slash + 1);
        return gfx.hasTexture(alt) ? alt : base;
    };
    // draws a view with the pose its player gives each node
    auto drawLayer = [&](Layer& l, const GameUi::Hook& hook) {
        if (!l.v) return;
        gfx.setAnimPlayer(&l.p);
        gfx.drawView(*l.v, hook);
        gfx.setAnimPlayer(nullptr);
    };
    // the original squeezes a label's text into the label's box (a longer language never spills out of the frame)
    // The scale is the one the animation gives the label *right now* (the intro shrinks the plate's text to 0.9), and the
    // width is the narrower of the resting and animated boxes (the "1" next to "PLAYER" starts right after the resting box).  A longer word first gets squeezed sideways, so it keeps the glyph height of
    // the original ("PLAYER" -> "JUGADOR"); only what still does not fit past a 20% squeeze shrinks uniformly.
    auto fit = [&](const GbsNode& n, NodeState& st) {
        if (n.textFit == kFitScaleDown || n.textFit == kFitScaleToFit) return;   // the label's own fit mode squeezes it (gbs_text.h)
        const GbsFont* f = gfx.font(n.fontId);
        float bw = n.w, sc = n.scaleX;
        if (const GbsAnimPlayer* ap = gfx.animPlayer())
            if (const GbsPose* ps = ap->pose(n.id))
                if (ps->kind == 'L') {
                    bw = std::min(n.w, ps->w);   // the animation widens the text box, but the neighbouring number sits at the resting edge
                    sc = ps->scaleX;
                }
        if (!f || bw <= 0) return;
        const float tw = gfx.textWidth(*f, st.text, sc);
        if (tw <= bw) return;
        const float ratio = bw / tw;
        constexpr float kMaxSqueeze = 0.8f;
        st.textSqueezeX = std::max(ratio, kMaxSqueeze);
        if (ratio < kMaxSqueeze) st.textScale = ratio / kMaxSqueeze;
    };
    const float t = nowMs / 1000.0f;

    // ---- 1. the moving city and the art deco window (the BG / Lights animations move them)
    drawLayer(bg_, [&](const GbsNode& n, NodeState& st) {
        const std::string& nm = n.name;
        if (nm == "Blue" || nm == "Fade Up") {
            st.hide = true;
        } else if (nm == "Stage_01" || nm == "Stage_02") {
            const std::string& tx = slotTex_[nm == "Stage_01" ? 0 : 1];
            const bool rnd = tx.find("stage_random") != std::string::npos;
            if (tx.empty() || rnd) st.hide = true;
            else st.texName = tx;
        }
    });

    // ---- 2. pedestals, filmstrip, icon grid, selector, header
    // Locked-in slots keep their own id and colour. Only the next unfilled slot
    // previews a fighter, so the cursor never replaces a previously chosen member.
    struct Place { std::string name, pal; bool preview = false; };
    Place places[2][3];
    bool picking[2]{};
    for (int sd = 0; sd < sides; ++sd) {
        Side& s = side_[sd];
        s.spriteHit = {};
        picking[sd] = !atStage_ && s.step == Step::Fighter && (sd == 0 || independent_ || player() == 1);
        for (size_t k = 0; k < s.team.size(); ++k) places[sd][k] = {s.team[k].name, s.team[k].pal, false};
        if (picking[sd] && !s.contains(cursorName(sd)) && s.team.size() < 3) {
            const std::string name = cursorName(sd);
            places[sd][s.team.size()] = {name, palPathOf(name, s.palIdx), true};
        }
    }
    const GbsNode* frame = fight_.v->find("Main Filmstrip Frame (Over Icons)");
    const GbsPose* framePose = frame ? fight_.p.pose(frame->id) : nullptr;
    const float stripAlpha = framePose ? framePose->alpha() : 1.0f;
    drawLayer(fight_, [&](const GbsNode& n, NodeState& st) {
        const std::string& nm = n.name;
        if (nm.size() >= 8 && nm[0] == 'P' && (nm[1] == '1' || nm[1] == '2') && nm.compare(2, 2, "_F") == 0 &&
            nm[4] >= '1' && nm[4] <= '3' && nm[5] == '_') {
            const int sd = nm[1] - '1', slot = nm[4] - '1';
            const Place& p = places[sd][slot];
            if (nm.compare(6, std::string::npos, "Name") == 0) {
                st.hide = true;  // draw above all pillars so the rear names stay visible
            } else if (nm.compare(6, std::string::npos, "AltVoice") == 0) {
                st.hide = !p.preview || lockedAt(side_[sd].cur) || !altGet_ || !charvoice::hasAlt(p.name) || side_[sd].teamSize > 1;
                if (!st.hide) {
                    st.hasText = true;
                    st.text = packLabel(altGet_(p.name) ? loc.trOr("AltVOSelection", "{u}Alternate Voice Pack {d}") : loc.trOr("BaseVOSelection", "{u}Original Voice Pack {d}"));
                    fit(n, st);
                }
            }
        } else if (nm == "TopRowFirstSelect" || nm == "TopRowSecondSelect" || nm == "BottomRowFirstSelect") {
            st.hide = true;
        } else if (nm == "P1Selector" || nm == "P2Selector") {
            const int sd = nm == "P1Selector" ? 0 : 1;
            st.hide = !picking[sd];
            if (st.hide) return;
            const int cell = side_[sd].cur;
            const bool same = picking[1 - sd] && side_[1 - sd].cur == cell;
            const GbsPose* ps = fight_.p.pose(n.id);
            const float bx = selRestX_[sd] + (ps ? ps->x - n.x : 0), by = selRestY_[sd] + (ps ? ps->y - n.y : 0);
            const float offset = same ? (sd == 0 ? -4.0f : 4.0f) : 0;
            st.dx = selX_ + stepX_ * (cell % 3) - bx + offset;
            st.dy = selY_ + stepY_ * (cell / 3) - by + offset;
            st.alpha = 0.84f + 0.16f * std::sin(t * 6.0f);
        } else if (nm == "Character Select Header") {
            st.texName = localised("Textures/charselect/charselect_winged_frame01.png");
        } else if (nm == "Character Select Icons (Glow Off)") {
            if (stripAlpha < 0.02f) return;
            for (int c = 0; c < kCells; ++c) {
                if (!cellOk(c)) continue;
                const std::string id = nameAt(c);
                const bool sel = (picking[0] && c == side_[0].cur) || (picking[1] && c == side_[1].cur);
                std::string tex = charTex("charselect_select_icons_", id, lockedAt(c) ? "03" : (sel ? "02" : "01"));
                if (id == "random") tex = localised(tex);
                if (SDL_Texture* tx = gfx.texture(tex)) {
                    const float x = gridX_ + stepX_ * (c % 3), y = gridY_ + stepY_ * (c / 3);
                    gfx.drawTexture(tx, x, y, cellW_, cellH_, 0, 0, 0, false, false, Col{255, 255, 255, 255}, stripAlpha);
                }
            }
        }
    });

    // Back pillars first. The placement anchors and the pillars move with the intro.
    for (int sd = 0; sd < sides; ++sd) {
        Side& s = side_[sd];
        const bool flip = sd == 1;
        const std::string prefix = flip ? "P2_" : "P1_";
        for (int k = 2; k >= 0; --k) {
            const Place& p = places[sd][k];
            if (p.name.empty()) continue;
            const std::string num = std::to_string(k + 1);
            const GbsNode* pil = fight_.v->find(prefix + "L" + num + "_PillarGrp");
            if (!pil) continue;
            const GbsPose* pp = fight_.p.pose(pil->id);
            const GbsNode* anchor = fight_.v->find(prefix + "F" + num + "_Placement");
            const GbsPose* at = anchor ? fight_.p.pose(anchor->id) : nullptr;
            const float hx = (pp ? pp->x : pil->x) + (at && at->x >= 0 && at->x < 100 ? at->x : 50.0f);
            const float hy = (pp ? pp->y : pil->y) + (k == 0 ? 23.0f : 10.0f);
            const float scale = s.teamSize == 1 ? 1.0f : k == 0 ? 0.85f : 0.70f;
            const int age = nowMs - (p.preview ? s.moveMs : s.team[k].idleStart);
            const float alpha = p.preview ? clamp01(age / 140.0f) : 1.0f;
            const std::string plate = charTex("charselect_pedestal_name_", p.name == "random" ? "unknown" : p.name);
            if (SDL_Texture* tx = gfx.texture(plate)) {
                const float w = s.teamSize == 1 ? 300 : k == 0 ? 214 : 176;
                const float y = hy + (s.teamSize == 1 ? -1 : k == 0 ? 26 : 8);
                gfx.drawTexture(tx, hx - w / 2, y, w, w * 0.264f, 0, 0, 0, false, false, Col{255,255,255,255}, alpha);
            }
            if (p.name == "random" || (p.preview && lockedAt(s.cur))) continue;
            Rect* hit = p.preview ? &s.spriteHit : nullptr;
            if (extraNamed(p.name)) {
                drawExtra(gfx, p.name, p.pal, hx, hy, flip, alpha, hit, kStandHeight * scale);
            } else if (const CharSprite* cs = sprites_.get(gfx, p.name, p.pal)) {
                CharSprites::draw(gfx, *cs, age, hx, hy, flip, alpha, scale);
                if (hit && !cs->idle.empty()) {
                    const CharSpriteFrame& f = cs->idle[0];
                    const float ratio = CharSprites::kScale * scale;
                    *hit = Rect{static_cast<int>((hx - (flip ? f.w - f.hotX : f.hotX) * ratio) * kScale),
                                static_cast<int>((hy - f.hotY * ratio) * kScale), static_cast<int>(f.w * ratio * kScale), static_cast<int>(f.h * ratio * kScale)};
                }
            } else if (SDL_Texture* icon = gfx.texture(charTex("charselect_select_icons_", p.name))) {
                // The user's UI may have portraits without character_select_*.spr.msb.
                const float w = 96 * scale;
                gfx.fillRect(hx - w/2 - 3, hy - w - 3, w + 6, w + 6, Col{166,125,85,static_cast<uint8_t>(255 * alpha)});
                gfx.fillRect(hx - w/2 - 2, hy - w - 2, w + 4, w + 4, Col{23,14,9,static_cast<uint8_t>(255 * alpha)});
                gfx.drawTexture(icon, hx - w / 2, hy - w, w, w, 0, 0, 0, false, false, Col{255,255,255,255}, alpha);
                if (hit) *hit = {int((hx - w / 2) * kScale), int((hy - w) * kScale), int(w * kScale), int(w * kScale)};
            }
        }
    }

    // ---- 3. SELECT SIZE panels. A waiting P2 keeps its own size while P1 picks.
    if (!story_) {
        const std::string sizeKey[3] = {"One Super-Powerful Character", "Two Medium-Powered Characters", "Three Regular-Powered Characters"};
        auto sizePanel = [&](Layer& l, int player) {
            // the labels of the file sit to the right of what they belong to; the original centres each text on its frame / header
            auto centreOn = [&](const GbsNode& n, NodeState& st, const char* ref) {
                float rx, ry, rw, rh, lx, ly, lw, lh;
                if (!findAbs(l.v->nodes, ref, 0, 0, rx, ry, rw, rh) || !findAbs(l.v->nodes, n.name, 0, 0, lx, ly, lw, lh)) return;
                const GbsPose* ps = l.p.pose(n.id);
                const float left = lx + (ps ? ps->x - n.x : 0.0f), w = ps ? ps->w : n.w;
                st.dx = (rx + rw / 2) - (left + w / 2);
                st.alignOverride = 1;
            };
            drawLayer(l, [&](const GbsNode& n, NodeState& st) {
                const std::string& nm = n.name;
                if (nm == "Demo_Grp" || nm.rfind("TXT_HELPER", 0) == 0) {
                    st.hide = true;
                } else if (nm == "Color Select") {
                    st.dy = -n.y;   // the scene keeps the frame group parked above the screen (the colour page); the size page puts it at 0
                } else if (nm == "Player Name") {
                    st.hasText = true;
                    st.text = upper(loc.trOr("PLAYER", "PLAYER")) + " " + std::to_string(player + 1);
                    centreOn(n, st, "Header");
                    fit(n, st);
                } else if (nm == "Size Header") {
                    st.hasText = true;
                    st.text = upper(loc.trOr("SELECT TEAM SIZE", "SELECT SIZE"));
                    fit(n, st);
                } else if (nm == "Team Select Size Body Text") {
                    st.hasText = true;
                    st.text = loc.trOr(sizeKey[side_[player].teamSize - 1], sizeKey[side_[player].teamSize - 1]);
                    centreOn(n, st, "Frame");
                    fit(n, st);
                } else if (nm == "ButtonConfig") {
                    st.hasText = true;
                    st.hide = player != this->player() && !independent_;
                    st.text = upper(plainTokens(loc.trOr("ExitMessage", "Press {selg} to exit")));
                    centreOn(n, st, "Frame");
                    fit(n, st);
                }
            });
        };
        for (int sd = 0; sd < sides; ++sd) {
            Side& s = side_[sd];
            if (!atStage_ && (s.step == Step::Size || s.size.p.running("Outro"))) sizePanel(s.size, sd);
        }
    }

    // ---- 4. Each player's own portrait, size and locked-in team tokens.
    for (int sd = 0; sd < sides; ++sd) {
        Side& s = side_[sd];
        if (atStage_ || s.step == Step::Size) continue;
        if (s.step == Step::Fighter && !picking[sd]) continue;
        const std::string cname = cursorName(sd);
        const bool random = cname == "random", locked = lockedAt(s.cur);
        const std::string title = random ? std::string("Textures/charselect/charselect_portrait_name_unknown01.png")
                                     : charTex("charselect_portrait_name_", cname);
        const std::string lockedText = upper(loc.trOr("Locked!", "Locked!"));
        drawLayer(s.portrait, [&](const GbsNode& n, NodeState& st) {
            const std::string& nm = n.name;
            if (nm == "Portrait") {
                if (random) st.hide = true;
                else st.texName = charTex("charselect_portraits_", cname);
            } else if (nm == "PortraitName") {
                st.texName = title;
            } else if (nm == "Highlight") {
                st.hide = true;
            } else if (nm == "Demo_GRP") {
                st.hide = !locked;
            } else if (nm == "Demo_Text") {
                st.hasText = true;
                st.text = lockedText;
                st.textColor = Col{58, 30, 20, 255};
                fit(n, st);
            } else if (nm == "Player Number") {
                st.hasText = true;
                st.text = upper(loc.trOr("PLAYER", "PLAYER")) + " " + std::to_string(sd + 1);
                st.forceBox = true;
                st.forceX = sd == 0 ? 348 : 831;
                st.forceY = 623;
                st.forceW = 102;
                st.forceH = 43;
                st.alignOverride = 1;
                st.fitOverride = kFitScaleDown;
            } else if (nm == "Player Number Text") {
                st.hide = true;
            } else if (nm == "NumFightersToken") {
                st.texName = "Textures/charselect/charselect_data_frame_teamnumber_0" + std::to_string(s.teamSize) + ".png";
            } else if (nm == "F1_Token" || nm == "F2_Token" || nm == "F3_Token") {
                const int k = nm[1] - '1';
                const Place& p = places[sd][k];
                if (k < s.teamSize) {
                    const std::string id = p.name.empty() || (p.preview && locked) ? "unknown" : p.name;
                    if (k == static_cast<int>(s.team.size()) || extraNamed(id))
                        st.texName = charTex("data_charcoin_", id, "_glow01");
                    else st.texName = charTex("charselect_data_charcoin_", id == "squigly" ? "squiggley" : id);
                }
            }
        });
    }

    // ---- 5. SELECT STAGE
    if (stage_.v && !stages_.empty() && (atStage_ || stage_.p.running("StageSelectOutro"))) {
        const StageInfo& si = stages_[stageIdx_];
        auto centreOn = [&](const GbsNode& n, NodeState& st, const char* ref) {
            float rx, ry, rw, rh, lx, ly, lw, lh;
            if (!findAbs(stage_.v->nodes, ref, 0, 0, rx, ry, rw, rh) || !findAbs(stage_.v->nodes, n.name, 0, 0, lx, ly, lw, lh)) return;
            const GbsPose* ps = stage_.p.pose(n.id);
            const float left = lx + (ps ? ps->x - n.x : 0.0f), w = ps ? ps->w : n.w;
            st.dx += (rx + rw / 2) - (left + w / 2);
            st.alignOverride = 1;
        };
        drawLayer(stage_, [&](const GbsNode& n, NodeState& st) {
            const std::string& nm = n.name;
            if (nm == "Character Select") {
                // the name bar, its arrows and the "Random" tag sit along the bottom of the screen (the scene parks them at the top)
                st.dx = -n.x;
                st.dy = 440.0f;
            } else if (nm == "LevelImage" || nm == "LevelImageDupe") {
                st.hide = true;   // this scene's own picture slots are unused: the picture lives in the background window
            } else if (nm == "StageNameLabel") {
                st.hasText = true;
                st.text = si.id == "random" ? loc.trOr("Random", "Random") : loc.trOr(si.key, si.key);
                centreOn(n, st, "Stage Name Frame");
                fit(n, st);
            } else if (nm == "Random Text") {
                st.hasText = true;
                st.text = upper(loc.trOr("Random", "Random"));
                fit(n, st);
            } else if (nm == "Player Name") {
                st.hasText = true;
                st.text = upper(loc.trOr("STAGE SELECT", "SELECT STAGE"));
                centreOn(n, st, "Header");
                fit(n, st);
            } else if (nm == "Buttons_GRP" || nm == "Glows" || nm == "Arrow Up Stage Select" || nm == "Arrow Down Stage Select") {
                st.hide = !atStage_ || !hasVariants();
                if (nm == "Glows") st.dy = -10;
                if (nm == "Buttons_GRP") st.dy = 10;
            } else if (nm == "LP_Button_Off") {
                st.dy = 9;
            } else if (nm == "Song Name" || nm == "Demo_Grp" || nm == "Demo_Txt" ||
                       nm == "Reserve_Label_P1" || nm == "Reserve_Label_P2" || nm.rfind("TXT_HELPER", 0) == 0) {
                st.hide = true;
            }
        });
    }

    // ---- 6. Cancel and colour hints on the active side.
    const int active = player();
    Side& current = side_[active];
    const std::string cname = cursorName();
    const bool random = cname == "random", locked = cursorLocked();
    if (step() == Step::Fighter) {
        std::string msg = upper(plainTokens(loc.trOr("CancelMessage", "Press {selg} to cancel")));
        const GbsFont* f = gfx.fontNamed("Subheader w Wings");   // the slim art deco face of the original's cancel line
        if (f) {
            const char* dfName = active == 1 ? "Player Data Frame Right" : "Player Data Frame Left";
            const GbsNode* df = current.portrait.v ? current.portrait.v->find(dfName) : nullptr;
            const GbsPose* pose = df ? current.portrait.p.pose(df->id) : nullptr;
            const float slideX = (pose && df) ? (pose->x - df->x) : 0.0f;
            const float bx = (active == 1 ? 770.0f : 26.0f) + slideX, by = 668.0f, bw = 480.0f, bh = 34.0f, sc = 1.08f;
            const Col dark{12, 6, 4, 255};
            const int off[4][2] = {{-2, 0}, {2, 0}, {0, -2}, {0, 2}};
            for (auto& o : off) gfx.drawLabelText(*f, msg, bx + o[0], by + o[1], bw, bh, 1, true, dark, sc, 0.9f);
            gfx.drawLabelText(*f, msg, bx, by, bw, bh, 1, true, Col{234, 230, 224, 255}, sc, 1.0f);
        }
    }

    // ---- 6b. the colour of the character on the pedestal ("COLOR 3 / 31" + the file name of a mods/pal palette) when there is a choice
    if (step() == Step::Fighter && !random && !locked) {
        const auto pit = pals_.find(cname);
        const bool many = pit != pals_.end() && pit->second.size() > 1;
        const std::string label = paletteLabel();
        const std::string file = label.rfind("mod:", 0) == 0 ? upper(label.substr(4)) : label.rfind("fav:", 0) == 0 ? "* " + upper(label.substr(4)) : std::string();
        if (const GbsFont* f = gfx.fontNamed("Subheader w Wings")) {
            const float bx = active == 1 ? 810.0f : 20.0f, bw = 450.0f, bh = 30.0f;
            const Col dark{12, 6, 4, 255};
            const int off[4][2] = {{-2, 0}, {2, 0}, {0, -2}, {0, 2}};
            // a mod's fighter is drawn taller than the game's sprites: the labels move up out of its way
            const float lift = -72.0f;
            auto line = [&](const std::string& t, float by, float sc, Col col) {
                by += lift;
                for (auto& o : off) gfx.drawLabelText(*f, t, bx + o[0], by + o[1], bw, bh, 1, true, dark, sc, 0.9f);
                gfx.drawLabelText(*f, t, bx, by, bw, bh, 1, true, col, sc, 1.0f);
            };
            if (many) {
                const std::string msg = "COLOR " + std::to_string(current.palIdx + 1) + " / " + std::to_string(pit->second.size());
                line(msg, 82.0f, 0.85f, Col{255, 214, 120, 255});                       // in the dark above the pedestals
                if (!file.empty()) line(file, 112.0f, 0.55f, Col{235, 225, 210, 255});   // mods/pal file name or the favourite's name
            }
            // how to reach the colour editor
            if (current.spriteHit.w > 0) line(zloc::tr("HOLD THE CHARACTER: YOUR COLOUR", "MANTEN PULSADO EL PERSONAJE: TU COLOR"), many ? (file.empty() ? 112.0f : 136.0f) : 82.0f, 0.42f,
                                       Col{200, 190, 176, 255});
        }
    }

    // ---- 7. fade in
    if (fade_.v) {
        drawLayer(fade_, nullptr);   // FadeIn: black to clear over 5 ticks
    } else {
        const float fade = 1.0f - clamp01(static_cast<float>(nowMs - enterMs_) / 260.0f);
        if (fade > 0.01f) gfx.fillRect(0, 0, kCanvasW, kCanvasH, Col{0, 0, 0, static_cast<uint8_t>(255.0f * fade)});
    }

    gfx.loadScene(restore);
}

}  // namespace menu
}  // namespace zengine
