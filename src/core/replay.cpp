#include "replay.h"
#include "zloc.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace zengine {
namespace replay {

namespace {
constexpr char kMagic[4] = {'Z', 'G', 'R', 'P'};

std::string trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) --b;
    return s.substr(a, b - a);
}

std::string hex(uint64_t v) {
    char b[24];
    std::snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(v));
    return b;
}

void put16(std::vector<uint8_t>& o, uint16_t v) {
    o.push_back(static_cast<uint8_t>(v & 0xff));
    o.push_back(static_cast<uint8_t>(v >> 8));
}
void put32(std::vector<uint8_t>& o, uint32_t v) {
    for (int i = 0; i < 4; ++i) o.push_back(static_cast<uint8_t>((v >> (8 * i)) & 0xff));
}
uint16_t get16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t get32(const uint8_t* p) { return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24); }
}  // namespace

uint32_t sum32(const void* data, size_t n) {   // FNV-1a
    const uint8_t* p = static_cast<const uint8_t*>(data);
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; ++i) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

std::string writeIni(const Header& h) {
    std::ostringstream o;
    o << "Version: " << h.version << "\n";
    o << "Loader: " << h.loader << "\n";
    o << "Stamp: " << h.stamp << "\n";
    o << "Stage: " << h.stage << "\n";
    o << "RoundsToWin: " << h.roundsToWin << "\n";
    o << "TimeLimit: " << h.timeLimitSec << "\n";
    o << "Intro: " << (h.intro ? 1 : 0) << "\n";
    o << "ReadyTicks: " << h.readyTicks << "\n";
    o << "IntroGoTicks: " << h.introGoTicks << "\n";
    o << "Entrances: " << (h.entrances ? 1 : 0) << "\n";
    if (h.introSeed) o << "IntroSeed: " << h.introSeed << "\n";
    o << "PreRoll: " << h.preRoll << "\n";
    o << "Ticks: " << h.ticks << "\n";
    o << "Winner: " << h.winner << "\n";
    o << "EndHash: " << hex(h.endHash) << "\n";
    o << "Dizzy: " << hex(h.dizzy) << "\n";
    for (int sd = 0; sd < 2; ++sd) {
        const Team& t = h.side[sd];
        const std::string p = "P" + std::to_string(sd + 1) + ".";
        o << p << "Count: " << t.n << "\n";
        o << p << "Meter: " << t.meterBars << "\n";
        for (int k = 0; k < t.n && k < 3; ++k) {
            const std::string q = p + std::to_string(k) + ".";
            o << q << "Fighter: " << t.fighter[k] << "\n";
            o << q << "Palette: " << t.palette[k] << "\n";
            o << q << "Assist: " << t.assist[k] << "\n";
            char b[32];
            std::snprintf(b, sizeof b, "%g", static_cast<double>(t.life[k]));
            o << q << "Life: " << b << "\n";
        }
    }
    return o.str();
}

bool readIni(const std::string& text, Header& out) {
    Header h;
    std::istringstream in(text);
    std::string line;
    bool gotVersion = false;
    while (std::getline(in, line)) {
        const size_t c = line.find(':');
        if (c == std::string::npos) continue;
        const std::string key = trim(line.substr(0, c)), v = trim(line.substr(c + 1));
        const auto num = [&]() { return std::atoi(v.c_str()); };
        if (key == "Version") { h.version = num(); gotVersion = true; }
        else if (key == "Loader") h.loader = v;
        else if (key == "Stamp") h.stamp = v;
        else if (key == "Stage") h.stage = v;
        else if (key == "RoundsToWin") h.roundsToWin = std::clamp(num(), 1, 9);
        else if (key == "TimeLimit") h.timeLimitSec = std::clamp(num(), 0, 999);
        else if (key == "Intro") h.intro = num() != 0;
        else if (key == "ReadyTicks") h.readyTicks = std::clamp(num(), 0, 600);
        else if (key == "IntroGoTicks") h.introGoTicks = num();
        else if (key == "Entrances") h.entrances = num() != 0;
        else if (key == "IntroSeed") h.introSeed = static_cast<uint32_t>(std::strtoul(v.c_str(), nullptr, 10));
        else if (key == "PreRoll") h.preRoll = std::clamp(num(), 0, 600);
        else if (key == "Ticks") h.ticks = static_cast<uint32_t>(std::strtoul(v.c_str(), nullptr, 10));
        else if (key == "Winner") h.winner = std::clamp(num(), -1, 1);
        else if (key == "EndHash") h.endHash = std::strtoull(v.c_str(), nullptr, 16);
        else if (key == "Dizzy") h.dizzy = static_cast<uint32_t>(std::strtoul(v.c_str(), nullptr, 16));
        else if (key.size() > 3 && key[0] == 'P' && (key[1] == '1' || key[1] == '2') && key[2] == '.') {
            Team& t = h.side[key[1] - '1'];
            const std::string rest = key.substr(3);
            if (rest == "Count") t.n = std::clamp(num(), 1, 3);
            else if (rest == "Meter") t.meterBars = std::clamp(num(), 0, 5);
            else if (rest.size() > 2 && rest[0] >= '0' && rest[0] <= '2' && rest[1] == '.') {
                const int k = rest[0] - '0';
                const std::string f = rest.substr(2);
                if (f == "Fighter") t.fighter[k] = v;
                else if (f == "Palette") t.palette[k] = v;
                else if (f == "Assist") t.assist[k] = v;
                else if (f == "Life") t.life[k] = std::clamp(static_cast<float>(std::atof(v.c_str())), 0.01f, 4.0f);
            }
        }
    }
    if (!gotVersion || h.version < 1 || h.version > kVersion) return false;   // a newer file than this build understands
    for (int sd = 0; sd < 2; ++sd)
        for (int k = 0; k < h.side[sd].n; ++k)
            if (h.side[sd].fighter[k].empty()) return false;
    out = h;
    return true;
}

