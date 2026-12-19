#include "fight_script.h"

#include <cstdlib>
#include <sstream>

namespace zengine {

namespace {
// "0.5", ".5", "150/100" (= 1.5: the Survival boss script writes its life as a fraction)
float fraction(const std::string& w) {
    const size_t sl = w.find('/');
    if (sl == std::string::npos) return static_cast<float>(std::atof(w.c_str()));
    const double den = std::atof(w.c_str() + sl + 1);
    return den > 0 ? static_cast<float>(std::atof(w.c_str()) / den) : 1.0f;
}

std::vector<std::string> words(const std::string& line) {
    std::vector<std::string> out;
    std::istringstream is(line);
    std::string w;
    while (is >> w) out.push_back(w);
    return out;
}
}  // namespace

FightTeams parseFightTeams(const std::string& text) {
    FightTeams s;
    int side = 1;   // lines before any "Player N" are the opponent's
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(pos, end - pos);
        pos = end + 1;
        if (const size_t h = line.find('#'); h != std::string::npos) line.erase(h);
        const std::vector<std::string> w = words(line);
        if (w.size() < 2) continue;
        const std::string& k = w[0];
        std::vector<FightMember>& team = s.team[side];
        if (k == "Player") {
            const int n = std::atoi(w[1].c_str());
            if (n == 1 || n == 2) side = n - 1;
        } else if (k == "Fighter") {
            if (static_cast<int>(team.size()) < FightTeams::kMaxTeam) {
                FightMember m;
                m.name = w[1];
                team.push_back(m);
            }
        } else if (k == "Color") {
            if (!team.empty()) team.back().color = std::atoi(w[1].c_str());
        } else if (k == "Assist") {
            if (!team.empty()) team.back().assist = w[1];
        } else if (k == "StartingHealthByPercent") {
            if (!team.empty()) team.back().life = fraction(w[1]);
            else s.sideLife[side] = fraction(w[1]);
        } else if (k == "StartingMeter") {
            s.sideMeter[side] = std::atoi(w[1].c_str());
        } else if (k == "StartingSuper") {
            if (!team.empty()) team.back().meterBars = std::atoi(w[1].c_str());
        } else if (k == "World") {
            if (s.world.empty()) s.world = w[1];
        } else if (k == "LuaFile") {
            if (s.luaFile.empty()) s.luaFile = w[1];
        } else if (k == "NumRounds") {
            s.rounds = std::atoi(w[1].c_str()) > 0 ? std::atoi(w[1].c_str()) : 1;
        } else if (k == "UseAI") {
            s.ai = std::atoi(w[1].c_str()) != 0;
        } else if (k == "Music") {
            s.music = w[1];
        }
    }
    return s;
}

}  // namespace zengine
