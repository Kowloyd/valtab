#pragma once
#include <juce_dsp/juce_dsp.h>
#include "../Utilities/Dsp.h"

/** Streaming STFT with sqrt-Hann analysis/synthesis windows and 75 % overlap. Latency = N samples. No allocation after prepare.
 */
class Stft
{
public:
    static constexpr int kOrder = 11, N = 1 << kOrder, H = N / 4, kBins = N / 2 + 1;
    using Cx = std::complex<float>;
    void prepare()
    {
        fft = std::make_unique<juce::dsp::FFT> (kOrder);
        win.resize (N);
        for (int i = 0; i < N; ++i)
            win[(size_t)i] = std::sqrt (0.5f - 0.5f * std::cos (kTwoPi * (float)i / N));
        for (auto& c : ch)
        {
            c.in.assign (N, 0);
            c.out.assign (N * 2, 0);
            c.buf.assign (N * 2, 0);
        }
        reset();
    }
    void reset()
    {
        for (auto& c : ch)
        {
            std::fill (c.in.begin(), c.in.end(), 0.0f);
            std::fill (c.out.begin(), c.out.end(), 0.0f);
        }
        w = 0;
        hop = 0;
    }
    /** fn (Cx* left, Cx* right) edits kBins bins in place. Output is the fully wet signal, delayed by N. */
    template <class Fn> void process (float* L, float* R, int n, Fn&& fn)
    {
        float* io[2] = { L, R };
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < 2; ++c)
            {
                auto& x = ch[c];
                x.in[(size_t)w] = io[c][i];
                io[c][i] = x.out[(size_t)hop];
            }
            w = (w + 1) & (N - 1);
            if (++hop == H)
            {
                hop = 0;
                for (auto& x : ch)
                {
                    std::fill (x.buf.begin(), x.buf.end(), 0.0f);
                    for (int k = 0; k < N; ++k)
                        x.buf[(size_t)k] = x.in[(size_t)((w + k) & (N - 1))] * win[(size_t)k];
                    fft->performRealOnlyForwardTransform (x.buf.data(), true);
                }
                fn (reinterpret_cast<Cx*> (ch[0].buf.data()), reinterpret_cast<Cx*> (ch[1].buf.data()));
                for (auto& x : ch)
                {
                    fft->performRealOnlyInverseTransform (x.buf.data());
                    auto& o = x.out;
                    std::copy (o.begin() + H, o.begin() + N, o.begin());
                    std::fill (o.begin() + N - H, o.begin() + N, 0.0f);
                    for (int k = 0; k < N; ++k)
                        o[(size_t)k] += x.buf[(size_t)k] * win[(size_t)k] * 0.5f;
                }
            }
        }
    }

private:
    struct Ch
    {
        std::vector<float> in, out, buf;
    } ch[2];
    std::vector<float> win;
    std::unique_ptr<juce::dsp::FFT> fft;
    int w = 0, hop = 0;
};
