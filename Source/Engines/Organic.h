#pragma once
#include "EngineContext.h"

/** ENGINE 1: two band-limited wavetable oscillators with PM / FM / ring interaction, hard sync, sub, noise and unison. */
class OrganicEngine
{
public:
    void start (uint32_t seed, bool resetPhase);
    /** p = voice parameter vector, note = MIDI note incl. bends. Writes (does not add) n <= kTick stereo samples. */
    void render (const EngineContext&, const float* p, float note, float* L, float* R, int n);

private:
    struct Osc
    {
        float ph[8] = {};
        float pos = 0, lvl = 0;
    } o1, o2;
    float y2z[8] = {}, carryZ[8] = {}, sub = 0, nz = 0, lastFm = 0, lastSub = 0, lastNoise = 0;
    bool fresh = true;
    Rng rng { 1 };
};
