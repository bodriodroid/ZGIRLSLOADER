// fireworks.cpp - see fireworks.h.
#include "fireworks.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace zengine {
namespace menu {

namespace {

constexpr float kTau = 6.28318530718f;
constexpr float kRocketGravity = 200.0f;
constexpr size_t kMaxSparks = 1400;   // plenty for a busy sky, cheap for a handheld

struct Rgb {
    uint8_t r, g, b;
};
constexpr Rgb kPalette[] = {
    {255, 196, 70},    // gold
    {255, 66, 66},     // red
    {90, 255, 120},    // green
    {80, 196, 255},    // sky
    {255, 88, 214},    // pink
    {255, 244, 226},   // white
    {255, 134, 40},    // orange
    {172, 118, 255},   // violet
};
constexpr int kColours = static_cast<int>(sizeof kPalette / sizeof kPalette[0]);

enum Kind { kPeony = 0, kRing, kWillow, kTwoColour, kCrackle, kYear };

// 5 x 7 digits for the written year, one byte per row, bit 4 = left column
struct Glyph {
    char c;
    uint8_t row[7];
};
constexpr Glyph kDigits[] = {
    {'0', {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}},
    {'2', {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}},
    {'7', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}},
};
constexpr const char* kYearText = "2027";

// ---- the noises -------------------------------------------------------------------------------------------------------------------
constexpr int kRate = 22050;

void put16(std::vector<uint8_t>& out, uint16_t v) {
    out.push_back(static_cast<uint8_t>(v & 0xFF));
    out.push_back(static_cast<uint8_t>(v >> 8));
}
void put32(std::vector<uint8_t>& out, uint32_t v) {
    put16(out, static_cast<uint16_t>(v & 0xFFFF));
    put16(out, static_cast<uint16_t>(v >> 16));
}

// samples in -1..1 -> a mono 16-bit PCM .wav
std::vector<uint8_t> wavOf(const std::vector<float>& s) {
    std::vector<uint8_t> out;
    const uint32_t data = static_cast<uint32_t>(s.size() * 2);
    out.reserve(44 + data);
    const auto tag = [&](const char* t) { out.insert(out.end(), t, t + 4); };
    tag("RIFF");
    put32(out, 36 + data);
    tag("WAVE");
    tag("fmt ");
    put32(out, 16);
    put16(out, 1);   // PCM
    put16(out, 1);   // mono
    put32(out, kRate);
    put32(out, kRate * 2);
    put16(out, 2);
    put16(out, 16);
    tag("data");
    put32(out, data);
    for (const float v : s) put16(out, static_cast<uint16_t>(static_cast<int16_t>(std::clamp(v, -1.0f, 1.0f) * 32000.0f)));
    return out;
}

float noise(uint32_t& state) {   // -1..1
    state = state * 1664525u + 1013904223u;
    return static_cast<float>(state >> 8) / static_cast<float>(0x00FFFFFF) * 2.0f - 1.0f;
}

}  // namespace

std::vector<uint8_t> Fireworks::whistleWav() {
    std::vector<float> s(kRate * 7 / 10);
    float phase = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = static_cast<float>(i) / kRate, k = static_cast<float>(i) / static_cast<float>(s.size());
        const float hz = 700.0f + 1300.0f * k + 40.0f * std::sin(kTau * 11.0f * t);
        phase += kTau * hz / kRate;
        const float env = std::min(1.0f, t * 12.0f) * (1.0f - k) * (1.0f - k);
        s[i] = 0.5f * env * std::sin(phase);
    }
    return wavOf(s);
}

std::vector<uint8_t> Fireworks::boomWav() {
    std::vector<float> s(kRate * 9 / 10);
    uint32_t state = 0x5EED;
    float low = 0, low2 = 0, phase = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        const float t = static_cast<float>(i) / kRate;
        low += 0.09f * (noise(state) - low);   // two gentle low passes: the rumble
        low2 += 0.16f * (low - low2);
        phase += kTau * (46.0f + 70.0f * std::exp(-t * 14.0f)) / kRate;   // the thump drops in pitch
        const float fade = std::min(1.0f, static_cast<float>(s.size() - i) / (kRate * 0.1f));
        s[i] = 0.88f * fade * (std::min(1.0f, t * 400.0f)) * (2.6f * low2 * std::exp(-t * 4.6f) + 0.75f * std::sin(phase) * std::exp(-t * 7.0f));
    }
    return wavOf(s);
}

