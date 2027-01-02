// foit_duel.h - the data-driven fight (foit_rt.h) plugged into the GGPO-shaped match layer (fight.h) and the renderer.
//
// foit_rt runs a character exactly as its own <char>.foit scripts say; fight.h / duel.h are the match structure the app was
// built around (MatchState snapshots, LocalSession / SyncTestSession / a future GGPO backend, HUD, AI, touch pad).  FoitDuel is the
// adapter between them:
//
//   input      the 14 button bits of fight.h -> one rt::Sample per fighter (direction + LP MP HP LK MK HK), macros expanded
//   sim        one 1/60 s tick = rt::tickAll: states, nodes, hit boxes, push, round flow (rt::Match) - all of it inside the world
//   snapshots  save / load = the whole rt::World (plus the previous input sample) - rollback restores the real fight, not a copy
//   checksum   the 32-bit fold of the world hash rides in MatchState::rng, so MatchState::checksum() (what GGPO compares between
//              peers, what SyncTestSession replays) covers the real state, not only the few numbers the HUD reads
//   projection health / meter / combo / round clock / round-over flag are copied into MatchState for the HUD and the AI
//   render     views(): what every object (the two bodies and the children they spawned) shows this tick
//
// The round flow lives in the world too (intro poses -> round card -> fight -> KO -> poses -> next round -> match over), so a peer
// that rolls back also rolls the round flow back; the app only reads `phase()` to decide which banner to show.
//
// Not part of the snapshot: the characters (immutable, shared), the configuration, `events()`.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "fight.h"
#include "foit.h"
#include "foit_rt.h"

namespace zengine {
namespace fight {

namespace rt = ::zengine::foit::rt;

struct FoitDuelConfig {
    std::shared_ptr<const foit::Character> ch[2];
    float startX[2] = {-220.0f, 220.0f};   // stage units; fighter 0 starts facing right, fighter 1 facing left
    float stageHalf = 1700.0f;             // the walls: the fighters stay within [-stageHalf, +stageHalf]
    int roundSeconds = 99;                 // <= 0: no clock
    int roundsToWin = 2;
    bool training = false;                 // no clock, nobody dies
    bool introPoses = true;                // the first round opens with the fighters' entrance poses
    int readyTicks = 0;                    // hold between the poses and the fight (the "Take N" card)
    int endHold = 0;                       // minimum length of a round end (the K.O. banner)
    int preRollTicks = foit::rt::kPreRollTicks;   // silent ticks before a round opens (0: a recording made without them)
    bool tieBreak = true;                  // both sides reaching the target together plays a deciding extra round (assumed rule)
    bool skipIntroOnButton = true;         // an attack button pressed during the entrance cuts it short
    int charId[2] = {-1, -1};              // roster id (engine op 50), -1 = unknown
    int palette[2] = {0, 0};
    std::string dizzyText;                 // contents of the player's own characters/_dizzy_values.ini (read at runtime, never shipped)
    // Teams: the 2nd and 3rd member of each side (null = none).  `ch[side]` is member 0, the one that starts on point; with any mate
    // present the world runs in team mode (rt::World::teams): the members of a side share its pad, the partners wait offscreen and the
    // .foit scripts do the tagging / assist calls themselves.
    std::shared_ptr<const foit::Character> mate[2][2];
    int mateCharId[2][2] = {{-1, -1}, {-1, -1}};
    int matePalette[2][2] = {{0, 0}, {0, 0}};
    // the move every member does when it is called in as an assist (a move list name such as `Annie_CrescentCut_AssistL`; empty = the
    // character's first assist move); index 0 is the point character, 1 / 2 the partners
    std::string assist[2][3];
    float startLife[2][3] = {{1, 1, 1}, {1, 1, 1}};   // fraction of full life each member starts the match with (story fights: StartingHealthByPercent; up to 4 = tougher than normal)
    int startMeterBars[2] = {0, 0};                    // super bars each side starts with
    uint32_t introSeed = 0;   // chosen by the match host, recorded for playback. Zero keeps the legacy script stream.
    int introGoTicks = rt::kIntroGoTicks;
};

// What one object shows on this tick.
struct FoitView {
    const foit::Character* ch = nullptr;
    int side = 0;          // 0 / 1: the fighter that owns it
    int member = 0;        // which member of the team owns it (the character order the match was set up with, 0 = the first)
    bool point = true;     // the owner is the point character (always true without teams)
    bool body = false;     // the fighter's own body (false: a spawned child - projectile, effect, assist ...)
    int frame = -1;        // index into ch->frames; -1 = nothing to draw
    float x = 0, y = 0;    // stage units, y up (0 = floor)
    bool faceRight = true;
    float xscale = 1, yscale = 1;   // multipliers of the art (0 = invisible)
    float alpha = 1;                // 0..1
    bool superLit = false;          // raised SUPERFLASH / SUPERSHADOWS itself: stays bright while the rest of the picture goes dark
    int layer = 4;                  // drawing layer (higher is in front); views() already returns the objects in drawing order
    // FX32: the object shows frame `fx32Frame` of the effect sheet sprites/<name>.spr.msb whose name hashes to `fx32` (0 = none),
    // not its .art frame (which is an empty placeholder).  Placed with the frame's hot spot on the object.
    uint32_t fx32 = 0;
    int fx32Frame = 0;
    bool fx32Glow = true;           // FX32BLEND: the picture's colour is added in full (glow) instead of weighted by its alpha
    float rotation = 0;             // ARTROTATION in degrees, counter-clockwise (y up)
    bool skipped = false;           // SKIPPED: not drawn this tick
};

// What the picture has to do for a super move (presentation only; read by the Play screen, never by the simulation).
struct FoitSuper {
    int flash = 0;         // SUPERFLASH of the owner: 0 = off, else the 1-based flash look
    bool shadows = false;  // SUPERSHADOWS of the owner: the stage is dark around it
    int owner = -1;        // side (0 / 1) whose object raised either flag, -1 when none did
};

class FoitDuel {
public:
    bool init(const FoitDuelConfig& cfg);
    bool valid() const { return ready_; }
    const FoitDuelConfig& config() const { return cfg_; }

