#pragma once
#include "EngineContext.h"

/** ENGINE 2: additive bank of up to 256 rotating phasors. Every partial has its own drawn amplitude (A/B), tuning and phase. */
class SpectralEngine
{
public:
    static constexpr int kMax = 256;
    void start (uint32_t seed, bool resetPhase, const Arr::Table&, float phaseScatter);
    void render (const EngineContext&, const float* p, float note, float* L, float* R, int n);
    /** Amplitude of partial k (0-based) before level normalisation; shared with the GUI so the display shows the real spectrum.
     */
    static float partialAmp (const float* p, const Arr::Table&, int k, float hz, float animPhase);
    static float partialRatio (const float* p, const Arr::Table&, int k);

private:
    alignas (32) float re[kMax], im[kMax], cr[kMax], ci[kMax], aL[kMax] = {}, aR[kMax] = {}, dL[kMax], dR[kMax];
    int used = 0;
    float anim = 0;
    Rng rng { 1 };
};
