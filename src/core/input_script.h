#pragma once
// A pad script for headless runs: "TICKS:BUTTONS,TICKS:BUTTONS,..." with buttons joined by '+' (U D L R LP MP HP LK MK HK, directions are
// absolute screen ones): "30:,1:D+LP,20:" = 30 idle ticks, one tick of down + light punch, 20 idle ticks.
// Used by zdroid_foitduel (--p1 / --p2) and by the Play screen's capture aids (ZDROID_PLAY_P1SCRIPT / ZDROID_PLAY_P2SCRIPT).
#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

#include "fight.h"

namespace zengine {
namespace fight {

inline uint16_t parsePadButtons(const std::string& s) {
    uint16_t b = 0;
    std::stringstream ss(s);
    std::string tok;
    while (std::getline(ss, tok, '+')) {
        if (tok == "U") b |= kUp;
        else if (tok == "D") b |= kDown;
        else if (tok == "L") b |= kLeft;
        else if (tok == "R") b |= kRight;
        else if (tok == "LP") b |= kLP;
        else if (tok == "MP") b |= kMP;
        else if (tok == "HP") b |= kHP;
        else if (tok == "LK") b |= kLK;
        else if (tok == "MK") b |= kMK;
        else if (tok == "HK") b |= kHK;
    }
    return b;
}

// One entry per tick.
inline std::vector<uint16_t> parsePadScript(const std::string& s) {
    std::vector<uint16_t> out;
    std::stringstream ss(s);
    std::string seg;
    while (std::getline(ss, seg, ',')) {
        const size_t c = seg.find(':');
        const int n = std::atoi(seg.substr(0, c).c_str());
        const uint16_t b = c == std::string::npos ? 0 : parsePadButtons(seg.substr(c + 1));
        for (int i = 0; i < n; ++i) out.push_back(b);
    }
    return out;
}

}  // namespace fight
}  // namespace zengine
