// test_fight_script.cpp - the story fight scripts: Player sections, teams, assists, start life (src/core/fight_script.*).
#include <cstdio>
#include <string>

#include "fight_script.h"

using namespace zengine;

static int g_fail = 0, g_checks = 0;
#define CHECK(c)                                                       \
    do {                                                               \
        ++g_checks;                                                    \
        if (!(c)) {                                                    \
            ++g_fail;                                                  \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c);   \
        }                                                              \
    } while (0)

int main() {
    {   // Marie 6: the hero fights as a team of two, the opponent is one fighter - the first "Fighter" of the file is NOT the opponent
        const FightTeams s = parseFightTeams(
            "Player 1\r\nFighter Marie\r\nColor 1\r\nAssist Marie_sHP\r\nFighter Peacock\r\nColor 1\r\nAssist Peacock_ImpendingDoom_AssistM\r\n"
            "StartingHealthByPercent .5\r\nPlayer 2\r\nFighter Double\t\t\t\r\nColor 1\r\nWorld HilgardCastle\r\nUseAI\t1\r\n"
            "LuaFile AI/ArcadeMode/Random.lua\r\nNumRounds 1\r\n");
        CHECK(s.team[0].size() == 2 && s.team[1].size() == 1);
        CHECK(s.team[0][0].name == "Marie" && s.team[0][0].assist == "Marie_sHP");
        CHECK(s.team[0][1].name == "Peacock" && s.team[0][1].life > 0.49f && s.team[0][1].life < 0.51f);
        CHECK(s.team[0][0].life == 1.0f);   // the life line belongs to the member written before it
        CHECK(s.team[1][0].name == "Double" && s.world == "HilgardCastle" && s.rounds == 1 && s.ai);
        CHECK(s.luaFile == "AI/ArcadeMode/Random.lua");
    }
    {   // no Player line: everything is the opponent's team (up to three), Player 1 stays empty (= the story's hero)
        const FightTeams s = parseFightTeams(
            "Fighter Valentine\nAssist Val_cMK\nColor 2\nFighter BigBand\nFighter Fukua\nFighter Extra\nWorld Speakeasy\nNumRounds 3\nUseAI 0\n");
        CHECK(s.team[0].empty());
        CHECK(s.team[1].size() == 3);   // a fourth member is dropped
        CHECK(s.team[1][0].name == "Valentine" && s.team[1][0].color == 2 && s.team[1][0].assist == "Val_cMK");
        CHECK(s.team[1][2].name == "Fukua");
        CHECK(s.rounds == 3 && !s.ai && s.world == "Speakeasy");
    }
    {   // comments, blank lines, missing arguments
        const FightTeams s = parseFightTeams("# Marie\n\nPlayer 2\nFighter BossMarie # boss\nStartingSuper 2\nNumRounds\nColor\n");
        CHECK(s.team[1].size() == 1 && s.team[1][0].name == "BossMarie" && s.team[1][0].meterBars == 2);
        CHECK(s.rounds == 1 && s.team[1][0].color == 1);
    }
    CHECK(parseFightTeams("").team[1].empty());
    std::printf("%d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
