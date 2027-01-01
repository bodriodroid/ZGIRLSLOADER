#pragma once
// fireworks.h - the New Year show on the title screen and the main menu (0.1.0.1-Dev).
// All of it is generated here (no art or sound files): rockets climb from the bottom, burst into spheres, rings, golden willows and
// crackling sparks, and now and then one writes the year.  Positions are 640 x 360 canvas units; draw() adds light on top of what
// is already on screen.
#include <SDL.h>

#include <cstdint>
#include <vector>

namespace zengine {
namespace menu {

class Fireworks {
public:
    // What went off during a step, for the sound.
    struct Events {
        int launches = 0, bursts = 0, crackles = 0;
    };

    Fireworks() = default;
    ~Fireworks() { release(); }
    Fireworks(const Fireworks&) = delete;
    Fireworks& operator=(const Fireworks&) = delete;

    Events step(int dtMs);
    // The title screen has its logo in the middle: the bursts keep to the sides there.
    void keepToSides(bool on) { sidesOnly_ = on; }
    void draw(SDL_Renderer* r);
    void release();   // drops the spark texture (the renderer must still be alive)

    // 16-bit mono .wav data of the three noises (a whistle on the way up, the boom, the crackle).
    static std::vector<uint8_t> whistleWav();
    static std::vector<uint8_t> boomWav();
    static std::vector<uint8_t> crackleWav();

private:
    struct Spark {
        float x, y, vx, vy;
        float life, maxLife;
        float drag;       // speed lost per second (exponential)
        float gravity;    // pull, once `hold` is over
        float hold;       // seconds without gravity (the written year hangs for a moment)
        float size;
        float tail;       // seconds of motion the streak reaches back over
        uint8_t r, g, b;
        bool twinkle, crackle;
    };
    struct Rocket {
        float x, y, vx, vy;
        float ember;      // seconds until the next spark of the trail
        int kind;
        int colour;
    };
    struct Flash {
        float x, y, life;
        uint8_t r, g, b;
    };

    float rnd();                       // 0..1
    float rnd(float a, float b);
    void launch();
    void burst(const Rocket& k, Events& ev);
    void writeYear(float cx, float cy);
    void prewarm();   // the sky is already busy when the menu first appears
    void add(const Spark& s);
    bool makeTexture(SDL_Renderer* r);
    void quad(float x0, float y0, float x1, float y1, float w, SDL_Color head, SDL_Color tail);

    std::vector<Spark> sparks_, born_;   // born_: sparks made while the list is being walked (crackles)
    std::vector<Rocket> rockets_;
    std::vector<Flash> flashes_;
    std::vector<SDL_Vertex> verts_;
    std::vector<int> indices_;
    SDL_Texture* spot_ = nullptr;
    SDL_Renderer* spotRenderer_ = nullptr;
    uint32_t rng_ = 20270101u;
    float nextLaunch_ = 0.15f;
    float clock_ = 0;
    int launched_ = 0;
    bool sidesOnly_ = false, warm_ = false;
};

}  // namespace menu
}  // namespace zengine
