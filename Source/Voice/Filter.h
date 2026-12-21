#pragma once
#include "../Utilities/Dsp.h"

/** Stereo multi-mode filter. Coefficients are interpolated over the tick, so cutoff modulation does not step.
    Types follow P::filterNames. */
class Filter
{
public:
    static constexpr int kComb = 4096;
    void reset()
    {
        std::fill (&s[0][0], &s[0][0] + 16, 0.0f);
        std::fill (&comb[0][0], &comb[0][0] + 2 * kComb, 0.0f);
        w = 0;
        g0 = -1;
    }
    void process (int type, float cut, float res, float drive, float sr, float* L, float* R, int n)
    {
        if (type != lastType)
        {
            std::fill (&s[0][0], &s[0][0] + 16, 0.0f);
            if (type == 7)
                std::fill (&comb[0][0], &comb[0][0] + 2 * kComb, 0.0f);
            lastType = type;
            g0 = -1;
        }
        float* ch[2] = { L, R };
        if (drive > 1e-3f)
        {
            const float d = 1 + drive * drive * 15, m = 1 / std::sqrt (d) * (1 + 0.25f * drive);
            for (auto* x : ch)
                for (int i = 0; i < n; ++i)
                    x[i] = softclip (x[i] * d) * m * 1.15f;
        }
        if (type == 0)
            return;
        cut = clampv (cut, 20.0f, std::min (20000.0f, sr * 0.46f));
        res = clampv (res, 0.0f, 1.0f);
        if (type == 7)
        {
            combProcess (cut, res, sr, ch, n);
            return;
        }
        if (type == 8)
        {
            formant (cut, res, sr, ch, n);
            return;
        }
        const float g1 = std::tan (kPi * cut / sr);
        if (g0 < 0)
            g0 = g1;
        const float dg = (g1 - g0) / (float)n;
        if (type == 5)
        {
            const float fb = res * 4.1f; // tanh in the loop bounds self-oscillation
            for (int c = 0; c < 2; ++c)
            {
                float g = g0;
                auto* z = s[c];
                for (int i = 0; i < n; ++i)
                {
                    g += dg;
                    const float G = g / (1 + g);
                    float x = softclip (ch[c][i] * (1 + res * 0.8f) - fb * z[4]);
                    for (int k = 0; k < 4; ++k)
                    {
                        const float v = (x - z[k]) * G, y = v + z[k];
                        z[k] = y + v;
                        x = y;
                    }
                    z[4] = x;
                    ch[c][i] = x * (1 + res * 0.7f);
                }
            }
        }
        else
        {
            const float k = 2 - 1.96f * res;
            const int stages = type == 6 ? 2 : 1;
            for (int c = 0; c < 2; ++c)
                for (int st = 0; st < stages; ++st)
                {
                    float g = g0;
                    auto* z = s[c] + st * 2;
                    const float q = st == 1 ? 1.6f : k;
                    for (int i = 0; i < n; ++i)
                    {
                        g += dg;
                        const float a1 = 1 / (1 + g * (g + q)), v3 = ch[c][i] - z[1], v1 = a1 * z[0] + g * a1 * v3,
                                    v2 = z[1] + g * v1;
                        z[0] = 2 * v1 - z[0];
                        z[1] = 2 * v2 - z[1];
                        ch[c][i] = type == 2   ? ch[c][i] - q * v1 - v2
                                   : type == 3 ? v1 * std::max (q, 0.35f) * 1.4f
                                   : type == 4 ? ch[c][i] - q * v1
                                               : v2;
                    }
                }
        }
        g0 = g1;
        for (auto& row : s)
            for (auto& z : row)
                if (! (std::fabs (z) < 1e6f))
                    z = 0;
    }

private:
    void combProcess (float cut, float res, float sr, float** ch, int n)
    {
        const float d1 = clampv (sr / cut, 2.0f, (float)kComb - 4), fb = res * 0.985f, dry = 1 - 0.4f * res;
        if (g0 < 0)
            g0 = d1;
        const float dd = (d1 - g0) / (float)n;
        float d = g0;
        for (int i = 0; i < n; ++i)
        {
            d += dd;
            const int k = (int)d;
            const float t = d - (float)k;
            for (int c = 0; c < 2; ++c)
            {
                const float y = comb[c][(w - k) & (kComb - 1)] * (1 - t) + comb[c][(w - k - 1) & (kComb - 1)] * t;
                s[c][0] += 0.55f * (y - s[c][0]);
                const float o = softclip (ch[c][i] + fb * s[c][0]);
                comb[c][w] = o;
                ch[c][i] = o * dry;
            }
            w = (w + 1) & (kComb - 1);
        }
        g0 = d1;
    }
    void formant (float cut, float res, float sr, float** ch, int n)
    {
        static const float V[5][3] = {
            { 325, 700, 2530 }, { 450, 800, 2830 }, { 800, 1150, 2900 }, { 400, 1600, 2700 }, { 350, 2300, 3000 }
        }; // u o a e i
        const float p = clampv (std::log2 (cut / 100) / 7.4f, 0.0f, 0.9999f) * 4;
        const int v = (int)p;
        const float t = p - (float)v, q = 0.35f - 0.3f * res;
        float in[2][kTick];
        for (int c = 0; c < 2; ++c)
        {
            std::copy (ch[c], ch[c] + n, in[c]);
            std::fill (ch[c], ch[c] + n, 0.0f);
        }
        for (int k = 0; k < 3; ++k)
        {
            const float g = std::tan (kPi * std::min (lerp (V[v][k], V[v + 1][k], t), sr * 0.4f) / sr),
                        a1 = 1 / (1 + g * (g + q)), gain = (1.0f - 0.25f * (float)k) * q * (2 + 3 * res);
            for (int c = 0; c < 2; ++c)
            {
                auto* z = s[c] + k * 2;
                for (int i = 0; i < n; ++i)
                {
                    const float v3 = in[c][i] - z[1], v1 = a1 * z[0] + g * a1 * v3, v2 = z[1] + g * v1;
                    z[0] = 2 * v1 - z[0];
                    z[1] = 2 * v2 - z[1];
                    ch[c][i] += v1 * gain;
                }
            }
        }
    }
    float s[2][8] = {}, comb[2][kComb] = {}, g0 = -1;
    int w = 0, lastType = -1;
};