std::vector<uint8_t> Fireworks::crackleWav() {
    std::vector<float> s(kRate * 6 / 10);
    uint32_t state = 0xC4AC;
    float click = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        const float k = static_cast<float>(i) / static_cast<float>(s.size());
        if (noise(state) > 0.994f) click = noise(state);   // a few sharp snaps, fewer and quieter towards the end
        s[i] = click * (1.0f - k) * (1.0f - k) * 0.8f;
        click *= 0.90f;
    }
    return wavOf(s);
}

float Fireworks::rnd() {
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    return static_cast<float>(rng_ & 0x00FFFFFF) / static_cast<float>(0x01000000);
}
float Fireworks::rnd(float a, float b) { return a + (b - a) * rnd(); }

void Fireworks::add(const Spark& s) {
    if (sparks_.size() < kMaxSparks) sparks_.push_back(s);
}

void Fireworks::launch() {
    Rocket k;
    const int nth = launched_++;
    // the third rocket and then every tenth one writes the year
    k.kind = (nth % 10 == 2) ? kYear : static_cast<int>(rnd() * 5.0f) % 5;
    const float apex = k.kind == kYear ? rnd(66.0f, 100.0f) : rnd(44.0f, 150.0f);
    const float startY = 366.0f;
    float apexX = k.kind == kYear ? rnd(170.0f, 300.0f) : rnd(50.0f, 590.0f);
    if (sidesOnly_) {   // beside the logo
        apexX = rnd(0.0f, 1.0f) < 0.5f ? rnd(46.0f, 130.0f) : rnd(510.0f, 594.0f);
        if (k.kind == kYear) k.kind = kPeony;
    }
    k.x = std::clamp(apexX + rnd(-70.0f, 70.0f), 30.0f, 610.0f);
    k.y = startY;
    k.vy = -std::sqrt(2.0f * kRocketGravity * (startY - apex));
    k.vx = (apexX - k.x) / (-k.vy / kRocketGravity);
    k.ember = 0;
    k.colour = static_cast<int>(rnd() * kColours) % kColours;
    rockets_.push_back(k);
}

void Fireworks::writeYear(float cx, float cy) {
    constexpr float kPitch = 6.2f, kGap = 9.0f, kDrag = 4.2f;
    const int letters = 4;
    const float width = letters * 4 * kPitch + (letters - 1) * (kPitch + kGap);
    float left = cx - width * 0.5f;
    for (int n = 0; n < letters; ++n) {
        const Glyph* g = nullptr;
        for (const Glyph& d : kDigits)
            if (d.c == kYearText[n]) g = &d;
        if (!g) continue;
        for (int row = 0; row < 7; ++row)
            for (int col = 0; col < 5; ++col) {
                if (!(g->row[row] & (0x10 >> col))) continue;
                for (int twin = 0; twin < 2; ++twin) {
                    const float tx = left + col * kPitch + rnd(-1.4f, 1.4f), ty = cy + (row - 3) * kPitch + rnd(-1.4f, 1.4f);
                    Spark s{};
                    s.x = cx;
                    s.y = cy;
                    s.drag = kDrag;
                    s.vx = (tx - cx) * kDrag;   // with this drag the spark ends up on its spot of the digit
                    s.vy = (ty - cy) * kDrag;
                    s.maxLife = s.life = rnd(2.1f, 2.7f);
                    s.hold = 1.3f;
                    s.gravity = 34.0f;
                    s.size = twin ? 4.6f : 5.6f;
                    s.tail = 0.035f;
                    s.r = 255;
                    s.g = twin ? 232 : 190;
                    s.b = twin ? 160 : 60;
                    s.twinkle = twin == 1;
                    add(s);
                }
            }
        left += 4 * kPitch + kPitch + kGap;
    }
}

