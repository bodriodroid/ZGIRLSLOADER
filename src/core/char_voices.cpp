// char_voices.cpp - see char_voices.h.
#include "char_voices.h"

#include <cctype>

namespace zengine {
namespace charvoice {

namespace {
std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}
}  // namespace

const std::vector<Pack>& packs() {
    static const std::vector<Pack> t = {
        {"bigband", "BigBandVoice_ALT", "Big Band"},
        {"double", "DoubleVoice_ALT", "Double"},
        {"painwheel", "PainwheelVoice_ALT", "Painwheel"},
        {"parasoul", "ParasoulVoice_ALT", "Parasoul"},
        {"peacock", "PeacockVoice_ALT", "Peacock"},
    };
    return t;
}

const Pack* find(const std::string& charId) {
    const std::string id = lower(charId);
    for (const Pack& p : packs())
        if (id == p.id) return &p;
    return nullptr;
}

bool hasAlt(const std::string& charId) { return find(charId) != nullptr; }

std::string settingKey(const std::string& charId) { return "OPT_STR_CHARVOICE_" + upper(charId); }

std::string altValue(const std::string& charId) {
    const Pack* p = find(charId);
    return p ? p->locKey : std::string();
}

bool isAlt(const std::string& charId, const std::string& settingValue) {
    const std::string a = altValue(charId);
    if (a.empty()) return false;
    if (settingValue == a) return true;
    // the game's own Voice Settings page may spell its choices differently ("Alternate ..."): anything that names the alternate pack counts
    return lower(settingValue).find("alt") != std::string::npos;
}

std::string confirmWav(const std::string& charId, int player, bool alt, bool japanese) {
    const std::string id = lower(charId);
    const char* side = player == 1 ? ".p2.wav" : ".p1.wav";
    if (japanese) return "UISound/JP_chars/charconfirm." + id + side;
    return "UISound/charconfirm." + id + (alt && hasAlt(id) ? ".alt" : "") + side;
}

std::string altChime(int player) { return std::string("UISound/selectconfirm.alt.") + (player == 1 ? "p2" : "p1") + ".wav"; }

bool isJapanese(const std::string& settingValue) {
    const std::string v = lower(settingValue);
    return v.find("japan") != std::string::npos || (v.size() >= 2 && v.compare(v.size() - 2, 2, "jp") == 0);
}

std::vector<std::string> bankFiles(const std::string& charId, bool alt, bool japanese) {
    const std::string id = lower(charId);
    std::vector<std::string> stems;
    if (alt) stems.push_back(id + "_alt1");
    stems.push_back(id);
    std::vector<std::string> out;
    for (const std::string& stem : stems) {
        if (japanese) out.push_back(stem + ".snd-wav_jpvoice");
        out.push_back(stem + ".snd-wav");
    }
    if (!japanese) out.push_back(id + ".snd-wav_jpvoice");
    return out;
}

}  // namespace charvoice
}  // namespace zengine
