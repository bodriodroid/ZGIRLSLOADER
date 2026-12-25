// snd_bank.h - the game's sound banks (characters/<name>.snd-wav, hitspark.snd-wav, ...): what a fighter, or a hit spark, can say or
// sound like.  The player's own files are read at runtime; nothing of them is shipped.
//
// A bank is a table of CUES followed by the SOUNDS they use.  A cue is found by the hash of its name (palfx::nameHash), the same
// hash a .foit node carries in its event list, so "what does this move sound like" is a lookup.  Layout (little endian), worked out
// by static analysis of the user's own SkullGirls.exe (no code was copied or run):
//
//   u32 cues;      cue    = u32 name hash, u32 (unused here), u32 groups, group[groups]
//                  group  = u8 flags (bit0 = a condition chain follows), [chain], u8 choices, choice[choices]
//                  choice = 10 x u32 (pitch / position ranges, not used here), f32 weight, u8 flags (bit0 = may overlap,
//                           bit1 = a u8 follows, bit2 = a volume % follows), [u8], [u8 volume], u8 kind, u32 n, u16 sound[n],
//                           u32 layers, choice[layers] (played together with this one)
//   u32 sounds;    sound  = u32 a, u32 b, u32 c, a bytes (a RIFF .wav), then b + c bytes that are not needed
//
// The first group whose condition holds gives the cue; one of its choices is drawn by weight (never the same one twice in a row
// when there are three or more).
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "foit.h"
#include "gfs.h"

namespace zengine {

class Vfs;

namespace sndbank {

struct Choice {
    float weight = 0;
    bool overlap = false;   // does not cut what the same owner is already playing
    int volume = 100;       // percent
    uint8_t kind = 0;       // 1, 2, 4, 6 = a spoken line; 3 = silent; anything else = an effect
    std::vector<uint16_t> sounds;
    std::vector<Choice> layers;

    bool voice() const { return kind == 1 || kind == 2 || kind == 4 || kind == 6; }
    bool silent() const { return kind == 3 || sounds.empty(); }
};

struct Group {
    bool hasChain = false;
    foit::Chain chain;
    std::vector<Choice> choices;
    mutable int last = -1;   // the choice drawn last time
};

struct Cue {
    std::vector<Group> groups;
};

struct Span {
    size_t offset = 0, size = 0;   // inside Bank::data
};

struct Bank {
    std::vector<uint8_t> data;
    std::unordered_map<uint32_t, Cue> cues;
    std::vector<Span> sounds;

    const Cue* find(uint32_t hash) const {
        const auto it = cues.find(hash);
        return it == cues.end() ? nullptr : &it->second;
    }
    // The bytes of sound `i` (empty when there is no such sound).
    std::vector<uint8_t> wav(size_t i) const;
};

// false = not a bank (truncated, counts that do not fit); *err says where it stopped.
bool parse(std::vector<uint8_t> bytes, Bank& out, std::string* err = nullptr);

// The choice the cue plays now, or nullptr.  `holds` answers a group's condition (an empty function = every condition holds);
// `rng` is the caller's random state.
const Choice* pick(const Cue& cue, const std::function<bool(const foit::Chain&)>& holds, uint32_t& rng);
// One choice of a group, drawn like pick() does; nullptr = an empty group.
const Choice* pickFrom(const Group& group, uint32_t& rng);

// The announcer's and the menus' sounds of hitspark.snd-wav are not raised by a node: the engine writes a name into SOUNDSLOT and the
// one group whose only condition is "SOUNDSLOT == <name hash>" answers ("Round01", "CutPerfect", "PauseGame" ...).  nullptr = the bank
// has no such sound.
const Group* systemGroup(const Bank& bank, uint32_t soundHash);

// A bank file of the game data: characters/<file> (or <file>) as a loose file, else the same path inside a .gfs package of the data.
// out == nullptr only asks whether it is there.  `from` (may be null) says where it was found; `cache` keeps the package tables read.
using PackageCache = std::map<std::string, gfs::Index>;
bool findBankFile(const Vfs& vfs, const std::string& file, std::vector<uint8_t>* out, std::string* from, PackageCache& cache);

// Banks read on demand and kept (the menus, which have no fight to own them).  nullptr = not in the data, or not a bank.
struct BankCache {
    std::map<std::string, std::unique_ptr<Bank>> banks;   // by file name
    PackageCache packages;
    const Bank* get(const Vfs& vfs, const std::string& file);
    void clear() { banks.clear(), packages.clear(); }
};

// A .txt of UISound that stands for a sound ("Event: AnnouncerCharSelect / Pan: 0 / SoundSlot: "AnnouncerFilia_P1""): the engine plays
// that hitspark cue with SOUNDSLOT set to the slot's name, panned (0 = left .. 255 = right).
struct SoundScript {
    std::string event, slot;
    int pan = 128;
};
bool parseSoundScript(const std::string& text, SoundScript& out);   // false = it names no SoundSlot

}  // namespace sndbank

// Which line of the announcer goes with what, as name hashes of hitspark.snd-wav's SOUNDSLOT sounds (rules studied in the game).
namespace announcer {
struct RoundLines {
    uint32_t card = 0;   // with the "Take N" card (0 = none)
    uint32_t go = 0;     // with "Action!"
};
// One-round matches greet instead of counting the round; 45 % of them with the other greeting (draw = a number 0..999).
RoundLines roundLines(int round, bool singleRound, uint32_t draw);
uint32_t ko(bool bothDown, bool winnerUntouched);
uint32_t timeOver();
// With the result banner; code as the "Round Win" view: 1 / 2 won on time (P1 / P2), 3 draw, 4 / 5 K.O. (P1 / P2), 6 double K.O.
uint32_t result(int code, int lifePct);
}  // namespace announcer
}  // namespace zengine