void Fireworks::burst(const Rocket& k, Events& ev) {
    ++ev.bursts;
    const Rgb c = kPalette[k.colour], c2 = kPalette[(k.colour + 2 + static_cast<int>(rnd() * 4.0f)) % kColours];
    flashes_.push_back(Flash{k.x, k.y, 0.32f, c.r, c.g, c.b});
    if (k.kind == kYear) {
        writeYear(k.x, k.y);
        return;
    }
    const float scale = rnd(0.9f, 1.35f);
    const int count = k.kind == kRing ? 52 : k.kind == kWillow ? 70 : k.kind == kCrackle ? 56 : 92;
    const float tilt = rnd(0.25f, 0.8f), turn = rnd(0.0f, kTau);   // the ring seen at a slant
    for (int i = 0; i < count; ++i) {
        float dx, dy;
        if (k.kind == kRing) {
            const float a = kTau * static_cast<float>(i) / static_cast<float>(count);
            const float ex = std::cos(a), ey = std::sin(a) * tilt;
            dx = ex * std::cos(turn) - ey * std::sin(turn);
            dy = ex * std::sin(turn) + ey * std::cos(turn);
        } else {   // a point of a sphere seen from the front
            const float z = rnd(-1.0f, 1.0f), a = rnd(0.0f, kTau), flat = std::sqrt(std::max(0.0f, 1.0f - z * z));
            dx = flat * std::cos(a);
            dy = flat * std::sin(a);
        }
        Spark s{};
        s.x = k.x;
        s.y = k.y;
        const Rgb col = (k.kind == kTwoColour && i % 2) ? c2 : c;
        s.r = col.r;
        s.g = col.g;
        s.b = col.b;
        float speed = 190.0f * scale * rnd(0.86f, 1.0f);
        s.drag = 2.1f;
        s.gravity = 46.0f;
        s.size = 6.4f;
        s.tail = 0.06f;
        s.maxLife = s.life = rnd(1.15f, 1.6f);
        switch (k.kind) {
            case kWillow:
                speed = 150.0f * scale * rnd(0.45f, 1.0f);
                s.r = 255, s.g = 190, s.b = 76;
                s.drag = 1.5f;
                s.gravity = 62.0f;
                s.size = 4.4f;
                s.tail = 0.16f;
                s.maxLife = s.life = rnd(1.9f, 2.6f);
                s.twinkle = true;
                break;
            case kCrackle:
                speed = 160.0f * scale * rnd(0.5f, 1.0f);
                s.maxLife = s.life = rnd(0.7f, 1.05f);
                s.crackle = true;
                break;
            case kRing: speed = 200.0f * scale; break;
            default: s.twinkle = i % 5 == 0; break;
        }
        s.vx = dx * speed;
        s.vy = dy * speed;
        add(s);
    }
    // a white heart in the middle of the spheres
    if (k.kind == kPeony || k.kind == kTwoColour)
        for (int i = 0; i < 18; ++i) {
            const float a = rnd(0.0f, kTau), speed = rnd(20.0f, 70.0f) * scale;
            Spark s{};
            s.x = k.x;
            s.y = k.y;
            s.vx = std::cos(a) * speed;
            s.vy = std::sin(a) * speed;
            s.maxLife = s.life = rnd(0.5f, 0.9f);
            s.drag = 2.4f;
            s.gravity = 30.0f;
            s.size = 4.4f;
            s.tail = 0.03f;
            s.r = 255, s.g = 244, s.b = 214;
            s.twinkle = true;
            add(s);
        }
}

void Fireworks::prewarm() {
    warm_ = true;
    for (int i = 0; i < 150; ++i) step(16);   // two and a half seconds, without a sound
}

