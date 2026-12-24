// fight_sound.h - what a fight sounds like: the node events the fighters' and hit sparks' scripts raise, answered from the player's
// own sound banks (characters/<name>.snd-wav, hitspark.snd-wav; snd_bank.h), and the announcer's lines, which the screen asks for by
// the game's own names.  The banks are looked up as loose files first and then inside any .gfs package of the data folder, so
// nothing has to be unpacked by hand.  Presentation only: it never touches the match.
#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "foit_rt.h"
#include "snd_bank.h"

namespace zengine {

class Vfs;
class Audio;

namespace fx {
class SparkFx;
}
namespace fight {
class FoitDuel;
}

class FightSound {
public:
    // The announcer has a channel of its own, after the fighters' (2 sides x 3 members x voice / effect).
    static constexpr int kAnnouncerChannel = 12;

    // A new fight: stops what the fighters were playing (the announcer finishes its line: "Match again!") and forgets the fighters.
    // Banks already read are kept (the next round or rematch has them).
    void reset(Audio* audio, const Vfs* vfs);
    // Forgets the banks too (the game data changed).
    void clear();
    void stop();   // everything, the announcer included

    // The bank of one fighter.  alt = the alternate voices ("<name>_alt1"), japanese = the _jpvoice recordings (charvoice::bankFiles).
    void addFighter(int side, int member, const std::string& name, bool alt, bool japanese);
    void addSparks(bool japanese);   // hitspark.snd-wav: the hits and the announcer

    // Before the events of a step: notes which member of each team is on screen (the "previous point" of the matchup lines).
    void tick(const fight::FoitDuel& duel);
    // One node event of the fight (others are ignored).
    void play(fight::FoitDuel& duel, const foit::rt::Event& e);
    // The cues the hit sparks raised since the last call.
    void playSparks(fx::SparkFx& sparks);
    // A line of the announcer (or a menu sound) by the game's name ("Round01", "PauseGame" ...) or by its hash; false = the bank has
    // no such line.  One at a time, on the announcer's channel.
    bool announce(const char* name);
    bool announce(uint32_t hash);

    // "annie: 143 cues, 88 sounds (characters/annie.snd-wav)" per bank, for the log.
    const std::vector<std::string>& report() const { return report_; }
    size_t played() const { return played_; }

private:
    struct Loaded {
        sndbank::Bank bank;
        std::map<uint16_t, int> clips;   // sound index -> Audio cue id (-1 = not decodable)
    };
    struct Member {
        Loaded* bank = nullptr;
        uint32_t nameHash = 0;   // what the banks' POINTNAME / ENEMYNAME conditions compare with
    };
    Loaded* bankFor(const std::string& file);   // nullptr = not found / not a bank
    Loaded* pickBank(const std::string& name, bool alt, bool japanese);
    void start(Loaded& l, const sndbank::Choice& c, int channel);

    Audio* audio_ = nullptr;
    const Vfs* vfs_ = nullptr;
    std::map<std::string, std::unique_ptr<Loaded>> banks_;   // by file name; a null value = looked for, not there
    sndbank::PackageCache packages_;                          // .gfs tables already read
    Member members_[2][3];
    int point_[2] = {-1, -1};
    uint32_t previous_[2] = {0, 0};   // the name of the member that was on screen before the current one
    Loaded* sparks_ = nullptr;
    std::vector<std::string> report_;
    uint32_t rng_ = 0x2b0f1a5du;
    size_t played_ = 0;
    size_t decodedBytes_ = 0;
    std::vector<foit::rt::Event> pending_;
};

}  // namespace zengine
