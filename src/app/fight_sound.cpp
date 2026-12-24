// fight_sound.cpp - see fight_sound.h
#include "fight_sound.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "audio.h"
#include "char_voices.h"
#include "foit_duel.h"
#include "palfx.h"
#include "spark_fx.h"
#include "vfs.h"

namespace zengine {

namespace {

// A stereo recording is never cut by the next one (the game keeps them in the pool that piles up).
bool isStereo(const std::vector<uint8_t>& wav) {
    for (size_t o = 12; o + 12 <= wav.size() && o < 256;) {
        const uint32_t len = static_cast<uint32_t>(wav[o + 4]) | static_cast<uint32_t>(wav[o + 5]) << 8 | static_cast<uint32_t>(wav[o + 6]) << 16 |
                             static_cast<uint32_t>(wav[o + 7]) << 24;
        if (wav[o] == 'f' && wav[o + 1] == 'm' && wav[o + 2] == 't') return wav[o + 10] > 1;
        if (len > wav.size()) break;
        o += 8 + len + (len & 1);
    }
    return false;
}

}  // namespace

void FightSound::reset(Audio* audio, const Vfs* vfs) {
    if (vfs != vfs_) clear();
    audio_ = audio;
    vfs_ = vfs;
    if (audio_) audio_->stopCues(kAnnouncerChannel);
    for (auto& side : members_)
        for (Member& m : side) m = Member{};
    point_[0] = point_[1] = -1;
    previous_[0] = previous_[1] = 0;
    sparks_ = nullptr;
    report_.clear();
    pending_.clear();
    played_ = 0;
    // decoded sounds are dropped now and then so a long session of rematches does not keep every fighter's voice in memory
    if (decodedBytes_ > (48u << 20)) {
        if (audio_) audio_->clearCues();
        for (auto& [name, l] : banks_)
            if (l) l->clips.clear();
        decodedBytes_ = 0;
    }
}

void FightSound::clear() {
    if (audio_) audio_->clearCues();
    banks_.clear();
    packages_.clear();
    decodedBytes_ = 0;
    for (auto& side : members_)
        for (Member& m : side) m = Member{};
    sparks_ = nullptr;
}

void FightSound::stop() {
    if (audio_) audio_->stopCues();
}

FightSound::Loaded* FightSound::bankFor(const std::string& file) {
    const auto it = banks_.find(file);
    if (it != banks_.end()) {
        if (it->second) report_.push_back(file + ": " + std::to_string(it->second->bank.cues.size()) + " cues, " + std::to_string(it->second->bank.sounds.size()) + " sounds");
        return it->second.get();
    }
    std::unique_ptr<Loaded> l;
    std::vector<uint8_t> bytes;
    std::string from, err;
    if (vfs_ && sndbank::findBankFile(*vfs_, file, &bytes, &from, packages_)) {
        auto fresh = std::make_unique<Loaded>();
        if (sndbank::parse(std::move(bytes), fresh->bank, &err)) {
            report_.push_back(file + ": " + std::to_string(fresh->bank.cues.size()) + " cues, " + std::to_string(fresh->bank.sounds.size()) + " sounds (" + from + ")");
            l = std::move(fresh);
        } else {
            report_.push_back(file + ": " + err + " (" + from + ")");
        }
    }
    return (banks_[file] = std::move(l)).get();
}

FightSound::Loaded* FightSound::pickBank(const std::string& name, bool alt, bool japanese) {
    const std::string base = normalizeKey(name);
    for (const std::string& f : charvoice::bankFiles(base, alt, japanese))
        if (Loaded* l = bankFor(f)) return l;
    report_.push_back(base + ": no sound bank in the game data (characters/" + base + ".snd-wav)");
    return nullptr;
}

void FightSound::addFighter(int side, int member, const std::string& name, bool alt, bool japanese) {
    if (side < 0 || side > 1 || member < 0 || member > 2 || name.empty()) return;
    members_[side][member].bank = pickBank(name, alt, japanese);
    members_[side][member].nameHash = palfx::nameHash(normalizeKey(name));
}

void FightSound::addSparks(bool japanese) { sparks_ = pickBank("hitspark", false, japanese); }

void FightSound::start(Loaded& l, const sndbank::Choice& c, int channel) {
    if (c.silent() || !audio_) return;
    const uint16_t index = c.sounds.front();
    auto it = l.clips.find(index);
    bool stereo = false;
    if (it == l.clips.end()) {
        const std::vector<uint8_t> wav = l.bank.wav(index);
        const int id = wav.empty() ? -1 : audio_->addCue(wav);
        if (id >= 0) decodedBytes_ += wav.size() * 8;   // decoded to stereo at the device rate: several times the file
        it = l.clips.emplace(index, id).first;
        if (id < 0 && report_.size() < 64) report_.push_back("sound " + std::to_string(index) + " is in a format this build cannot decode");
    }
    if (it->second < 0) return;
    if (index < l.bank.sounds.size()) {
        const sndbank::Span& s = l.bank.sounds[index];
        const size_t n = std::min<size_t>(s.size, 256);
        stereo = isStereo(std::vector<uint8_t>(l.bank.data.begin() + static_cast<std::ptrdiff_t>(s.offset),
                                               l.bank.data.begin() + static_cast<std::ptrdiff_t>(s.offset + n)));
    }
    const float gain = static_cast<float>(std::min(c.volume, 100)) / 100.0f;
    static const bool log = std::getenv("ZDROID_SOUND_LOG") != nullptr;
    if (log) std::printf("[sound] sound %u channel %d gain %.2f %s\n", index, c.overlap || stereo ? -1 : channel, static_cast<double>(gain), c.voice() ? "voice" : "effect");
    audio_->playCue(it->second, c.overlap || stereo ? -1 : channel, gain, c.voice());
    ++played_;
}

void FightSound::tick(const fight::FoitDuel& duel) {
    for (int sd = 0; sd < 2; ++sd) {
        const int now = duel.pointIndex(sd);
        if (now == point_[sd]) continue;
        if (point_[sd] >= 0 && point_[sd] < 3) previous_[sd] = members_[sd][point_[sd]].nameHash;
        point_[sd] = now;
    }
}

void FightSound::play(fight::FoitDuel& duel, const foit::rt::Event& e) {
    if (e.kind != foit::rt::Event::NodeEvent) return;
    int side = 0, member = 0;
    if (!duel.eventOwner(e, side, member) || side > 1 || member > 2) return;
    Loaded* l = members_[side][member].bank;
    if (!l) return;
    const sndbank::Cue* cue = l->bank.find(e.hash);
    if (!cue) return;
    // POINTNAME (48), PREVPOINTNAME (49) and ENEMYNAME (50): the matchup lines ask who is on screen
    const int enemy = 1 - side;
    const std::vector<std::pair<int, uint32_t>> names = {{48, members_[side][std::clamp(duel.pointIndex(side), 0, 2)].nameHash},
                                                         {49, previous_[side]},
                                                         {50, members_[enemy][std::clamp(duel.pointIndex(enemy), 0, 2)].nameHash}};
    const sndbank::Choice* c = sndbank::pick(*cue, [&](const foit::Chain& chain) { return duel.eventHolds(e, chain, names); }, rng_);
    if (!c) return;
    const int fighter = side * 3 + member;
    start(*l, *c, fighter * 2 + (c->voice() ? 0 : 1));   // one voice and one effect at a time per fighter
    for (const sndbank::Choice& layer : c->layers) start(*l, layer, -1);
}

bool FightSound::announce(const char* name) { return announce(palfx::nameHash(name)); }

bool FightSound::announce(uint32_t hash) {
    if (!sparks_ || !hash) return false;
    const sndbank::Group* g = sndbank::systemGroup(sparks_->bank, hash);
    const sndbank::Choice* c = g ? sndbank::pickFrom(*g, rng_) : nullptr;
    static const bool log = std::getenv("ZDROID_SOUND_LOG") != nullptr;
    if (log) std::printf("[sound] announcer %08x%s\n", hash, c ? "" : " (not in the bank)");
    if (!c) return false;
    start(*sparks_, *c, kAnnouncerChannel);
    for (const sndbank::Choice& layer : c->layers) start(*sparks_, layer, -1);
    return true;
}

void FightSound::playSparks(fx::SparkFx& sparks) {
    pending_.clear();
    sparks.takeCues(pending_);
    if (!sparks_) return;
    for (const foit::rt::Event& e : pending_) {
        const sndbank::Cue* cue = sparks_->bank.find(e.hash);
        if (!cue) continue;
        const sndbank::Choice* c = sndbank::pick(*cue, [&](const foit::Chain& chain) { return sparks.cueHolds(e, chain); }, rng_);
        if (!c) continue;
        start(*sparks_, *c, -1);
        for (const sndbank::Choice& layer : c->layers) start(*sparks_, layer, -1);
    }
}

}  // namespace zengine
