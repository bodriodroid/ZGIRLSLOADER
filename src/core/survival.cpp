// survival.cpp - see survival.h.
#include "survival.h"

#include <algorithm>

#include "fight_script.h"
#include "story.h"
#include "text_formats.h"

namespace zengine {
namespace survival {

namespace {
struct Rng {
    uint32_t s;
    uint32_t next() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }
    size_t below(size_t n) { return n ? static_cast<size_t>(next() % n) : 0; }
};

std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    return s;
}

bool isRandom(const std::string& s) { return s.empty() || lower(s) == "random"; }

// "File: SurvivalMain.stm" -> "SurvivalMain.stm"
std::string fileLine(const std::string& text) {
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(pos, end - pos);
        pos = end + 1;
        if (line.compare(0, 5, "File:") != 0) continue;
        line.erase(0, 5);
        while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) line.erase(line.begin());
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
        return line;
    }
    return {};
}

struct Node {
    int pos = 0;
    std::string script;
};

// The same layout as the shipped SurvivalMain.stm, for data that does not have it.
std::vector<Node> builtinNodes() {
    std::vector<Node> v;
    v.push_back({1, "arcade/random/randomSurv.ini"});
    for (int p = 20; p <= 170; p += 10) v.push_back({p, p == kRedBossPos ? "arcade/random/randomSurvBoss.ini" : "arcade/random/randomSurv.ini"});
    v.push_back({kGoldBossPos, "arcade/random/vsBossArcade.ini"});
    return v;
}
}  // namespace

std::vector<std::string> closingScenes(const ReadText& readText) {
    std::vector<std::string> out;
    if (readText) {
        std::string stmName = fileLine(readText("arcade/random/survivalclose.ini"));
        if (stmName.empty()) stmName = "SurvivalEnd.stm";
        const std::string text = readText("arcade/random/" + stmName);
        if (!text.empty()) {
            std::vector<StoryNode> nodes = storyNodes(parseStm(text));
            std::stable_sort(nodes.begin(), nodes.end(), [](const StoryNode& a, const StoryNode& b) { return a.pos < b.pos; });
            for (const StoryNode& n : nodes)
                if (n.type == StoryNode::Type::Scene && !n.file.empty()) out.push_back(n.file);
        }
    }
    if (out.empty()) out.push_back("arcade/random/ThanksForPlaying.ini");
    return out;
}

bool closesWithThanksOnly(const std::vector<std::string>& scenes) {
    if (scenes.empty()) return true;
    for (const std::string& s : scenes) {
        const size_t slash = s.find_last_of("/\\");
        if (lower(slash == std::string::npos ? s : s.substr(slash + 1)) != "thanksforplaying.ini") return false;
    }
    return true;
}

Plan buildPlan(const ReadText& readText, const std::string& player, const std::vector<std::string>& roster, const std::vector<std::string>& stages,
               int baseDifficulty, uint32_t seed) {
    Plan plan;
    std::vector<Node> nodes;
    if (readText) {
        std::string stmName = fileLine(readText("arcade/random/survival.ini"));
        if (stmName.empty()) stmName = "SurvivalMain.stm";
        const std::string text = readText("arcade/random/" + stmName);
        if (!text.empty()) {
            for (const StoryNode& n : storyNodes(parseStm(text)))
                if (n.type == StoryNode::Type::Fight && !n.file.empty()) nodes.push_back({n.pos, n.file});
        }
    }
    plan.fromData = !nodes.empty();
    if (nodes.empty()) nodes = builtinNodes();

    Rng rng{seed ? seed : 0x9E3779B9u};
    // The random fights: dealt like the Arcade ladder (a shuffled deck of everybody but the player and BossMarie, dealt again when it runs out).
    std::vector<std::string> pool;
    for (const std::string& r : roster) {
        const std::string k = lower(r);
        if (k == lower(player) || k == "bossmarie") continue;
        if (std::find_if(pool.begin(), pool.end(), [&](const std::string& p) { return lower(p) == k; }) == pool.end()) pool.push_back(r);
    }
    if (pool.size() < 6 && !player.empty()) pool.push_back(player);
    if (pool.empty()) pool.push_back(player);
    std::vector<std::string> deck;
    auto deal = [&](const std::string& prev) {
        if (deck.empty()) {
            deck = pool;
            for (size_t i = deck.size(); i > 1; --i) std::swap(deck[i - 1], deck[rng.below(i)]);
            if (!prev.empty() && deck.size() > 1 && lower(deck.back()) == lower(prev)) std::swap(deck.back(), deck.front());
        }
        std::string f = deck.back();
        deck.pop_back();
        return f;
    };

    std::string lastFightStage;   // the stage of the closing fight is kept out of the random ones
    for (size_t i = nodes.size(); i-- > 0;) {
        const FightTeams ft = parseFightTeams(readText ? readText(nodes[i].script) : std::string());
        if (!isRandom(ft.world) && !ft.team[1].empty()) { lastFightStage = ft.world; break; }
    }
    if (lastFightStage.empty()) lastFightStage = "Falling_Wreckage";
    std::vector<std::string> sp;
    for (const std::string& s : stages)
        if (lastFightStage.empty() || lower(s) != lower(lastFightStage)) sp.push_back(s);

    std::string prevFighter, prevStage;
    const int n = static_cast<int>(nodes.size());
    for (int i = 0; i < n; ++i) {
        const Node& nd = nodes[static_cast<size_t>(i)];
        FightTeams ft;
        if (readText) ft = parseFightTeams(readText(nd.script));
        arcade::Fight f;
        f.pos = nd.pos;
        const std::vector<FightMember>& opp = ft.team[1];
        const bool fixedFighter = !opp.empty() && !isRandom(opp[0].name);
        const bool lastFight = i == n - 1;
        bool fallbackBoss = false;
        if (fixedFighter) {
            f.fighter = opp[0].name;
            f.life = opp[0].life;
            f.meterBars = opp[0].meterBars;
        } else if (lower(nd.script).find("vsbossarcade") != std::string::npos) {   // the closing fight's script is not in the data: the same fixed fight
            f.fighter = "BossMarie";
            fallbackBoss = true;
        } else {
            f.fighter = deal(prevFighter);
        }
        prevFighter = f.fighter;
        if (ft.sideLife[1] != 1.0f) f.life = ft.sideLife[1];
        if (ft.sideMeter[1] > 0) f.meterBars = ft.sideMeter[1];
        if (!isRandom(ft.world)) {
            f.stage = ft.world;
        } else if (fallbackBoss) {
            f.stage = lastFightStage;
        } else if (!sp.empty()) {
            std::vector<std::string> cand;
            for (const std::string& s : sp)
                if (sp.size() < 2 || s != prevStage) cand.push_back(s);
            f.stage = cand[rng.below(cand.size())];
        }
        prevStage = f.stage;
        f.rounds = ft.rounds > 0 ? ft.rounds : 1;
        f.tint = nd.pos == kRedBossPos ? 1 : nd.pos == kGoldBossPos ? 2 : 0;
        f.boss = f.tint != 0 || lastFight;
        // AI: one level up every six fights of the run, one more for the bosses, the closing fight is always the hardest
        f.difficulty = lastFight ? 2 : std::clamp(baseDifficulty - 1 + i / 6 + (f.tint ? 1 : 0), 0, 2);
        plan.fights.push_back(f);
    }
    return plan;
}

}  // namespace survival
}  // namespace zengine
