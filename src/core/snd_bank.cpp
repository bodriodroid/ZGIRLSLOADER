// snd_bank.cpp - see snd_bank.h
#include "snd_bank.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>

#include "foit_vm.h"
#include "palfx.h"
#include "vfs.h"

namespace zengine {
namespace sndbank {

namespace {

constexpr int kMaxLayerDepth = 4;
constexpr size_t kMinChoiceBytes = 10 * 4 + 4 + 1 + 1 + 4 + 4;   // the fixed part of a choice

struct Reader {
    const uint8_t* d;
    size_t n;
    size_t o = 0;
    bool ok = true;
    size_t left() const { return n - o; }
    bool need(size_t k) {
        if (ok && k <= left()) return true;
        ok = false;
        return false;
    }
    uint8_t u8() { return need(1) ? d[o++] : 0; }
    uint16_t u16() {
        if (!need(2)) return 0;
        const uint16_t v = static_cast<uint16_t>(d[o] | (d[o + 1] << 8));
        o += 2;
        return v;
    }
    uint32_t u32() {
        if (!need(4)) return 0;
        const uint32_t v = static_cast<uint32_t>(d[o]) | static_cast<uint32_t>(d[o + 1]) << 8 | static_cast<uint32_t>(d[o + 2]) << 16 |
                           static_cast<uint32_t>(d[o + 3]) << 24;
        o += 4;
        return v;
    }
    float f32() {
        const uint32_t v = u32();
        float f;
        std::memcpy(&f, &v, sizeof f);
        return f;
    }
    void skip(size_t k) {
        if (need(k)) o += k;
    }
    // A count of records that are each at least `each` bytes: one that cannot fit is a damaged file, not a big allocation.
    uint32_t count(size_t each) {
        const uint32_t c = u32();
        if (ok && static_cast<uint64_t>(c) * each > left()) ok = false;
        return ok ? c : 0;
    }
};

bool readChoice(Reader& r, Choice& c, int depth) {
    r.skip(10 * 4);
    c.weight = r.f32();
    const uint8_t flags = r.u8();
    c.overlap = (flags & 1) != 0;
    if (flags & 2) r.u8();
    c.volume = (flags & 4) ? r.u8() : 100;
    c.kind = r.u8();
    const uint32_t n = r.count(2);
    c.sounds.resize(n);
    for (uint16_t& s : c.sounds) s = r.u16();
    const uint32_t layers = r.count(kMinChoiceBytes);
    if (layers && depth >= kMaxLayerDepth) r.ok = false;
    if (!r.ok) return false;
    c.layers.resize(layers);
    for (Choice& l : c.layers)
        if (!readChoice(r, l, depth + 1)) return false;
    return r.ok;
}

bool readCue(Reader& r, Cue& cue) {
    r.u32();
    const uint32_t groups = r.count(2);
    cue.groups.resize(groups);
    for (Group& g : cue.groups) {
        const uint8_t flags = r.u8();
        if (flags & 1) {
            g.hasChain = true;
            if (!r.ok || !foit::readChainAt(r.d, r.n, r.o, g.chain)) {
                r.ok = false;
                return false;
            }
        }
        const uint8_t choices = r.u8();
        if (!r.need(static_cast<size_t>(choices) * kMinChoiceBytes)) return false;
        g.choices.resize(choices);
        for (Choice& c : g.choices)
            if (!readChoice(r, c, 0)) return false;
    }
    return r.ok;
}

constexpr uint32_t kSoundSlot = 152;

float draw(uint32_t& rng) {
    rng = rng * 0x41c64e6du + 0x3039u;
    return static_cast<float>((rng >> 16) & 0x7fffu) / 32767.0f;
}

}  // namespace

std::vector<uint8_t> Bank::wav(size_t i) const {
    if (i >= sounds.size()) return {};
    const Span& s = sounds[i];
    return std::vector<uint8_t>(data.begin() + static_cast<std::ptrdiff_t>(s.offset), data.begin() + static_cast<std::ptrdiff_t>(s.offset + s.size));
}

bool parse(std::vector<uint8_t> bytes, Bank& out, std::string* err) {
    out = Bank();
    out.data = std::move(bytes);
    Reader r{out.data.data(), out.data.size()};
    auto fail = [&](const char* what) {
        if (err) *err = std::string(what) + " at byte " + std::to_string(r.o) + " of " + std::to_string(r.n);
        out = Bank();
        return false;
    };
    const uint32_t cues = r.count(12);
    if (!r.ok) return fail("not a sound bank: the cue count does not fit");
    for (uint32_t i = 0; i < cues; ++i) {
        const uint32_t hash = r.u32();
        Cue cue;
        if (!r.ok || !readCue(r, cue)) return fail("bad cue");
        out.cues[hash] = std::move(cue);
    }
    const uint32_t sounds = r.count(12);
    if (!r.ok) return fail("bad sound count");
    out.sounds.resize(sounds);
    for (Span& s : out.sounds) {
        const uint32_t a = r.u32(), b = r.u32(), c = r.u32();
        s.offset = r.o;
        s.size = a;
        r.skip(a);
        r.skip(static_cast<size_t>(b) + static_cast<size_t>(c));
        if (!r.ok) return fail("a sound runs past the end of the file");
    }
    return true;
}

const Choice* pickFrom(const Group& g, uint32_t& rng) {
    const int n = static_cast<int>(g.choices.size());
    if (n == 0) return nullptr;
    if (n == 1) return &g.choices[0];
    if (n == 2) return &g.choices[draw(rng) <= g.choices[0].weight ? 0 : 1];
    for (int tries = 0; tries < 32; ++tries) {
        const float x = draw(rng);
        float acc = 0;
        for (int i = 0; i < n; ++i) {
            acc += g.choices[static_cast<size_t>(i)].weight;
            if (x <= acc) {
                if (i == g.last) break;   // not the same line twice in a row: draw again
                g.last = i;
                return &g.choices[static_cast<size_t>(i)];
            }
        }
    }
    const int i = g.last == 0 ? 1 : 0;   // weights that never reach the draw: take the next one that was not just said
    g.last = i;
    return &g.choices[static_cast<size_t>(i)];
}

const Choice* pick(const Cue& cue, const std::function<bool(const foit::Chain&)>& holds, uint32_t& rng) {
    for (const Group& g : cue.groups) {
        if (g.hasChain && holds && !holds(g.chain)) continue;
        if (const Choice* c = pickFrom(g, rng)) return c;
    }
    return nullptr;
}

const Group* systemGroup(const Bank& bank, uint32_t soundHash) {
    for (const auto& kv : bank.cues)
        for (const Group& g : kv.second.groups) {
            if (!g.hasChain || g.chain.size() != 1) continue;
            const foit::ChainNode& n = g.chain.front();
            if (!n.boolean() || (n.op != foit::vm::op::TEq && n.op != foit::vm::op::TEq2)) continue;
            if (!n.a.isSlot() || (n.a.raw & 0xff) != kSoundSlot) continue;
            if ((n.c.desc & 0x24) != 0x24 || n.c.raw != soundHash) continue;   // the name, as a literal's raw bits
            return &g;
        }
    return nullptr;
}

bool findBankFile(const Vfs& vfs, const std::string& file, std::vector<uint8_t>* out, std::string* from, PackageCache& cache) {
    const std::string path = "characters/" + file;
    for (const std::string& p : {path, file}) {
        if (!out) {
            if (!vfs.exists(p)) continue;
        } else if (!vfs.read(p, *out) || out->empty()) {
            continue;
        }
        if (from) *from = p;
        return true;
    }
    const std::string want = normalizeKey(path), bare = normalizeKey(file);
    for (const std::string& pkg : vfs.listByExt(".gfs")) {
        auto it = cache.find(pkg);
        if (it == cache.end()) {
            gfs::Index idx;
            if (!gfs::readIndex(pkg, idx)) idx = gfs::Index();
            it = cache.emplace(pkg, std::move(idx)).first;
        }
        for (const gfs::Entry& e : it->second.entries) {
            const std::string have = normalizeKey(e.path);
            const bool match = have == want || have == bare ||
                               (have.size() > want.size() && have.compare(have.size() - want.size() - 1, std::string::npos, "/" + want) == 0);
            if (!match || e.size >= (256u << 20)) continue;
            if (out && !gfs::readEntry(pkg, e, *out)) continue;
            if (from) *from = pkg.substr(pkg.find_last_of("/\\") + 1) + ":" + e.path;
            return true;
        }
    }
    return false;
}

const Bank* BankCache::get(const Vfs& vfs, const std::string& file) {
    auto it = banks.find(file);
    if (it != banks.end()) return it->second.get();
    std::unique_ptr<Bank> b;
    std::vector<uint8_t> bytes;
    if (findBankFile(vfs, file, &bytes, nullptr, packages)) {
        b = std::make_unique<Bank>();
        if (!parse(std::move(bytes), *b)) b.reset();
    }
    return banks.emplace(file, std::move(b)).first->second.get();
}

bool parseSoundScript(const std::string& text, SoundScript& out) {
    out = SoundScript{};
    size_t at = 0;
    while (at < text.size()) {
        const size_t end = std::min(text.find('\n', at), text.size());
        const std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        auto trim = [](const std::string& s) {
            const size_t a = s.find_first_not_of(" \t\r\""), b = s.find_last_not_of(" \t\r\"");
            return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
        };
        std::string key = trim(line.substr(0, colon));
        for (char& c : key) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        const std::string value = trim(line.substr(colon + 1));
        if (key == "EVENT") out.event = value;
        else if (key == "SOUNDSLOT") out.slot = value;
        else if (key == "PAN") out.pan = std::clamp(std::atoi(value.c_str()), 0, 255);
    }
    return !out.slot.empty();
}

}  // namespace sndbank

namespace announcer {
namespace {
uint32_t line(const char* name) { return palfx::nameHash(name); }
// two of the game's lines whose names are not known (only their hashes are in the bank)
constexpr uint32_t kOtherIntro = 0xf8837a8eu, kOtherIntroGo = 0x72178500u;
}  // namespace

RoundLines roundLines(int round, bool singleRound, uint32_t draw) {
    if (singleRound) {
        if (draw % 1000 > 550) return {kOtherIntro, kOtherIntroGo};
        return {line("MatchIntro"), line("MatchStart")};
    }
    RoundLines r;
    if (round >= 1 && round <= 9) {
        const std::string n = "Round0" + std::to_string(round);
        r.card = line(n.c_str());
    }
    r.go = line("RoundAction");
    return r;
}

uint32_t ko(bool bothDown, bool winnerUntouched) {
    return line(bothDown ? "CutDoubleKO" : winnerUntouched ? "CutPerfect" : "CutNormal");
}

uint32_t timeOver() { return line("CutTimeOut"); }

uint32_t result(int code, int lifePct) {
    switch (code) {
        case 1:
        case 2:
            return line(lifePct >= 100 ? "VictoryPerfect" : "VictoryTimeOut");
        case 3:
            return line("VictoryDraw");
        case 4:
        case 5:
            if (lifePct >= 100) return line("VictoryPerfect");
            if (lifePct <= 10) return line("VictoryCloseCall");
            if (lifePct >= 85) return line("VictoryBig");
            return line(code == 4 ? "VictoryP1Generic" : "VictoryP2Generic");
        case 6:
            return line("VictoryDoubleKO");
        default:
            return 0;
    }
}
}  // namespace announcer
}  // namespace zengine
