#pragma once
#include "EngineContext.h"

/** ENGINE 4: ten procedural oscillators followed by a deformation chain
    (warp > phase distortion > algorithm > fold > ring > AM > bits > sample-rate reduction). Runs oversampled. */
class MutationEngine
{
public:
    void start (uint32_t seed, bool resetPhase);
    void render (const EngineContext&, const float* p, float note, float* L, float* R, int n);
    /** One cycle without time-varying chaos, for display and for "print to wavetable". */
    static void drawCycle (const float* p, float* out, int n);

private:
    struct Uv
    {
        float ph = 0, mod = 0, fb = 0, chX = 0.37f, chOut = 0, chPrev = 0, hold = 0, holdPh = 0;
    };
    struct Shape
    {
        float amt, pd, warp, fold, ring, am, bits, srr, chaos;
        float h[6], a[6], q[6];
    };
    static void prepareShape (const float* p, Shape&);
    static float shape (int algo, const Shape&, Uv&, float ph, float chaos, Rng&);
    Uv v[8];
    HalfDecimator dl[2], dr[2];
    Shape last {};
    float dcx[2] = {}, dcy[2] = {};
    bool fresh = true;
    Rng rng { 1 };
};
