// foit_duel.cpp - see foit_duel.h.
#include "foit_duel.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "palfx.h"

namespace zengine {
namespace fight {
namespace {

// Slots of the engine's object record the adapter reads (see docs/RE_NOTES.md).
constexpr int kSlotPlayerNum = 25;
constexpr int kSlotTeamPos = 26, kSlotIsPoint = 27, kSlotAssistOk = 28;
constexpr int kSlotFacing = 56;
constexpr int kSlotHitStun = 53;
constexpr int kSlotThrown = 10, kSlotSkipped = 58, kSlotInvincible = 61, kSlotInteract = 143;
constexpr int kSlotTotalStun = 38;
constexpr int kSlotRedLife = 65;
constexpr int kSlotSuperBar = 66, kSlotSuperFlash = 71, kSlotSuperShadows = 72;
constexpr int kSlotPalFxSelf = 73, kSlotPalFxSelf2 = 75, kSlotPalFxHit = 77, kSlotPalFxStatus = 79;
constexpr int kSlotXVel = 158, kSlotYVel = 159;
constexpr int kSlotXScale = 164, kSlotYScale = 165, kSlotAlpha = 166;
constexpr int kSlotFx32 = 80, kSlotFx32Frame = 81, kSlotFx32Blend = 82, kSlotArtRotation = 122;
constexpr int kSlotComboHits = 11;   // hits the fighter has landed in the combo that is running

constexpr uint32_t kSnapMagic = 0x32554446u;  // "FDU2"
constexpr uint16_t kAttackBits = kLP | kMP | kHP | kLK | kMK | kHK;

constexpr float kMaxMeterSlot = 500.0f;  // SUPERBAR: 100 per level, 5 levels

template <typename T>
void put(std::vector<uint8_t>& o, const T& v) {
    const uint8_t* p = reinterpret_cast<const uint8_t*>(&v);
    o.insert(o.end(), p, p + sizeof(T));
}

template <typename T>
bool get(const uint8_t*& p, const uint8_t* end, T* v) {
    if (static_cast<size_t>(end - p) < sizeof(T)) return false;
    std::memcpy(v, p, sizeof(T));
    p += sizeof(T);
    return true;
}

// 16-bit unsigned clamp of a float.
uint16_t u16(float v) { return v <= 0 ? 0 : (v >= 65535.0f ? 65535 : static_cast<uint16_t>(v)); }

// What kind of attack the opponent could read (what the AI wants): the move names say the button ("s.WP", "c.MK", "j.HP"); everything
// else (specials, supers) counts as heavy.
CharState attackState(const rt::Object& o) {
    if (o.def && o.state >= 0 && static_cast<size_t>(o.state) < o.def->states.size()) {
        const std::string& n = o.st().name;
        auto has = [&n](const char* button) { return n.find(button) != std::string::npos; };
        if (has(".WP") || has(".WK")) return CharState::kAttackLight;
        if (has(".MP") || has(".MK")) return CharState::kAttackMedium;
    }
    return CharState::kAttackHeavy;
}

// The coarse state the HUD / AI / debug overlay know (the real state is the one in the .foit; this is only a label).
CharState labelOf(const rt::Object& o, int phase) {
    if (phase == rt::Match::Intro) return CharState::kIntro;
    if (o.life() <= 0) return CharState::kDead;
    const bool air = !o.onGround;
    if ((o.fb & rt::fl::B_Blocking) != 0) return air ? CharState::kBlockAir : CharState::kBlockStand;
    if ((o.fb & rt::fl::B_GotHit) != 0 || o.slots[kSlotHitStun] > 0) return air ? CharState::kHitstunAir : CharState::kHitstunStand;
    if ((o.fb & rt::fl::B_Attack) != 0) return attackState(o);
    if (air) return CharState::kJumpFall;
    const float vx = o.slots[kSlotXVel];
    if (std::fabs(vx) > 0.25f) return (vx > 0) == (o.slots[kSlotFacing] == 1.0f) ? CharState::kWalkForward : CharState::kWalkBack;
    return CharState::kIdle;
}

}  // namespace

void FoitDuel::splitInput(uint16_t buttons, int* dir, uint32_t* mask) {
    const uint16_t b = expandMacros(buttons);
    int dx = 0, dy = 0;   // opposite directions cancel (neutral on that axis)
    if (b & kRight) ++dx;
    if (b & kLeft) --dx;
    if (b & kUp) ++dy;
    if (b & kDown) --dy;
    int d = rt::DirNeutral;
    if (dx > 0) d = dy > 0 ? rt::DirUpRight : (dy < 0 ? rt::DirDownRight : rt::DirRight);
    else if (dx < 0) d = dy > 0 ? rt::DirUpLeft : (dy < 0 ? rt::DirDownLeft : rt::DirLeft);
    else d = dy > 0 ? rt::DirUp : (dy < 0 ? rt::DirDown : rt::DirNeutral);
    *dir = d;
    *mask = static_cast<uint32_t>((b >> 4) & 0x3F);   // kLP..kHK = bits 4..9 -> sample buttons 0..5
}

int FoitDuel::sideOfObject(const rt::Object* o) const {
    const rt::Object* l = o && o->leader ? o->leader : o;
    return l && l->slots[kSlotPlayerNum] >= 2.0f ? 1 : 0;
}

bool FoitDuel::eventOwner(const rt::Event& e, int& side, int& member) const {
    for (int sd = 0; sd < 2; ++sd)
        for (int k = 0; k < n_[sd]; ++k)
            if (mem_[sd][k] && mem_[sd][k].get() == e.owner) {
                side = sd;
                member = k;
                return true;
            }
    return false;
}

bool FoitDuel::eventHolds(const rt::Event& e, const foit::Chain& c, const std::vector<std::pair<int, uint32_t>>& extra) {
    int side = 0, member = 0;
    if (!eventOwner(e, side, member)) return false;
    rt::Object* who = mem_[side][member].get();   // the object that raised it may be gone already: then its fighter answers
    for (rt::Object* o : w_.objects)
        if (o->id == e.object && o->leader == e.owner) who = o;
    std::vector<std::pair<int, float>> saved;
    saved.reserve(extra.size());
    for (const auto& [slot, bits] : extra) {
        if (slot < 0 || static_cast<size_t>(slot) >= foit::kSlotCount) continue;
        saved.emplace_back(slot, who->slots[slot]);
        std::memcpy(&who->slots[slot], &bits, sizeof(float));
    }
    const bool held = rt::testScript(*who, w_, c);
    for (auto it = saved.rbegin(); it != saved.rend(); ++it) who->slots[it->first] = it->second;
    return held;
}

int FoitDuel::pointIndex(int side) const {
    const int sd = side & 1;
    if (!teams_) return 0;
    for (int k = 0; k < n_[sd]; ++k)
        if (mem_[sd][k]->slots[kSlotIsPoint] != 0) return k;
    return 0;
}

float FoitDuel::memberLife(int side, int idx) const {
    const int sd = side & 1;
    return std::clamp(mem_[sd][idx]->life() / maxLife_[sd][idx], 0.0f, 1.0f);
}

float FoitDuel::memberRedLife(int side, int idx) const {
    const int sd = side & 1;
    return std::clamp(mem_[sd][idx]->slots[kSlotRedLife] / maxLife_[sd][idx], 0.0f, 1.0f);
}

float FoitDuel::memberStun(int side, int idx) const { return mem_[side & 1][idx]->slots[kSlotTotalStun]; }

float FoitDuel::memberStunMax(int side, int idx) const {
    const foit::Object* def = mem_[side & 1][idx]->def;
    float f = 0.0f;
    if (def && def->slotDefaultsValid) std::memcpy(&f, &def->slotDefaults[kSlotTotalStun], sizeof f);
    return f > 0.0f ? f : 240.0f;
}

bool FoitDuel::init(const FoitDuelConfig& cfg) {
    ready_ = false;
    if (!cfg.ch[0] || !cfg.ch[1]) return false;
    cfg_ = cfg;
    w_ = rt::World();
    events_.clear();
    lastHits_ = 0;
    w_.leftWall = -cfg_.stageHalf;
    w_.rightWall = cfg_.stageHalf;
    w_.floorY = 0;
    // the stun ("Drama") table: the player's _dizzy_values.ini when there is one, else the numbers the game's own Undizzy lesson states
    // (Undizzy_Exp05: light 15, medium 20, heavy 30; a special always counts as medium, blockbusters add nothing)
    rt::parseStrengthTable(cfg_.dizzyText.empty() ? std::string("Light 15\nMedium 20\nHeavy 30\n") : cfg_.dizzyText, w_.strengthTable);
    teams_ = false;
    for (int sd = 0; sd < 2; ++sd) {
        n_[sd] = 1 + (cfg_.mate[sd][0] ? 1 : 0) + (cfg_.mate[sd][0] && cfg_.mate[sd][1] ? 1 : 0);   // a gap (3rd without 2nd) is ignored
        if (n_[sd] > 1) teams_ = true;
    }
    w_.teams = teams_;
    for (int sd = 0; sd < 2; ++sd) {
        for (int k = 0; k < n_[sd]; ++k) {
            const std::shared_ptr<const foit::Character>& chp = k == 0 ? cfg_.ch[sd] : cfg_.mate[sd][k - 1];
            mem_[sd][k] = std::make_unique<rt::Object>();
            rt::Object& o = *mem_[sd][k];
            const foit::Character& ch = *chp;
            rt::init(o, ch, ch.body, cfg_.startX[sd], sd == 0);
            // Give each active fighter its own reproducible stream before the scripts get their first tick.
            // Old replays and headless callers without a seed retain init()'s original starting value.
            if (cfg_.introPoses && cfg_.introSeed && k == 0)
                o.rng = cfg_.introSeed ^ (sd == 0 ? 0u : 0x9e3779b9u);
            o.slots[kSlotPlayerNum] = sd == 0 ? 1.0f : 2.0f;
            o.slots[kSlotTeamPos] = static_cast<float>(k);
            o.slots[kSlotIsPoint] = k == 0 ? 1.0f : 0.0f;
            o.charId = k == 0 ? cfg_.charId[sd] : cfg_.mateCharId[sd][k - 1];
            o.palette = k == 0 ? cfg_.palette[sd] : cfg_.matePalette[sd][k - 1];
            o.assist = rt::findAssistMove(ch, cfg_.assist[sd][k]);
        }
    }
    mem_[0][0]->enemy = mem_[1][0].get();
    mem_[1][0]->enemy = mem_[0][0].get();
    for (int sd = 0; sd < 2; ++sd) {
        for (int k = 0; k < n_[sd]; ++k) {
            rt::Object& o = *mem_[sd][k];
            o.enemy = mem_[1 - sd][0].get();
            // partners start where the shipped engine keeps them: waiting offscreen (their own Offscreen_Idle state), never on the stage
            int st = k == 0 ? rt::findState(*o.def, "Stand") : rt::findState(*o.def, "Offscreen_Idle");
            if (st < 0) st = rt::findState(*o.def, "Stand");
            rt::enterState(o, w_, st < 0 ? 0 : st);
            maxLife_[sd][k] = std::max(1.0f, o.life());
            // the character data's TOTALSTUN default is the *full* mark of the Drama gauge (240), not where a fighter starts: a fight begins with an
            // empty gauge ("their Drama gauge will start to build up" - Undizzy_Exp01), and a combo that starts at 240 would count as started at max
            o.slots[kSlotTotalStun] = 0.0f;
            const float frac = std::clamp(cfg_.startLife[sd][k], 0.01f, 4.0f);
            // above 1: more life than the character normally has (the exe raises that fighter's maximum too: its bar starts full)
            if (frac > 1.0f) maxLife_[sd][k] *= frac;
            if (frac != 1.0f) o.life() = o.slots[kSlotRedLife] = maxLife_[sd][k] * (frac > 1.0f ? 1.0f : frac);
            if (k == 0 && cfg_.startMeterBars[sd] > 0) o.slots[kSlotSuperBar] = static_cast<float>(std::clamp(cfg_.startMeterBars[sd], 0, 5)) * 100.0f;
            w_.objects.push_back(&o);
        }
    }
    rt::MatchOptions mo;
    mo.roundSeconds = cfg_.training ? 0 : cfg_.roundSeconds;
    mo.roundsToWin = cfg_.roundsToWin;
    mo.introGoTicks = cfg_.introGoTicks;
    mo.introRounds = cfg_.introPoses ? 1 : 0;
    mo.readyTicks = cfg_.readyTicks;
    mo.endHold = cfg_.endHold;
    mo.preRollTicks = cfg_.preRollTicks;
    mo.endless = cfg_.training;
    mo.tieBreak = cfg_.tieBreak;
    rt::startMatch(w_, mo);
    w_.events.clear();
    prev_[0] = prev_[1] = rt::Sample();
    rawPrev_[0] = rawPrev_[1] = 0;
    ready_ = true;
    return true;
}

void FoitDuel::step(uint16_t in0, uint16_t in1) {
    if (!ready_) return;
    if (preStep_) preStep_(in0, in1);
    const uint16_t raw[2] = {expandMacros(in0), expandMacros(in1)};
    const int phase = w_.match.phase;
    // An attack button pressed (a new press, not one held since before) during the entrance cuts it short.  It is part of the
    // replicated input, so both peers agree.
    if (cfg_.skipIntroOnButton && phase == rt::Match::Intro && w_.match.phaseTicks > 1) {
        for (int i = 0; i < 2; ++i)
            if ((raw[i] & ~rawPrev_[i] & kAttackBits) != 0) {
                rt::matchSkipIntro(w_);
                break;
            }
    }
    rawPrev_[0] = raw[0];
    rawPrev_[1] = raw[1];
    // The pad only reaches the fighters while a fight is on: during the entrance, the round card and the round end nobody can act
    // (the shipped game cuts the control from outside the .foit scripts; here it is part of the world, so rollback sees it too).
    // With the round card disabled, a skip enters Fight immediately. The press
    // belongs to the opening tick and must not also launch a punch or a kick.
    const bool live = phase == rt::Match::Fight || phase == rt::Match::Settle || phase == rt::Match::Off;
    rt::Sample s[2];
    for (int i = 0; i < 2; ++i) {
        int dir = rt::DirNeutral;
        uint32_t mask = 0;
        if (live) splitInput(raw[i], &dir, &mask);
        s[i] = rt::composeSample(prev_[i], dir, mask);
        prev_[i] = s[i];
    }
    const uint64_t hitsBefore = w_.stats.hits + w_.stats.blocks;
    w_.events.clear();
    for (int i = 0; i < 2; ++i) {   // the lesson's rules (a load of the world gives the defaults back, so they are set again every tick)
        w_.forbidden[i] = rules_[i].forbidden;
        w_.noBlock[i] = rules_[i].noBlock;
        w_.gate[i] = rules_[i].gate;
    }
    rt::tickAll(w_, s, 2);
    events_.swap(w_.events);
    w_.events.clear();
    lastHits_ = static_cast<int>(w_.stats.hits + w_.stats.blocks - hitsBefore);
}

void FoitDuel::save(std::vector<uint8_t>& out) const {
    out.clear();
    put(out, kSnapMagic);
    for (int i = 0; i < 2; ++i) put(out, prev_[i]);
    for (int i = 0; i < 2; ++i) put(out, rawPrev_[i]);
    std::vector<uint8_t> world;
    rt::saveWorld(w_, world);
    put(out, static_cast<uint32_t>(world.size()));
    out.insert(out.end(), world.begin(), world.end());
}

bool FoitDuel::load(const uint8_t* data, size_t size) {
    if (!ready_ || !data) return false;
    const uint8_t* p = data;
    const uint8_t* end = data + size;
    uint32_t magic = 0, wsize = 0;
    if (!get(p, end, &magic) || magic != kSnapMagic) return false;
    rt::Sample prev[2];
    for (int i = 0; i < 2; ++i)
        if (!get(p, end, &prev[i])) return false;
    uint16_t rawPrev[2];
    for (int i = 0; i < 2; ++i)
        if (!get(p, end, &rawPrev[i])) return false;
    if (!get(p, end, &wsize) || static_cast<size_t>(end - p) < wsize) return false;
    std::vector<rt::Object*> chars;
    for (int sd = 0; sd < 2; ++sd)
        for (int k = 0; k < n_[sd]; ++k) chars.push_back(mem_[sd][k].get());
    if (!rt::loadWorld(w_, chars, p, wsize)) return false;
    prev_[0] = prev[0];
    prev_[1] = prev[1];
    rawPrev_[0] = rawPrev[0];
    rawPrev_[1] = rawPrev[1];
    events_.clear();
    lastHits_ = 0;
    return true;
}

uint64_t FoitDuel::hash() const {
    uint64_t h = rt::hashWorld(w_);
    for (int i = 0; i < 2; ++i) {   // the edge state of the pad decides the next tick as much as the world does
        const uint8_t* p = reinterpret_cast<const uint8_t*>(&prev_[i]);
        for (size_t k = 0; k < sizeof(rt::Sample); ++k) h = (h ^ p[k]) * 0x100000001b3ull;
        h = (h ^ rawPrev_[i]) * 0x100000001b3ull;
    }
    return h;
}

void FoitDuel::project(MatchState& s) const {
    const int phase = w_.match.phase;
    for (int i = 0; i < 2; ++i) {
        const int pi = pointIndex(i);
        const rt::Object& o = *mem_[i][pi];
        Fighter& f = s.p[i];
        f.x = toFixed(o.x);
        f.y = toFixed(o.y);
        f.vx = toFixed(o.slots[kSlotXVel]);
        f.vy = toFixed(o.slots[kSlotYVel]);
        f.health = static_cast<int32_t>(std::clamp(o.life() * 1000.0f / maxLife_[i][pi], 0.0f, 1000.0f));
        f.meter = static_cast<int32_t>(std::clamp(o.slots[kSlotSuperBar], 0.0f, kMaxMeterSlot) * 10.0f);
        f.comboCount = u16(o.slots[kSlotComboHits]);
        f.state = labelOf(o, phase);
        f.facing = o.slots[kSlotFacing] == 1.0f ? Facing::kRight : Facing::kLeft;
        f.airborne = o.onGround ? 0 : 1;
        f.stateTimer = u16(static_cast<float>(std::max(0, o.nodeDur - o.nodeTimer)));
        const bool blocking = (o.fb & rt::fl::B_Blocking) != 0;
        f.hitstun = blocking ? 0 : u16(o.slots[kSlotHitStun]);
        f.blockstun = blocking ? u16(o.slots[kSlotHitStun]) : 0;
        f.hitstop = u16(o.slots[52]);
    }
    s.roundTimer = u16(static_cast<float>(w_.match.clock));
    s.roundOver = (phase == rt::Match::Settle || phase == rt::Match::Ending || phase == rt::Match::Over) ? 1 : 0;
    // the checksum GGPO compares: the world hash folded into the shared PRNG field
    const uint64_t h = hash();
    s.rng = static_cast<uint32_t>(h) ^ static_cast<uint32_t>(h >> 32);
}

bool FoitDuel::superFlash(int side) const {
    const int sd = side & 1;
    for (int k = 0; k < n_[sd]; ++k)
        if (mem_[sd][k]->slots[kSlotSuperFlash] != 0) return true;
    return false;
}

float FoitDuel::lifeFraction(int side) const { return memberLife(side, pointIndex(side)); }

void FoitDuel::setStart(int side, int lifePct, int meterBars) {
    const int i = side & 1;
    rt::Object& o = *mem_[i][0];
    if (lifePct > 0) {
        maxLife_[i][0] = std::max(1.0f, maxLife_[i][0] * static_cast<float>(lifePct) / 100.0f);
        o.life() = maxLife_[i][0];
    }
    if (meterBars >= 0) o.slots[kSlotSuperBar] = static_cast<float>(std::clamp(meterBars, 0, 5)) * 100.0f;
}

void FoitDuel::fillMeter(int side) {
    rt::Object& o = *mem_[side & 1][pointIndex(side)];
    if (o.slots[kSlotSuperBar] < 500.0f) o.slots[kSlotSuperBar] = 500.0f;
}

std::array<uint32_t, 4> FoitDuel::palFx(int side) const {
    const rt::Object& o = body(side);
    std::array<uint32_t, 4> h{};
    const int slots[4] = {kSlotPalFxStatus, kSlotPalFxSelf, kSlotPalFxSelf2, kSlotPalFxHit};   // palfx::LayerId order
    for (int i = 0; i < 4; ++i) std::memcpy(&h[static_cast<size_t>(i)], &o.slots[slots[i]], sizeof(uint32_t));   // the slots hold raw hash bits
    return h;
}

FoitSuper FoitDuel::superState() const {
    FoitSuper s;
    for (const rt::Object* o : w_.objects) {
        if (!o->alive) continue;
        const float f = o->slots[kSlotSuperFlash], sh = o->slots[kSlotSuperShadows];
        if (f == 0 && sh == 0) continue;
        s.owner = sideOfObject(o);
        if (f != 0) s.flash = std::max(s.flash, std::max(1, static_cast<int>(f)));
        if (sh != 0) s.shadows = true;
    }
    return s;
}

// The layer an object is drawn on.  A held defender comes in front of its thrower only when the throw asks for it (the flag bit 128 of
// the thrower's INVINCIBLE word, or the "RenderVictimInFront" tag).
static int drawLayer(const rt::Object& o) {
    static const uint32_t hVictimInFront = palfx::nameHash("RenderVictimInFront");
    int layer = o.layer;
    const rt::Object* t = o.attacker;
    if (o.slots[kSlotThrown] != 0 && t) {
        if (t->layer >= 9 && t->layer <= 11) layer = 10;
        if (((static_cast<int>(t->slots[kSlotInvincible]) & 128) || rt::objectHasTag(*t, hVictimInFront)) && t->layer <= 7) layer = t->layer + 1;
    }
    return layer;
}

// Layers 12 and up are not places in the picture but "stuck to an object": 13, 15, 17, 19, 20, 22, 24 and 26 to the object that spawned
// it, the others to the other side of a throw (the victim for the thrower, the thrower for the victim; the spawner when there is no
// throw).  Null: not attached.
static const rt::Object* drawParent(const rt::Object& o) {
    const int l = o.layer;
    if (l < 12 || l > 27) return nullptr;
    const bool onSpawner = l == 13 || l == 15 || l == 17 || l == 19 || l == 20 || l == 22 || l == 24 || l == 26;
    if (!onSpawner) {
        const rt::Object& p = o.parent ? *o.parent : o;
        const rt::Object* other = p.target ? p.target : p.attacker;
        if (other && other != &o) return other;
    }
    return o.parent != &o ? o.parent : nullptr;
}

// The object at the bottom of the chain of "stuck to" links (attached objects that share it are one family).
static const rt::Object* drawRoot(const rt::Object* o) {
    for (int hops = 0; hops < 16; ++hops) {
        const rt::Object* p = drawParent(*o);
        if (!p) break;
        o = p;
    }
    return o;
}

// Back to front, the way the shipped game builds its draw list (0x58ff..): by layer; inside one layer the partners that are not on point
// come first (dead ones furthest back), then the point side's children flagged "special display layer" (ghost copies), then everything
// else, older objects first - so the bodies sit behind the effects that share their layer.  Attached objects (drawParent) are then put
// just behind (layers 12..19, a higher number closer to it) or just in front (20 and up, a higher number further in front) of what they
// hang on; they are not drawn while that object is not.
void FoitDuel::views(std::vector<FoitView>& out) const {
    static const uint32_t hAsPoint = palfx::nameHash("IgnoreAssistRenderingOrderRules"), hDead = palfx::nameHash("Dead");
    out.clear();
    std::vector<std::pair<int, size_t>> order;   // (layer * 4 + rank, position in `out`)
    std::vector<const rt::Object*> owner;        // the object behind out[i]
    std::vector<size_t> attached;                // positions in `out` of the objects that hang on another one
    for (const rt::Object* o : w_.objects) {
        if (!o->alive || !o->ch) continue;
        FoitView v;
        v.ch = o->ch;
        v.side = sideOfObject(o);
        v.body = o->leader == o;
        if (teams_) {
            const rt::Object* lead = o->leader ? o->leader : o;
            for (int k = 0; k < n_[v.side]; ++k)
                if (mem_[v.side][k].get() == lead) {
                    v.member = k;
                    v.point = k == pointIndex(v.side);
                    break;
                }
            if (v.body && !v.point && memberWaiting(v.side, v.member)) continue;   // a partner waiting offscreen
        }
        v.frame = (o->frame > 0 && static_cast<size_t>(o->frame) <= o->ch->frames.size()) ? o->frame - 1 : -1;
        v.x = o->x;
        v.y = o->y;
        v.faceRight = o->slots[kSlotFacing] == 1.0f;
        v.xscale = o->slots[kSlotXScale];
        v.yscale = o->slots[kSlotYScale];
        v.alpha = o->slots[kSlotAlpha];
        v.superLit = o->slots[kSlotSuperFlash] != 0 || o->slots[kSlotSuperShadows] != 0;
        v.skipped = o->slots[kSlotSkipped] != 0;
        if (v.skipped) v.frame = -1;   // not drawn this tick
        std::memcpy(&v.fx32, &o->slots[kSlotFx32], sizeof v.fx32);   // the slot holds raw hash bits
        v.fx32Frame = std::max(0, static_cast<int>(o->slots[kSlotFx32Frame]));
        v.fx32Glow = o->slots[kSlotFx32Blend] != 0;
        v.rotation = o->slots[kSlotArtRotation];
        v.layer = drawLayer(*o);
        int rank = 3;
        const rt::Object* lead = o->leader ? o->leader : o;
        if (teams_ && lead->slots[kSlotPlayerNum] != 0 && lead->slots[kSlotIsPoint] <= 0 && !rt::objectHasTag(*o, hAsPoint)) {
            rank = rt::objectHasTag(*o, hDead) ? 0 : 1;
            if (v.body && !o->target && (v.layer == 6 || v.layer == 4)) v.layer -= 2;   // a partner stands behind the point pair
        } else if (!v.body && (static_cast<int>(o->slots[kSlotInteract]) & 0x20000)) {   // SpecialCaseDisplayLayer
            rank = 2;
        }
        if (drawParent(*o))
            attached.push_back(out.size());
        else
            order.emplace_back(v.layer * 4 + rank, out.size());
        owner.push_back(o);
        out.push_back(v);
    }
    std::stable_sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<size_t> seq;   // positions in `out`, back to front
    seq.reserve(out.size());
    for (const auto& k : order) seq.push_back(k.second);

    const auto placedAt = [&](const rt::Object* o) -> int {
        for (size_t i = 0; i < seq.size(); ++i)
            if (owner[seq[i]] == o) return static_cast<int>(i);
        return -1;
    };
    const auto shows = [&](const rt::Object* o) { return o->slots[kSlotSkipped] == 0 && o->slots[kSlotXScale] != 0 && o->slots[kSlotYScale] != 0; };
    // puts attached object `o` (and first whatever it hangs on) into `seq`; returns where, or -1 = it is not drawn
    const auto place = [&](const auto& self, const rt::Object* o, int depth) -> int {
        int at = placedAt(o);
        if (at >= 0) return at;
        const rt::Object* p = drawParent(*o);
        if (!p || depth > 16 || !shows(p)) return -1;
        const int ip = self(self, p, depth + 1);
        if (ip < 0) return -1;
        const rt::Object* root = drawRoot(o);
        const auto family = [&](int i) { return owner[seq[static_cast<size_t>(i)]]->layer >= 12 && drawRoot(owner[seq[static_cast<size_t>(i)]]) == root; };
        if (o->layer < 20) {   // behind what it hangs on
            at = ip;
            while (at > 0 && family(at - 1) && owner[seq[static_cast<size_t>(at - 1)]]->layer > o->layer) --at;
        } else {               // in front of it
            at = ip + 1;
            while (at < static_cast<int>(seq.size()) && family(at) && owner[seq[static_cast<size_t>(at)]]->layer < o->layer) ++at;
        }
        for (size_t i = 0; i < out.size(); ++i)
            if (owner[i] == o) {
                seq.insert(seq.begin() + at, i);
                return at;
            }
        return -1;   // not part of the picture (a waiting partner)
    };
    for (size_t k = attached.size(); k-- > 0;) place(place, owner[attached[k]], 0);   // newest first, like the game

    std::vector<FoitView> sorted;
    sorted.reserve(seq.size());
    for (const size_t i : seq) sorted.push_back(out[i]);
    out = std::move(sorted);
}

bool FoitDuel::memberWaiting(int side, int idx) const {
    const rt::Object& o = *mem_[side & 1][idx];
    if (o.slots[kSlotIsPoint] != 0) return false;
    if (!o.def || o.state < 0 || static_cast<size_t>(o.state) >= o.def->states.size()) return false;
    return o.def->states[static_cast<size_t>(o.state)].name.compare(0, 10, "Offscreen_") == 0;
}

bool FoitDuel::memberCanAssist(int side, int idx) const {
    const rt::Object& o = *mem_[side & 1][idx];
    return o.slots[kSlotAssistOk] != 0;
}

int FoitDuel::memberTeamPos(int side, int idx) const {
    return static_cast<int>(mem_[side & 1][idx]->slots[kSlotTeamPos]);
}

void FoitDuel::lookahead(int side, std::vector<uint16_t>& out, int maxFrames, int member) const {
    out.clear();
    const rt::Object& o = (member >= 0 && member < n_[side & 1]) ? *mem_[side & 1][member] : body(side);
    int state = o.state;
    int node = o.nodeIdx;
    for (int hops = 0; hops < 3 && static_cast<int>(out.size()) < maxFrames; ++hops) {
        if (state < 0 || state >= static_cast<int>(o.def->states.size())) break;
        const foit::State& st = o.def->states[static_cast<size_t>(state)];
        for (size_t n = static_cast<size_t>(std::max(0, node)); n < st.hdr.nodes.size() && static_cast<int>(out.size()) < maxFrames; ++n) {
            const uint16_t f = st.hdr.nodes[n].refs[1];
            if (f != 0 && (out.empty() || out.back() != f - 1)) out.push_back(static_cast<uint16_t>(f - 1));
        }
        state = st.next;
        node = 0;
    }
}

// ---- GGPO callbacks ------------------------------------------------------------------------------------------------------
namespace {

void cbSave(const MatchState& s, std::vector<uint8_t>& buf, void* user) {
    auto* d = static_cast<FoitDuel*>(user);
    const std::vector<uint8_t> st = saveState(s);
    std::vector<uint8_t> world;
    d->save(world);
    buf.clear();
    put(buf, static_cast<uint32_t>(st.size()));
    buf.insert(buf.end(), st.begin(), st.end());
    buf.insert(buf.end(), world.begin(), world.end());
}

bool cbLoad(MatchState& s, const std::vector<uint8_t>& buf, void* user) {
    auto* d = static_cast<FoitDuel*>(user);
    const uint8_t* p = buf.data();
    const uint8_t* end = p + buf.size();
    uint32_t n = 0;
    if (!get(p, end, &n) || static_cast<size_t>(end - p) < n) return false;
    const std::vector<uint8_t> st(p, p + n);
    p += n;
    if (!loadState(s, st)) return false;
    return d->load(p, static_cast<size_t>(end - p));
}

void cbAdvance(MatchState& s, uint16_t p1, uint16_t p2, void* user) {
    auto* d = static_cast<FoitDuel*>(user);
    d->step(p1, p2);
    ++s.frame;
    d->project(s);
}

void cbLog(const MatchState&, const char*, void*) {}

}  // namespace

Callbacks foitDuelCallbacks(FoitDuel* d) {
    Callbacks cb{};
    cb.save = cbSave;
    cb.load = cbLoad;
    cb.advance = cbAdvance;
    cb.logState = cbLog;
    cb.user = d;
    return cb;
}

}  // namespace fight
}  // namespace zengine
