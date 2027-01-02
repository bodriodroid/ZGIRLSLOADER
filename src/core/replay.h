// replay.h - Local replays: a match is the set-up it started from plus the two pads' input on every tick.
//
// The fight engine is deterministic (fixed-point positions, a caller-owned random seed, no wall clock: foit_rt.h), so a replay does not store the
// fight, only what fed it.  What the exe does (read from SkullGirls.exe, see docs/es/EXE_RENDER_NOTAS.md): it keeps /Replays/round_%04d.rnd next
// to a /Replays/round_%04d.ini (Version, Player, Fighter, P1Name, P2Name ...) and asks "Load Which Replay?" from ACT_LOAD_REPLAY in Extras.
// The names are the same here; the contents are this loader's own (the exe's files are not read or written).
//
//   round_0007.ini   the set-up, text: stage, rules, both teams (fighters, colour files, assists, starting life / meter), the result and the
//                    engine's hash at the last tick (a playback checks itself against it)
//   round_0007.rnd   binary: "ZGRP", version, tick count, then runs of (p1 pad, p2 pad, run length), then a 32-bit sum of the payload
//
// No SDL and no game files in here, so it can be unit tested.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace zengine {
namespace replay {

constexpr int kVersion = 1;

// One side of the match.
struct Team {
    int n = 1;                          // fighters on the side (1..3); [0] starts on point
    std::string fighter[3];             // roster names
    std::string palette[3];             // colour file of each ("" = the default colour)
    std::string assist[3];              // the move each is called in with ("" = the character's first)
    float life[3] = {1.0f, 1.0f, 1.0f}; // life each starts with, as a fraction of full (Survival / story fights: not always 1)
    int meterBars = 0;                  // super bars the side starts with
};

struct Header {
    int version = kVersion;
    std::string loader;                 // the build that recorded it ("ZGirlsLoader 0.1.0.0-Dev")
    std::string stamp;                  // when ("2026-12-19 14:03")
    std::string stage;                  // the level's name
    int roundsToWin = 2;
    int timeLimitSec = 99;              // 0 = no clock
    bool intro = true;                  // the round card ("Ladies & Gentlemen" / "Take N") and the round start
    int readyTicks = 85;                // how long that card held the fighters (files before 0.0.1.0 have no line: 85)
    bool entrances = true;              // the fighters' entrance poses
    int preRoll = 0;                    // silent ticks run before each round (files before 0.0.1.0 have no line: none)
    Team side[2];
    uint32_t ticks = 0;                 // length of the input
    int winner = -1;                    // 0 / 1, -1 = a draw or not decided
    uint64_t endHash = 0;               // FoitDuel::hash() after the last tick (0 = not recorded)
    uint32_t introSeed = 0;             // zero on recordings made before randomised entrances
    uint32_t dizzy = 0;                 // sum of the stun table file the match used (0 = none): another table plays another match
    int introGoTicks = 90;              // legacy recordings used a fixed 90-tick hold
};

// What both pads held on one tick (fight::kLeft ... bit masks).
struct Frame {
    uint16_t p1 = 0, p2 = 0;
    bool operator==(const Frame& o) const { return p1 == o.p1 && p2 == o.p2; }
};

// ---- text part
std::string writeIni(const Header& h);
bool readIni(const std::string& text, Header& out);   // false = not a replay set-up (no version line / a side without its fighter / a newer version)

// ---- input part
std::vector<uint8_t> packInputs(const std::vector<Frame>& frames);
bool unpackInputs(const std::vector<uint8_t>& bytes, std::vector<Frame>& out);   // false = wrong magic, truncated or the sum does not match

// ---- names in the Replays folder
std::string baseName(int number);                // "round_0007"
int numberOf(const std::string& fileName);       // "round_0007.rnd" / "round_0007.ini" / "round_0007" -> 7, -1 = not a replay name
int nextNumber(const std::vector<int>& taken);   // one past the highest (1 when empty)
// The numbers to delete so that at most `keep` remain: the lowest ones.
std::vector<int> toPrune(std::vector<int> taken, int keep);

// 32-bit sum used for the input part and for the stun table.
uint32_t sum32(const void* data, size_t n);

// Short line for the list: "Annie vs Marie - Falling_Wreckage - 1:32 - P1 wins".
std::string describe(const Header& h);

}  // namespace replay
}  // namespace zengine