Fireworks::Events Fireworks::step(int dtMs) {
    if (!warm_) prewarm();
    Events ev;
    const float dt = static_cast<float>(std::clamp(dtMs, 0, 50)) / 1000.0f;   // a stall does not turn into a jump
    clock_ += dt;
    nextLaunch_ -= dt;
    if (nextLaunch_ <= 0) {
        launch();
        ++ev.launches;
        nextLaunch_ += rnd(0.30f, 0.80f);
        if (launched_ > 3 && rnd() < 0.16f) {   // now and then a volley
            launch();
            launch();
        }
    }
    for (size_t i = 0; i < rockets_.size();) {
        Rocket& k = rockets_[i];
        k.vy += kRocketGravity * dt;
        k.x += k.vx * dt;
        k.y += k.vy * dt;
        k.ember -= dt;
        while (k.ember <= 0) {
            k.ember += 0.014f;
            Spark s{};
            s.x = k.x + rnd(-1.0f, 1.0f);
            s.y = k.y + rnd(-1.0f, 1.0f);
            s.vx = rnd(-14.0f, 14.0f);
            s.vy = rnd(6.0f, 40.0f);
            s.maxLife = s.life = rnd(0.18f, 0.42f);
            s.drag = 2.0f;
            s.gravity = 40.0f;
            s.size = 3.0f;
            s.tail = 0.02f;
            s.r = 255, s.g = 208, s.b = 128;
            s.twinkle = true;
            add(s);
        }
        if (k.vy > -22.0f) {
            burst(k, ev);
            rockets_[i] = rockets_.back();
            rockets_.pop_back();
        } else {
            ++i;
        }
    }
    born_.clear();
    for (size_t i = 0; i < sparks_.size();) {
        Spark& s = sparks_[i];
        s.life -= dt;
        if (s.life <= 0) {
            if (s.crackle) {
                if (rnd() < 0.06f) ++ev.crackles;
                for (int n = 0; n < 2; ++n) {
                    Spark c{};
                    c.x = s.x;
                    c.y = s.y;
                    c.vx = rnd(-55.0f, 55.0f);
                    c.vy = rnd(-55.0f, 55.0f);
                    c.maxLife = c.life = rnd(0.12f, 0.34f);
                    c.drag = 3.0f;
                    c.gravity = 30.0f;
                    c.size = 3.4f;
                    c.tail = 0.01f;
                    c.r = 255, c.g = 250, c.b = 230;
                    c.twinkle = true;
                    born_.push_back(c);
                }
            }
            sparks_[i] = sparks_.back();
            sparks_.pop_back();
            continue;
        }
        const float keep = std::exp(-s.drag * dt);
        s.vx *= keep;
        s.vy *= keep;
        if (s.hold > 0) s.hold -= dt;
        else s.vy += s.gravity * dt;
        s.x += s.vx * dt;
        s.y += s.vy * dt;
        ++i;
    }
    for (const Spark& s : born_) add(s);
    for (size_t i = 0; i < flashes_.size();) {
        flashes_[i].life -= dt;
        if (flashes_[i].life <= 0) {
            flashes_[i] = flashes_.back();
            flashes_.pop_back();
        } else {
            ++i;
        }
    }
    return ev;
}

bool Fireworks::makeTexture(SDL_Renderer* r) {
    if (spot_ && spotRenderer_ == r) return true;
    release();
    constexpr int kSide = 32;
    std::vector<uint8_t> px(static_cast<size_t>(kSide) * kSide * 4, 255);
    for (int y = 0; y < kSide; ++y)
        for (int x = 0; x < kSide; ++x) {
            const float dx = (x + 0.5f) / kSide * 2.0f - 1.0f, dy = (y + 0.5f) / kSide * 2.0f - 1.0f;
            const float d = std::sqrt(dx * dx + dy * dy);
            const float glow = std::max(0.0f, 1.0f - d), core = std::clamp((0.42f - d) * 4.0f, 0.0f, 1.0f);
            px[(static_cast<size_t>(y) * kSide + x) * 4 + 3] = static_cast<uint8_t>(std::min(1.0f, glow * glow * 0.8f + core * 0.6f) * 255.0f);
        }
    spot_ = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, kSide, kSide);
    if (!spot_) return false;
    SDL_UpdateTexture(spot_, nullptr, px.data(), kSide * 4);
    SDL_SetTextureBlendMode(spot_, SDL_BLENDMODE_ADD);
    SDL_SetTextureScaleMode(spot_, SDL_ScaleModeLinear);
    spotRenderer_ = r;
    return true;
}

