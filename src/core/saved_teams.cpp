#include "saved_teams.h"

#include <cctype>
#include <cstdio>

#include "savini.h"

namespace zengine {
namespace savedteams {

namespace {
const char* const kKeys[kSlots] = {"OPT_STR_SAVEDTEAM_ONE",  "OPT_STR_SAVEDTEAM_TWO",  "OPT_STR_SAVEDTEAM_THREE",
                                   "OPT_STR_SAVEDTEAM_FOUR", "OPT_STR_SAVEDTEAM_FIVE", "OPT_STR_SAVEDTEAM_SIX"};

bool plainId(const std::string& s) {
    if (s.empty() || s.size() > 32 || s == "random") return false;
    for (char c : s)
        if (!(std::islower(static_cast<unsigned char>(c)) || std::isdigit(static_cast<unsigned char>(c)) || c == '_' || c == '-')) return false;
    return true;
}

bool plain(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.' || c == ':' || c == '-'; }

std::string escape(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (plain(c)) {
            o += c;
        } else {
            char b[4];
            std::snprintf(b, sizeof b, "%%%02X", static_cast<unsigned char>(c));
            o += b;
        }
    }
    return o;
}

int hexv(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool unescape(const std::string& s, std::string& out) {
    out.clear();
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '%') {
            if (!plain(s[i])) return false;
            out += s[i];
            continue;
        }
        if (i + 2 >= s.size()) return false;   // needs two hex digits after the %
        const int h = hexv(s[i + 1]), l = hexv(s[i + 2]);
        if (h < 0 || l < 0) return false;
        const char c = static_cast<char>(h * 16 + l);
        if (c == 0 || c == '\n' || c == '\r') return false;
        out += c;
        i += 2;
    }
    return true;
}
}  // namespace

const char* slotKey(int slot) { return slot >= 0 && slot < kSlots ? kKeys[slot] : nullptr; }

int slotFor(int teamSize, int macro) {
    if (teamSize < 1 || teamSize > kMaxTeam || macro < 1 || macro > 2) return -1;
    return (teamSize - 1) * 2 + (macro - 1);
}

std::string format(int player, const std::vector<Member>& team) {
    if (team.empty() || team.size() > static_cast<size_t>(kMaxTeam)) return {};
    std::string s = player == 1 ? "T2" : "T1";
    for (size_t i = 0; i < team.size(); ++i) {
        if (!plainId(team[i].name)) return {};
        for (size_t j = 0; j < i; ++j)
            if (team[j].name == team[i].name) return {};
        s += ' ';
        s += team[i].name;
        s += '/';
        s += escape(team[i].label);
    }
    return s;
}

bool parse(const std::string& text, std::vector<Member>& out, int* player) {
    std::vector<std::string> words;
    size_t p = 0;
    while (p < text.size()) {
        while (p < text.size() && (text[p] == ' ' || text[p] == '\t')) ++p;
        size_t e = p;
        while (e < text.size() && text[e] != ' ' && text[e] != '\t') ++e;
        if (e > p) words.push_back(text.substr(p, e - p));
        p = e;
    }
    if (words.size() < 2 || words.size() > static_cast<size_t>(kMaxTeam) + 1) return false;
    if (words[0] != "T1" && words[0] != "T2") return false;
    std::vector<Member> t;
    for (size_t i = 1; i < words.size(); ++i) {
        const size_t slash = words[i].find('/');
        if (slash == std::string::npos) return false;
        Member m;
        m.name = words[i].substr(0, slash);
        if (!plainId(m.name) || !unescape(words[i].substr(slash + 1), m.label)) return false;
        for (const Member& o : t)
            if (o.name == m.name) return false;
        t.push_back(std::move(m));
    }
    out = std::move(t);
    if (player) *player = words[0] == "T2" ? 1 : 0;
    return true;
}

std::string load(int slot) {
    const char* k = slotKey(slot);
    return k ? SavIni::shared().get("options", k) : std::string();
}

bool store(int slot, const std::string& text) {
    const char* k = slotKey(slot);
    if (!k) return false;
    if (text.empty()) {
        SavIni::shared().erase("options", k);
        return true;
    }
    std::vector<Member> t;
    if (!parse(text, t)) return false;
    SavIni::shared().set("options", k, text);
    return true;
}

}  // namespace savedteams
}  // namespace zengine
