#pragma once
#include "EngineContext.h"

/** ENGINE 3: granular cloud and sample player on imported or built-in audio. */
class TextureEngine
{
public:
    static constexpr int kGrains = 48;
    void start (uint32_t seed);
    void render (const EngineContext&, const float* p, float note, float* L, float* R, int n);
    bool finished() const { return done; } // one-shot reached its end
private:
    struct Grain
    {
        double pos = 0;
        float inc = 0, ph = 0, dph = 0, gl = 0, gr = 0, slope = 2;
        bool on = false;
    };
    Grain g[kGrains];
    float untilNext = 0, scan = 0, dir[8];
    double head[8];
    bool fresh = true, done = false;
    float fade = 0;
    Rng rng { 1 };
    int turn = 0;
    float gainZ = 0;
    void spawn (const EngineContext&, const Sample&, const float* p, float rate, float a, float b, float len, float gain);
};
