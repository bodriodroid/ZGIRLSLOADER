// saved_teams.h - the "Entourage": a team of up to three fighters (with the colours each one wears) kept in one of the six saved-team slots,
// so the character select can load it again with a single press.
//
// What the exe does (SkullGirls.exe, the select screen: the "SaveEntourage" prompt, "Press Macro 1 or 2 to save / load Entourage", the flying text
// "Entourage saved to Macro N!", and the six options OPT_STR_SAVEDTEAM_ONE .. SIX): a team is written as one text string into an option, and read back
// by splitting it; a string that does not parse gives "Save failed; Team string '%s' is invalid" / "Load failed; string in slot %d is invalid".
// The six slots are read here as team size (1, 2, 3 fighters) x Macro 1 / Macro 2: slot 0 = size 1 + Macro 1, slot 1 = size 1 + Macro 2, slot 2 = size 2 + Macro 1 ...
//
// The exact characters of the exe's own string are not known (the save files of the original are not part of the data this loader is built from),
// so this loader writes its own, readable one in the same place:
//     T1 filia/1p cerebella/7p peacock/mod:my%20colours.pal
// "T1" / "T2" is the player that saved it (either player can load either), then one `name/colour` word per fighter.  The colour is the label the
// select screen shows ("1p", "7p", "mod:<file>", "fav:<name>"); anything outside [A-Za-z0-9_.:-] in it is written as %XX.
#pragma once
#include <string>
#include <vector>

namespace zengine {
namespace savedteams {

constexpr int kSlots = 6;
constexpr int kMaxTeam = 3;

struct Member {
    std::string name;    // lower-case character id ("filia"); never "random"
    std::string label;   // the colour's label ("1p"); "" = the default colours
};

// "OPT_STR_SAVEDTEAM_ONE" .. "_SIX" (nullptr for a slot outside 0..5).
const char* slotKey(int slot);
// team size 1..3 and macro 1..2 -> slot 0..5; -1 when either is out of range.
int slotFor(int teamSize, int macro);
// The text of a team.  "" when the team is empty, longer than three, repeats a fighter, or a name is not a plain id.
std::string format(int player, const std::vector<Member>& team);
// Reads a text back.  false (and `out` untouched) for anything that is not a well-formed team string.  `player` gets 0 / 1 when given.
bool parse(const std::string& text, std::vector<Member>& out, int* player = nullptr);

// The six strings live in the save's [options] section under their option names ("" = the slot is empty).
std::string load(int slot);
bool store(int slot, const std::string& text);   // false for a bad slot or a text that does not parse (an empty text clears the slot)

}  // namespace savedteams
}  // namespace zengine