    // ---- one tick (GGPO "advance_frame"): both fighters' raw buttons (fight.h bits).
    void step(uint16_t in0, uint16_t in1);

    // ---- lesson hooks (lua_host.h / lesson.h): not part of a networked match, never saved or hashed.
    // `preStep` runs at the start of every step with both raw pads, which it may replace (the lesson's script types for the dummy, the
    // player's pad is cut while an explanation is up).  `setRules` is what the script asked for: tags a side may not use, blocking off.
    using PreStep = std::function<void(uint16_t& in0, uint16_t& in1)>;
    void setPreStep(PreStep f) { preStep_ = std::move(f); }
    void setDamageGate(int side, const rt::World::DamageGate& g) { rules_[side & 1].gate = g; }
    void setRules(int side, const std::vector<uint32_t>& forbidden, bool noBlock) {
        rules_[side & 1].forbidden = forbidden;
        rules_[side & 1].noBlock = noBlock;
    }

    // ---- snapshots (GGPO save / load): the whole world plus the input edge state.
    void save(std::vector<uint8_t>& out) const;
    bool load(const uint8_t* data, size_t size);
    uint64_t hash() const;

    // ---- views for the HUD / AI: fills the Fighter numbers the app reads and the round clock.
    void project(MatchState& s) const;

    // ---- round flow
    const rt::Match& match() const { return w_.match; }
    rt::Match::Phase phase() const { return static_cast<rt::Match::Phase>(w_.match.phase); }
    int round() const { return w_.match.round; }
    int wins(int side) const { return w_.match.wins[side & 1]; }
    int roundWinner() const { return w_.match.winner; }       // winner of the round that ended (-1 draw / still going)
    int roundReason() const { return w_.match.reason; }       // 1 KO, 2 time over, 3 double KO
    int matchWinner() const { return w_.match.matchWinner; }  // when phase() == Over (-1 draw)
    bool fighting() const { return phase() == rt::Match::Fight; }
    // The match is over once the last round has ended (phase() == Over).
    bool over() const { return phase() == rt::Match::Over; }

    // ---- teams (a duel is two teams of one)
    static constexpr int kMaxTeam = 3;
    bool teams() const { return teams_; }
    int teamSize(int side) const { return n_[side & 1]; }
    const rt::Object& member(int side, int idx) const { return *mem_[side & 1][idx]; }
    int pointIndex(int side) const;                     // the member that is on screen (the one the pad drives)
    float memberLife(int side, int idx) const;          // 0..1 of that member's own full life
    float memberRedLife(int side, int idx) const;       // recoverable (red) life, same scale
    // The stun (dizzy) gauge.  TOTALSTUN (slot 38) is what the character scripts add the hit's STUNDAMAGE to; it goes negative once the
    // fighter has been dizzied.  The gauge is full at the value the character's own definition gives that slot (240 for the whole shipped
    // cast: the scripts compare against it), and the HUD shows |stun| / that.  Nothing accumulates without the player's _dizzy_values.ini
    // (FoitDuelConfig::dizzyText): the engine hands out no stun for a hit strength the table has no number for.
    float memberStun(int side, int idx) const;          // signed TOTALSTUN
    float memberStunMax(int side, int idx) const;       // the gauge's full value (> 0)
    int memberCharId(int side, int idx) const { return mem_[side & 1][idx]->charId; }