std::vector<uint8_t> packInputs(const std::vector<Frame>& frames) {
    std::vector<uint8_t> o;
    o.insert(o.end(), kMagic, kMagic + 4);
    o.push_back(static_cast<uint8_t>(kVersion));
    put32(o, static_cast<uint32_t>(frames.size()));
    size_t i = 0;
    while (i < frames.size()) {
        size_t j = i + 1;
        while (j < frames.size() && frames[j] == frames[i] && j - i < 65535) ++j;
        put16(o, frames[i].p1);
        put16(o, frames[i].p2);
        put16(o, static_cast<uint16_t>(j - i));
        i = j;
    }
    put32(o, sum32(o.data(), o.size()));
    return o;
}

bool unpackInputs(const std::vector<uint8_t>& b, std::vector<Frame>& out) {
    if (b.size() < 13 || std::equal(kMagic, kMagic + 4, b.begin()) == false) return false;
    if (b[4] < 1 || b[4] > kVersion) return false;
    const size_t bodyEnd = b.size() - 4;
    if (get32(b.data() + bodyEnd) != sum32(b.data(), bodyEnd)) return false;
    const uint32_t total = get32(b.data() + 5);
    if (total > 60u * 60u * 60u * 3u) return false;   // more than three hours: not a match
    std::vector<Frame> f;
    f.reserve(total);
    size_t p = 9;
    while (p + 6 <= bodyEnd) {
        const Frame fr{get16(b.data() + p), get16(b.data() + p + 2)};
        const uint16_t run = get16(b.data() + p + 4);
        if (run == 0 || f.size() + run > total) return false;
        f.insert(f.end(), run, fr);
        p += 6;
    }
    if (p != bodyEnd || f.size() != total) return false;
    out = std::move(f);
    return true;
}

std::string baseName(int number) {
    char b[24];
    std::snprintf(b, sizeof b, "round_%04d", std::clamp(number, 0, 9999));
    return b;
}

int numberOf(const std::string& fileName) {
    size_t s = fileName.find_last_of("/\\");
    std::string n = s == std::string::npos ? fileName : fileName.substr(s + 1);
    if (n.compare(0, 6, "round_") != 0) return -1;
    size_t i = 6, digits = 0;
    int v = 0;
    while (i < n.size() && n[i] >= '0' && n[i] <= '9' && digits < 6) {
        v = v * 10 + (n[i] - '0');
        ++i;
        ++digits;
    }
    if (digits == 0) return -1;
    const std::string rest = n.substr(i);
    if (!rest.empty() && rest != ".rnd" && rest != ".ini") return -1;
    return v;
}

int nextNumber(const std::vector<int>& taken) {
    int m = 0;
    for (int n : taken) m = std::max(m, n);
    return std::min(m + 1, 9999);
}

std::vector<int> toPrune(std::vector<int> taken, int keep) {
    std::sort(taken.begin(), taken.end());
    taken.erase(std::unique(taken.begin(), taken.end()), taken.end());
    std::vector<int> out;
    const int extra = static_cast<int>(taken.size()) - std::max(1, keep);
    for (int i = 0; i < extra; ++i) out.push_back(taken[static_cast<size_t>(i)]);
    return out;
}

std::string describe(const Header& h) {
    const auto who = [](const Team& t) {
        std::string s = t.fighter[0];
        for (int k = 1; k < t.n && k < 3; ++k) s += "+" + t.fighter[k];
        return s;
    };
    const int secs = static_cast<int>(h.ticks / 60);
    char len[16];
    std::snprintf(len, sizeof len, "%d:%02d", secs / 60, secs % 60);
    std::string res;
    if (h.winner == 0) res = zloc::tr("P1 wins", "gana J1");
    else if (h.winner == 1) res = zloc::tr("P2 wins", "gana J2");
    else res = zloc::tr("no result", "sin resultado");
    return who(h.side[0]) + (zloc::tr(" vs ", " contra ")) + who(h.side[1]) + " - " + (h.stage.empty() ? std::string(zloc::tr("(test stage)", "(escenario de prueba)")) : h.stage) + " - " + len + " - " + res;
}

}  // namespace replay
}  // namespace zengine