void Fireworks::release() {
    if (spot_) SDL_DestroyTexture(spot_);
    spot_ = nullptr;
    spotRenderer_ = nullptr;
}

// A soft streak from (x0,y0), the head, to (x1,y1), the tail: the round spot stretched over the segment.
void Fireworks::quad(float x0, float y0, float x1, float y1, float w, SDL_Color head, SDL_Color tail) {
    float dx = x1 - x0, dy = y1 - y0;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.01f) dx = 1.0f, dy = 0.0f;
    else dx /= len, dy /= len;
    const float h = w * 0.5f, ax = x0 - dx * h, ay = y0 - dy * h, bx = x1 + dx * h, by = y1 + dy * h;
    const float nx = -dy * h, ny = dx * h;
    const int base = static_cast<int>(verts_.size());
    verts_.push_back(SDL_Vertex{SDL_FPoint{ax + nx, ay + ny}, head, SDL_FPoint{0, 0}});
    verts_.push_back(SDL_Vertex{SDL_FPoint{ax - nx, ay - ny}, head, SDL_FPoint{0, 1}});
    verts_.push_back(SDL_Vertex{SDL_FPoint{bx - nx, by - ny}, tail, SDL_FPoint{1, 1}});
    verts_.push_back(SDL_Vertex{SDL_FPoint{bx + nx, by + ny}, tail, SDL_FPoint{1, 0}});
    for (const int k : {0, 1, 2, 0, 2, 3}) indices_.push_back(base + k);
}

void Fireworks::draw(SDL_Renderer* r) {
    if (!r || !makeTexture(r)) return;
    verts_.clear();
    indices_.clear();
    for (const Flash& f : flashes_) {   // the sky lights up for a moment around each burst
        const float k = f.life / 0.32f;
        const SDL_Color c{f.r, f.g, f.b, static_cast<uint8_t>(70.0f * k * k)};
        quad(f.x, f.y, f.x + 0.5f, f.y, 150.0f, c, c);
    }
    for (const Spark& s : sparks_) {
        float a = std::min(1.0f, s.life / s.maxLife * 2.2f);
        if (s.twinkle && s.life < s.maxLife * 0.6f) a *= 0.35f + 0.65f * std::fabs(std::sin(clock_ * 37.0f + s.x * 0.7f + s.y * 1.3f));
        const float size = s.size * (0.65f + 0.35f * std::min(1.0f, s.life / s.maxLife * 2.0f));
        const SDL_Color head{s.r, s.g, s.b, static_cast<uint8_t>(a * 255.0f)}, tail{s.r, s.g, s.b, static_cast<uint8_t>(a * 90.0f)};
        quad(s.x, s.y, s.x - s.vx * s.tail, s.y - s.vy * s.tail, size, head, tail);
        if (s.size > 5.0f) {   // the big ones carry a halo
            const SDL_Color halo{s.r, s.g, s.b, static_cast<uint8_t>(a * 46.0f)};
            quad(s.x, s.y, s.x + 0.5f, s.y, size * 2.6f, halo, halo);
        }
    }
    for (const Rocket& k : rockets_) {
        const SDL_Color head{255, 244, 214, 255}, tail{255, 180, 90, 0};
        quad(k.x, k.y, k.x - k.vx * 0.09f, k.y - k.vy * 0.09f, 5.0f, head, tail);
    }
    if (!verts_.empty())
        SDL_RenderGeometry(r, spot_, verts_.data(), static_cast<int>(verts_.size()), indices_.data(), static_cast<int>(indices_.size()));
}

}  // namespace menu
}  // namespace zengine