    // ---- rendering
    const rt::World& world() const { return w_; }
    const rt::Object& body(int side) const { return *mem_[side & 1][pointIndex(side)]; }   // the point character
    // Writable views for the lesson scripts (lua_host.h): a script reads and writes the object's slots like the shipped engine's did.
    // Not for the simulation of a networked match: anything written here has to be written by every peer on the same tick.
    rt::World& worldMut() { return w_; }
    rt::Object& bodyMut(int side) { return *mem_[side & 1][pointIndex(side)]; }
    // Life of a fighter as a fraction of its full life (0..1).
    float lifeFraction(int side) const;
    // True while the fighter's own super flash (SUPERFLASH) is running: the clock stops and the HUD plays its filmstrip.
    bool superFlash(int side) const;
    // The super in progress, if any: which side owns it and whether the flash / the dark stage are on.  Scans every object, so a
    // helper that raises the flag counts for its fighter.
    FoitSuper superState() const;
    // What a fighter's own body keeps in its four PALFX values (status, self, self2, hit): 32-bit hashes of effect names from the
    // palette-effects table (0 = none).  Presentation only (palfx.h).
    std::array<uint32_t, 4> palFx(int side) const;
    // A challenge's start-of-match set-up: the fighter's full life as a percentage of the usual (<= 0 = leave it), the bars of super meter it
    // starts with (< 0 = leave it; 0..5).  Call before the first tick; like fillMeter it changes the simulation.
    void setStart(int side, int lifePct, int meterBars);
    // Tops up a fighter's super bar.  A capture / test aid (changes the simulation: never use it in a networked match).
    void fillMeter(int side);
    // Everything on screen, the two bodies first.  Fills `out` (cleared first).
    void views(std::vector<FoitView>& out) const;
    // Frame indexes the fighter will want soon (rest of its current state, then the state after it): for the texture prefetch.
    // `member` < 0 = the point character, else that team member (a partner that is coming in or doing its assist).
    void lookahead(int side, std::vector<uint16_t>& out, int maxFrames, int member = -1) const;
    // True while a team member waits offscreen for a call (nothing of it is drawn).
    bool memberWaiting(int side, int idx) const;
    // The slot of the member's assist light: true when the partner can be called now (CALLED / ASSISTOK of the script).
    bool memberCanAssist(int side, int idx) const;
    int memberTeamPos(int side, int idx) const;         // 0 = the point, 1 / 2 = the member the first / second tag button (and assist button) calls
    // Presentation events raised by the last step (hit sparks, node effects, phase changes); replaced by every step.
    const std::vector<rt::Event>& events() const { return events_; }
    // For the sound banks: which fighter (side 0 / 1, team member) a node event belongs to, and whether a condition of its bank holds
    // for the object that raised it (the fighter itself when that object is already gone).  `extra` = slots the engine fills only for
    // such a condition (slot number, raw bits: a name's hash), set while it is tested and put back afterwards.  Read only.
    bool eventOwner(const rt::Event& e, int& side, int& member) const;
    bool eventHolds(const rt::Event& e, const foit::Chain& c, const std::vector<std::pair<int, uint32_t>>& extra = {});
    // Hits the last step connected / blocked (for the hit flash / shake the HUD does).
    int lastHits() const { return lastHits_; }

    // ---- input conversion (public for the tests): fight.h bits -> direction (rt::Dir) and the six attack buttons (bit 0..5)
    static void splitInput(uint16_t buttons, int* dir, uint32_t* mask);

private:
    FoitDuelConfig cfg_;
    rt::World w_;
    std::unique_ptr<rt::Object> mem_[2][kMaxTeam];   // the team members; [side][0] is the one that starts on point
    int n_[2] = {1, 1};
    bool teams_ = false;
    rt::Sample prev_[2];     // last sample each fighter was fed (edge state of the pad)
    uint16_t rawPrev_[2] = {0, 0};   // last raw buttons (for the "press during the entrance" edge)
    float maxLife_[2][kMaxTeam] = {{rt::kStartHealth, rt::kStartHealth, rt::kStartHealth}, {rt::kStartHealth, rt::kStartHealth, rt::kStartHealth}};
    int sideOfObject(const rt::Object* o) const;
    PreStep preStep_;
    struct LessonRules {
        std::vector<uint32_t> forbidden;
        rt::World::DamageGate gate;
        bool noBlock = false;
    } rules_[2];
    std::vector<rt::Event> events_;
    int lastHits_ = 0;
    bool ready_ = false;
};

// GGPO callbacks over a FoitDuel (`user` = the FoitDuel, which must outlive the session).
Callbacks foitDuelCallbacks(FoitDuel* d);

}  // namespace fight
}  // namespace zengine
