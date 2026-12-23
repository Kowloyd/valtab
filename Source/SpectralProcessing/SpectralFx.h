#pragma once
#include "Stft.h"

/** Global spectral processor. Mode order follows P::spectralNames. Reports N samples of latency while active. */
class SpectralFx
{
public:
    void prepare();
    void reset();
    void process (int mode, float amt, float param, float mix, double sr, float* L, float* R, int n);
    static constexpr int latency = Stft::N;

private:
    using Cx = Stft::Cx;
    void frame (int mode, float amt, float param, double sr, Cx* l, Cx* r);
    Stft stft;
    std::vector<float> dryL, dryR, mag[2], phase[2], tmp;
    int dw = 0, frames = 0, lastMode = 0;
    bool captured = false;
    int grown = 0;
    Rng rng { 17 };
    float fadeIn = 0;
};
