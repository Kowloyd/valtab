#pragma once
#include "../SpectralProcessing/Stft.h"
#include "../Core/Params.h"

/** Impulse response split into 512-sample partitions, already transformed. Built on the worker thread. */
struct ImpulseResponse
{
    static constexpr int B = 512;
    int parts = 0;
    std::vector<std::complex<float>> spec[2];
    static std::unique_ptr<ImpulseResponse> make (float length, float tone, float density, double sr);
    /** From an impulse file: length trims it (with a fade), tone darkens it, width scales the side signal. At most 3.9 s. */
    static std::unique_ptr<ImpulseResponse> fromAudio (const juce::AudioBuffer<float>&, double fileRate, float length, float tone, float width, double sr);
    static std::unique_ptr<ImpulseResponse> partition (std::vector<float> (&h)[2], int n);
};
struct FxShared
{
    double sr = 48000;
    float bpm = 120;
    int quality = 1;
};

/** One insert effect. All 19 algorithms share preallocated memory, so switching type never allocates on the audio thread. */
class FxSlot
{
public:
    void prepare (double sr, bool global);
    void reset();
    void process (const FxShared&, const float* p, const ImpulseResponse* ir, float* L, float* R, int n); // p -> FxOn..Fx3
private:
    using Cx = std::complex<float>;
    void distort (int type, float a, float b, float c, float* L, float* R, int n);
    void modDelay (int type, float a, float b, float c, float* L, float* R, int n);
    void reverb (int type, float a, float b, float c, float* L, float* R, int n);
    void convolve (const ImpulseResponse&, float* L, float* R, int n);
    float rd (int c, float d) const
    {
        const int k = (int)d;
        const float t = d - (float)k;
        return line[c][(size_t)((lw - k) & lmask)] * (1 - t) + line[c][(size_t)((lw - k - 1) & lmask)] * t;
    }
    void wr (float l, float r)
    {
        lw = (lw + 1) & lmask;
        line[0][(size_t)lw] = l;
        line[1][(size_t)lw] = r;
    }
    float sr = 48000;
    bool global = false;
    int lastType = -1;
    float fade = 1, mixZ = 0, dz = 0;
    std::vector<float> line[2];
    int lw = 0, lmask = 0;
    std::vector<float> fdn[8];
    int fw = 0, fmask = 0;
    float z[16] = {}, z2[8] = {}, lfoPh = 0, ap[2][12] = {}, dcX[2] = {}, dcY[2] = {};
    Rng rng { 3 };
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    struct Gr
    {
        float pos = 0, ph = 1, dph = 0, gl = 0, gr = 0, inc = 1;
    } gr[12];
    float nextGr = 0;
    int warm = 0;
    Stft stft;
    std::vector<Cx> hist[2];
    int hw = 0;
    std::vector<Cx> fdl[2];
    std::vector<float> cin[2], cout[2], cbuf;
    std::unique_ptr<juce::dsp::FFT> cfft;
    int cpos = 0, cp = 0;
};
