// survival.h - Survival Mode: the run the game's own data describes.
//
//   arcade/random/survival.ini        "File: SurvivalMain.stm"  (the timeline; survivalclose.ini names SurvivalEnd.stm, the closing scene)
//   arcade/random/SurvivalMain.stm    17 "Fight" nodes with TimelinePos 1, 20, 30 ... 170 (randomSurv.ini: a random fighter on a random
//                                     stage, one round, the AI) plus the red boss at 100 (randomSurvBoss.ini: StartingHealthByPercent 150/100,
//                                     StartingMeter 5) and the last fight at 180 (vsBossArcade.ini: BossMarie on Falling Wreckage)
//
// What the exe does with it (read from SkullGirls.exe, see docs/es/EXE_RENDER_NOTAS.md):
//   * the fighters of the player's side start every fight with the life they ended the one before with (match mode 4: a table of per-member
//     life fractions, -1 = full), and the opponent's StartingHealthByPercent / StartingMeter are applied from the same table;
//   * the opponents at TimelinePos 100 and 180 get a colour effect, "Survival_Boss_Red" and "Survival_Boss_Gold".
// What is this loader's own choice (the exe's Lua AI cannot be run here): the opponents are dealt like the Arcade ladder (no repeats until the
// roster is used up), the AI level climbs with the run, and a lost fight ends the run (one life).
//
// No SDL and no game files in here: the caller passes a reader for the data, so it can be unit tested.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "arcade.h"

namespace zengine {
namespace survival {

constexpr int kRedBossPos = 100;
constexpr int kGoldBossPos = 180;

// `readText(path)` returns the text of a file of the mounted data ("" = it is not there).
using ReadText = std::function<std::string(const std::string&)>;

struct Plan {
    std::vector<arcade::Fight> fights;
    bool fromData = false;   // false: the built-in copy of the same layout (the files were not found)
};

// The fights of a run.  `player` is left out of the random fighters while the roster has enough others; `stages` are the ids random fights may
// use (never the last fight's stage).  `baseDifficulty` is the menu's difficulty (0..2).
Plan buildPlan(const ReadText& readText, const std::string& player, const std::vector<std::string>& roster, const std::vector<std::string>& stages,
               int baseDifficulty, uint32_t seed);

// What the run ends with: the scenes survivalclose.ini -> SurvivalEnd.stm lists (NewScene nodes, in timeline order).  The shipped file holds one,
// arcade/random/ThanksForPlaying.ini - the "Thanks for playing" card - so a won Survival run shows that card and nothing else (no credits roll,
// which is the Arcade ending).  Data without the files gets the same single card.
std::vector<std::string> closingScenes(const ReadText& readText);
// True when every closing scene is the Thanks card (the common case): the viewer then skips the credits roll.
bool closesWithThanksOnly(const std::vector<std::string>& scenes);

}  // namespace survival
}  // namespace zengine
