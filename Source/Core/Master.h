#pragma once
#include "Params.h"
#include "../Utilities/Dsp.h"

/** Three-band EQ/compressor, width, saturation, gain and zero-latency safety limiter. */
class MasterSection
{
public:
    void prepare (double s)
    {
        sr = (float)s;
        *this = MasterSection (s);
    }
    MasterSection() = default;
    explicit MasterSection (double s) : sr ((float)s) {}
    void process (const float* p, float* L, float* R, int n)
    {
        const float k1 = 1 - std::exp (-kTwoPi * 220 / sr), k2 = 1 - std::exp (-kTwoPi * 3200 / sr), comp = p[P::MComp],
                    at = 1 - std::exp (-1 / (0.008f * sr)), rel = 1 - std::exp (-1 / (0.12f * sr));
        const float g[3] = { dbToGain (p[P::MLow]), dbToGain (p[P::MMid]), dbToGain (p[P::MHigh]) }, width = p[P::Width],
                    sat = p[P::MSat], vol = p[P::Master] <= -59.9f ? 0 : dbToGain (p[P::Master]), sg = 1 + sat * 4,
                    sn = 1 / (1 + sat * 1.5f), lrel = 1 - std::exp (-1 / (0.09f * sr));
        const bool lim = p[P::Limiter] > 0.5f;
        float cg[3] = { 1, 1, 1 };
        if (comp > 1e-3f)
            for (int b = 0; b < 3; ++b)
            {
                const float db = 20 * std::log10 (env[b] + 1e-6f), over = std::max (0.0f, db + 26 + 6 * comp);
                cg[b] = dbToGain (-over * 0.72f * comp + comp * 7);
            }
        for (int i = 0; i < n; ++i)
        {
            float x[2] = { L[i], R[i] }, pk[3] = {};
            for (int c = 0; c < 2; ++c)
            {
                lo[c] += k1 * (x[c] - lo[c]);
                const float a = x[c] - lo[c];
                mi[c] += k2 * (a - mi[c]);
                const float band[3] = { lo[c], mi[c], a - mi[c] };
                x[c] = 0; // bands always add back to the input
                for (int b = 0; b < 3; ++b)
                {
                    pk[b] = std::max (pk[b], std::fabs (band[b]));
                    x[c] += band[b] * g[b] * cgz[b];
                }
            }
            for (int b = 0; b < 3; ++b)
            {
                env[b] += (pk[b] > env[b] ? at : rel) * (pk[b] - env[b]);
                cgz[b] += 0.002f * (cg[b] - cgz[b]);
            }
            const float m = 0.5f * (x[0] + x[1]), s = 0.5f * (x[0] - x[1]) * width;
            x[0] = m + s;
            x[1] = m - s;
            if (sat > 1e-3f)
                for (auto& v : x)
                    v = lerp (v, softclip (v * sg) * sn, std::min (1.0f, sat * 3));
            volz += 0.003f * (vol - volz);
            x[0] *= volz;
            x[1] *= volz;
            if (lim)
            {
                const float peak = std::max (std::fabs (x[0]), std::fabs (x[1])) * lg;
                if (peak > 0.97f)
                    lg *= 0.97f / peak;
                else
                    lg += lrel * (1 - lg) * 0.5f;
                x[0] *= lg;
                x[1] *= lg;
            }
            else
                lg = 1;
            L[i] = x[0];
            R[i] = x[1];
        }
    }
    float reduction() const { return lg; }

private:
    float sr = 48000, lo[2] = {}, mi[2] = {}, env[3] = {}, cgz[3] = { 1, 1, 1 }, volz = 0.5f, lg = 1;
};
