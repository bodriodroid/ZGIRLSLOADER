// fight_script.h - the fight scripts of the game's story / arcade data (core/arcade/story/*Fight*.ini), read into teams.
//
//   Player 1                         optional: without it the player's own character fights (a story's hero)
//   Fighter Marie                    one line per team member, point character first
//   Color 1                          palette of that member
//   Assist Marie_sHP                 the state the member performs when called as an assist
//   StartingHealthByPercent .5       life that member starts with (1 = full; "150/100" = 1.5, more than full) - applies to the Fighter written before it
//   StartingSuper 2                  meter bars that member starts with
//   Player 2
//   Fighter Double
//   World HilgardCastle / UseAI 1 / LuaFile AI/ArcadeMode/Random.lua / NumRounds 1
//
// A line that appears before any "Player N" belongs to Player 2 (the older scripts have only the opponent).
#pragma once
#include <string>
#include <vector>

namespace zengine {

struct FightMember {
    std::string name;      // "Peacock", "BossMarie"
    int color = 1;         // palette number as written
    std::string assist;    // the assist state ("Peacock_ImpendingDoom_AssistM"), "" = the engine's default
    float life = 1.0f;     // StartingHealthByPercent: 1 = full, above 1 = a tougher fighter (Survival boss)
    int meterBars = 0;     // StartingSuper
};

struct FightTeams {
    static constexpr int kMaxTeam = 3;
    std::vector<FightMember> team[2];   // [0] = Player 1, [1] = Player 2; empty = not written in the script
    // StartingHealthByPercent / StartingMeter written before any Fighter of that side (the random-team scripts of Survival): for the whole side
    float sideLife[2] = {1.0f, 1.0f};
    int sideMeter[2] = {0, 0};
    std::string world;                  // stages.ini id as written
    std::string luaFile;                // the AI script
    int rounds = 1;
    bool ai = true;
    std::string music;                  // "Music <name>" when the script names one
};

// Parses the text of a fight script.  Unknown lines are ignored, '#' starts a comment, a side keeps at most kMaxTeam members.
FightTeams parseFightTeams(const std::string& text);

}  // namespace zengine
