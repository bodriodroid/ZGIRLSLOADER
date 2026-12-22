// char_voices.h - the per-character voice packs of the game ("Original Voice Pack" / "Alternate Voice Pack").
//
// The game's localisation names five alternate packs (BigBandVoice_ALT "Saxploitation", DoubleVoice_ALT "Politician", PainwheelVoice_ALT
// "Valley Girl", ParasoulVoice_ALT "Salty", PeacockVoice_ALT "Anime") and the character select scene has a label for the choice on each pedestal
// (P1_F1_AltVoice ...); the data ships the select screen's alternate confirm lines (UISound/charconfirm.<name>.alt.p1.wav).  The choice is one
// setting per character, OPT_STR_CHARVOICE_<NAME>, kept in the [options] of the .savini: "Default" or the pack's loc key.
#pragma once

#include <string>
#include <vector>

namespace zengine {
namespace charvoice {

struct Pack {
    const char* id;       // the roster name ("bigband")
    const char* locKey;   // the game's name of the alternate pack ("BigBandVoice_ALT") - also the value the setting holds
    const char* english;  // the fighter's name for the settings row ("Big Band")
};

const std::vector<Pack>& packs();
const Pack* find(const std::string& charId);       // case-insensitive; nullptr = this fighter has no alternate pack
bool hasAlt(const std::string& charId);
std::string settingKey(const std::string& charId);   // "OPT_STR_CHARVOICE_BIGBAND"
std::string altValue(const std::string& charId);     // what the setting holds for the alternate pack ("BigBandVoice_ALT"); "" = no pack
inline constexpr const char* kOriginalValue = "Default";
bool isAlt(const std::string& charId, const std::string& settingValue);

// The recording the select screen plays when that fighter is confirmed: "UISound/charconfirm.bigband.alt.p1.wav".  player 0/1, the alternate
// pack only for the fighters that have one (otherwise the original line), the Japanese folder has no alternates.
std::string confirmWav(const std::string& charId, int player, bool alt, bool japanese);
// The chime of choosing the alternate pack: "UISound/selectconfirm.alt.p1.wav".
std::string altChime(int player);

}  // namespace charvoice
}  // namespace zengine
