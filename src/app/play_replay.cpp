// play_replay.cpp - Replays: record the pads of every match, save it when it ends, play it back through the same engine.
//
// The fight engine is deterministic, so a replay is the match's set-up (both teams, colours, stage, rules) and what both pads held on every tick
// (core/replay.h, core/replay_store.h).  The exe keeps /Replays/round_%04d.rnd + .ini the same way and opens them from Extras (ACT_LOAD_REPLAY).
//
// What is recorded: matches against a person or the CPU, and story fights.  Not recorded: Training and lessons (their rules change the fight
// from outside the pads), the Arcade / Survival ladders (an 18 fight run would push everything else out of the folder) and replays themselves.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string>

#include "app_paths.h"
#include "app_version.h"
#include "play.h"
#include "replay_store.h"
#include "zloc.h"

namespace zengine {
namespace play {

namespace {
constexpr float kCanvas = 0.5f;   // 1280x720 canvas -> 640x360 logical

std::string mmss(int secs) {
    char b[24];
    std::snprintf(b, sizeof b, "%d:%02d", secs / 60, secs % 60);
    return b;
}

std::string stamp() {
    const std::time_t t = std::time(nullptr);
    char b[32] = {};
    if (const std::tm* lt = std::localtime(&t)) std::strftime(b, sizeof b, "%Y-%m-%d %H:%M", lt);
    return b;
}
}  // namespace

std::string PlayScreen::replaysDir() {
    const std::string& d = apppaths::prefDir();
    return d.empty() ? std::string() : d + "Replays";
}

// The fight was just built (buildFoit).  Playback: back to the first tick.  Otherwise: start a recording when this kind of match is recorded.
void PlayScreen::replayBegin(const fight::FoitDuelConfig& c) {
    recording_ = false;
    if (replay_) {
        playPos_ = 0;
        replayVerdict_ = 0;
        if (playHead_.dizzy != dizzySum_)
            std::printf("[replay] the stun table is not the one this match was recorded with: it may not play out the same\n");
        return;
    }
    if (training_ || lessonMode_ || arcadeMode_ || superDemo_ || std::getenv("ZDROID_NO_REPLAYS") || replaysDir().empty()) return;
    replay::Header h;
    h.loader = std::string(kAppName) + " " + kAppVersion;
    h.stamp = stamp();
    h.stage = stageIdx_ >= 0 && stageIdx_ < static_cast<int>(levels_.size()) ? levels_[static_cast<size_t>(stageIdx_)].name : stageAsked_;
    h.roundsToWin = c.roundsToWin;
    h.timeLimitSec = std::max(0, c.roundSeconds);
    h.intro = c.readyTicks > 0;
    h.readyTicks = c.readyTicks;
    h.entrances = c.introPoses;
    h.introGoTicks = c.introGoTicks;
    h.introSeed = c.introSeed;
    h.preRoll = c.preRollTicks;
    h.dizzy = dizzySum_;
    for (int sd = 0; sd < 2; ++sd) {
        replay::Team& t = h.side[sd];
        t.n = std::clamp(teamN_[sd], 1, 3);
        t.meterBars = startMeter_[sd];
        for (int k = 0; k < t.n; ++k) {
            const int pk = k == 0 ? pick_[sd] : matePick_[sd * 2 + k - 1];
            if (pk < 0 || pk >= static_cast<int>(roster_.size())) return;   // a fighter the roster cannot name: not recorded
            t.fighter[k] = roster_[static_cast<size_t>(pk)].name;
            const std::string& pal = k == 0 ? palPath_[sd] : matePalPath_[sd * 2 + k - 1];
            const int idx = palIdxUsed_[mateSlot(sd, k)];
            t.palette[k] = idx < 0 ? pal : idx > 0 ? "#" + std::to_string(idx) : std::string();
            if (k < static_cast<int>(assistName_[sd].size())) t.assist[k] = assistName_[sd][static_cast<size_t>(k)];
            t.life[k] = startLife_[sd][k];
        }
    }
    recHead_ = h;
    recFrames_.clear();
    recFrames_.reserve(60 * 120);
    recording_ = true;
}

// Every tick, right before the engine steps: write the pads down, or replace them with the file's.
void PlayScreen::replayTick(uint16_t& p1, uint16_t& p2) {
    if (!foit_ || !foitMode_) return;
    if (replay_) {
        if (playPos_ < playFrames_.size()) {
            p1 = playFrames_[playPos_].p1;
            p2 = playFrames_[playPos_].p2;
        } else {
            p1 = p2 = 0;
        }
        ++playPos_;
        // the file ran out and the engine did not reach the end of the match (another build / other data): stop waiting for it
        if (playPos_ == playFrames_.size() + 900 && phase_ != Phase::MatchEnd) {
            replayVerdict_ = 2;
            std::printf("[replay] the recording ended but the match did not: it does not play out the way it was recorded\n");
            showToast(zloc::tr("This replay does not play back the way it was recorded", "Este replay no se reproduce como se grabó"));
            phase_ = Phase::MatchEnd;
            openOverlay(Overlay::End);
        }
        return;
    }
    if (recording_) recFrames_.push_back({p1, p2});
}

// The match is over: save the recording / compare the playback with what was recorded.
void PlayScreen::replayOver() {
    if (replay_) {
        const uint64_t now = foit_ ? foit_->hash() : 0;
        replayVerdict_ = playHead_.endHash == 0 || now == playHead_.endHash ? 1 : 2;
        std::printf("[replay] playback finished at tick %zu of %zu: %s\n", playPos_, playFrames_.size(),
                    replayVerdict_ == 1 ? "the engine ended on the recorded state" : "the engine ended on a DIFFERENT state");
        if (replayVerdict_ == 2) showToast(zloc::tr("This replay does not play back the way it was recorded", "Este replay no se reproduce como se grabó"));
        return;
    }
    if (!recording_) return;
    recording_ = false;
    if (recFrames_.size() < 120) return;   // a match that never began
    recHead_.winner = lastWinner_ == 0 || lastWinner_ == 1 ? lastWinner_ : -1;
    recHead_.endHash = foit_ ? foit_->hash() : 0;
    const int n = replay::save(replaysDir(), recHead_, recFrames_);
    if (n >= 0) std::printf("[replay] saved %s (%zu ticks)\n", replay::baseName(n).c_str(), recFrames_.size());
    else std::printf("[replay] could not save the replay into '%s'\n", replaysDir().c_str());
    recFrames_.clear();
}

// Plays a saved match: the set-up goes in like a match that was just started, and the pads come from the file.
bool PlayScreen::enterReplay(SDL_Renderer* r, const replay::Header& head, std::vector<replay::Frame> frames) {
    if (r) ren_ = r;
    for (const auto& side : head.side)
        if (side.n < 1 || side.n > 3) return false;
    int pick[2][3];
    for (int sd = 0; sd < 2; ++sd)
        for (int k = 0; k < head.side[sd].n; ++k) {
            pick[sd][k] = findFighter(head.side[sd].fighter[k]);
            if (pick[sd][k] < 0) {
                std::printf("[replay] fighter '%s' is not in the mounted data\n", head.side[sd].fighter[k].c_str());
                return false;
            }
        }
    playHead_ = head;
    playFrames_ = std::move(frames);
    playPos_ = 0;
    replayVerdict_ = 0;
    replay_ = true;
    recording_ = false;
    leftReplay_ = false;
    storyMode_ = false;
    arcadeMode_ = false;
    arcadeCredits_ = false;
    storyOutcome_ = StoryOutcome::None;
    exitToMenu_ = false;
    lastWinner_ = -1;
    training_ = false;
    lessonMode_ = false;
    cpu_[0] = cpu_[1] = false;
    roundsToWin_ = std::clamp(head.roundsToWin, 1, 9);
    timeLimitSec_ = std::max(0, head.timeLimitSec);
    for (int& f : palIdxForce_) f = -1;
    for (int sd = 0; sd < 2; ++sd) {
        const replay::Team& t = head.side[sd];
        teamN_[sd] = std::clamp(t.n, 1, 3);
        teamGiven_[sd] = false;
        teamReq_[sd] = TeamSetup{};
        assistName_[sd].clear();
        startMeter_[sd] = std::clamp(t.meterBars, 0, 5);
        for (int k = 0; k < 3; ++k) startLife_[sd][k] = 1.0f;
        for (int k = 0; k < 2; ++k) {
            matePick_[sd * 2 + k] = -1;
            matePalPath_[sd * 2 + k].clear();
        }
        palPath_[sd].clear();
        for (int k = 0; k < teamN_[sd]; ++k) {
            const std::string& pal = t.palette[k];
            const bool idx = !pal.empty() && pal[0] == '#';
            if (k == 0) {
                pick_[sd] = pick[sd][0];
                if (!idx) palPath_[sd] = pal;
            } else {
                matePick_[sd * 2 + k - 1] = pick[sd][k];
                if (!idx) matePalPath_[sd * 2 + k - 1] = pal;
            }
            if (idx) palIdxForce_[mateSlot(sd, k)] = std::max(0, std::atoi(pal.c_str() + 1));
            assistName_[sd].push_back(t.assist[k]);
            startLife_[sd][k] = std::clamp(t.life[k], 0.01f, 4.0f);
        }
    }
    stageAsked_ = head.stage;
    stageUnresolved_ = false;
    if (!head.stage.empty()) {   // "" = the match was recorded with no .lvl in the data (a generated test stage)
        const int li = levelIndexFor(head.stage);
        stageUnresolved_ = li < 0;
        if (li >= 0) stageIdx_ = li;
        else if (!levels_.empty()) stageIdx_ = randomLevelIndex();
    }
    startMatch();
    return true;
}

// "REPLAY  0:32 / 1:32" under the round clock, like the Arcade tag.
void PlayScreen::drawReplayTag(Ui& ui, SDL_Renderer* r) {
    (void)ui;
    hudInit(r);
    const GbsFont* f = hudOk_ ? hud_.fontNamed("Dialogue Text") : nullptr;
    if (!f) return;
    const std::string t = std::string("REPLAY  ") + mmss(static_cast<int>(playPos_ / 60)) + " / " +
                          mmss(static_cast<int>(playHead_.ticks / 60)) + (replayVerdict_ == 2 ? "  ?" : "");
    hud_.setViewport(0, 0, kCanvas);
    const float sc = 0.5f, w = hud_.textWidth(*f, t, sc), x = 640.0f - w / 2, y = 122.0f;
    hud_.drawLine(*f, t, x + 1.5f, y + 1.5f, Col{0, 0, 0, 255}, sc, 0.8f);
    hud_.drawLine(*f, t, x, y, Col{150, 200, 255, 255}, sc);
}

}  // namespace play
}  // namespace zengine
