#include "SpectralFx.h"
void SpectralFx::prepare()
{
    stft.prepare();
    dryL.assign (Stft::N, 0);
    dryR.assign (Stft::N, 0);
    for (int c = 0; c < 2; ++c)
    {
        mag[c].assign (Stft::kBins, 0);
        phase[c].assign (Stft::kBins, 0);
    }
    tmp.assign (Stft::kBins, 0);
    reset();
}
void SpectralFx::reset()
{
    stft.reset();
    std::fill (dryL.begin(), dryL.end(), 0.0f);
    std::fill (dryR.begin(), dryR.end(), 0.0f);
    for (auto& m : mag)
        std::fill (m.begin(), m.end(), 0.0f);
    captured = false;
    grown = 0;
    fadeIn = 0;
}
void SpectralFx::process (int mode, float amt, float param, float mix, double sr, float* L, float* R, int n)
{
    if (mode == 0)
    {
        if (lastMode != 0)
            reset();
        lastMode = 0;
        return;
    }
    if (mode != lastMode)
    {
        captured = false;
        grown = 0;
        lastMode = mode;
    }
    float dl[kTick], dr[kTick];
    for (int i = 0; i < n; ++i)
    {
        dl[i] = dryL[(size_t)dw];
        dr[i] = dryR[(size_t)dw];
        dryL[(size_t)dw] = L[i];
        dryR[(size_t)dw] = R[i];
        dw = (dw + 1) & (Stft::N - 1);
    }
    stft.process (L, R, n, [&] (Cx* l, Cx* r) { frame (mode, amt, param, sr, l, r); });
    for (int i = 0; i < n; ++i)
    {
        L[i] = lerp (dl[i], L[i], mix);
        R[i] = lerp (dr[i], R[i], mix);
    }
}
void SpectralFx::frame (int mode, float amt, float prm, double sr, Cx* l, Cx* r)
{
    constexpr int B = Stft::kBins;
    Cx* ch[2] = { l, r };
    ++frames;
    const float binHz = (float)sr / Stft::N;
    float energy = 0;
    for (int k = 0; k < B; ++k)
        energy += std::norm (l[k]) + std::norm (r[k]);
    for (int c = 0; c < 2; ++c)
    {
        auto* x = ch[c];
        auto& m = mag[c];
        auto& ph = phase[c];
        switch (mode)
        {
        case 1: // Freeze: holds a magnitude snapshot, advances phases; amount = hold strength, character = drift
        {
            const float hold = amt > 0.98f ? 1.0f : 1 - std::pow (1 - amt, 2.0f) * 0.5f;
            // For about 0.4 s after the first sound the snapshot keeps the loudest value per bin, so a slow attack is not frozen silent.
            const bool growing = captured && grown < 40;
            for (int k = 0; k < B; ++k)
            {
                const float a = std::abs (x[k]);
                m[(size_t)k] =
                    (! captured && energy > 1e-3f) ? a
                    : growing                      ? std::max (a, m[(size_t)k])
                                                   : (a > m[(size_t)k] && amt < 0.98f ? a : lerp (a, m[(size_t)k], hold));
                ph[(size_t)k] += 0.25f * (float)k + prm * 0.08f * rng.bi();
                ph[(size_t)k] -= std::floor (ph[(size_t)k]);
                x[k] = Cx (sin01 (ph[(size_t)k] + 0.25f), sin01 (ph[(size_t)k])) * m[(size_t)k];
            }
            break;
        }
        case 2: // Blur: magnitudes smeared over time (amount) and frequency (character)
        {
            const float t = 0.98f * std::sqrt (amt);
            const int w = (int)(prm * 24);
            for (int k = 0; k < B; ++k)
                m[(size_t)k] = lerp (std::abs (x[k]), m[(size_t)k], t);
            float run = 0;
            for (int k = 0; k <= w && k < B; ++k)
                run += m[(size_t)k];
            for (int k = 0; k < B; ++k)
            {
                const int hi = k + w, lo = k - w;
                if (k > 0)
                {
                    if (hi < B)
                        run += m[(size_t)hi];
                    if (lo - 1 >= 0)
                        run -= m[(size_t)(lo - 1)];
                }
                const int cnt = std::min (hi, B - 1) - std::max (lo, 0) + 1;
                const float a = std::max (0.0f, run / (float)cnt) * std::sqrt ((float)cnt),
                            p0 = std::arg (x[k]) + amt * rng.bi() * 1.2f;
                x[k] = std::polar (a, p0);
            }
            break;
        }
        case 3: // Shatter: groups of bins are dropped or displaced, new pattern every few frames
        {
            const int w = 4 + (int)(prm * 60);
            const uint32_t t = (uint32_t)(frames / (2 + (int)(6 * (1 - amt))));
            std::array<Cx, B> y {};
            for (int k = 0; k < B; ++k)
            {
                const uint32_t g = (uint32_t)(k / w);
                const float h = hash01 (g + 1, t);
                if (h < amt * 0.55f)
                    continue;
                const int d = h > 1 - amt * 0.4f ? (int)((hash01 (g, t + 91) - 0.5f) * 4) * w : 0;
                const int q = k + d;
                if (q > 0 && q < B)
                    y[(size_t)q] += x[k];
            }
            std::copy (y.begin(), y.end(), x);
            break;
        }
        case 4: // Shift: linear shift in Hz, phase advanced to stay coherent
        {
            const float hz = (amt * 2 - 1) * std::abs (amt * 2 - 1) * 2000 * (0.1f + 0.9f * prm);
            const int d = (int)std::lround (hz / binHz);
            std::array<Cx, B> y {};
            ph[0] += 0.25f * (float)d;
            ph[0] -= std::floor (ph[0]);
            const Cx rot (sin01 (ph[0] + 0.25f), sin01 (ph[0]));
            for (int k = 0; k < B; ++k)
            {
                const int q = k - d;
                if (q > 0 && q < B)
                    y[(size_t)k] = x[q] * rot;
            }
            std::copy (y.begin(), y.end(), x);
            break;
        }
        case 5: // Stretch: warps the frequency axis around a pivot, making harmonics inharmonic
        {
            const float e = std::exp2 ((amt * 2 - 1) * 0.6f), pv = std::max (2.0f, (60 + prm * 1500) / binHz);
            for (int k = 0; k < B; ++k)
                tmp[(size_t)k] = std::abs (x[k]);
            for (int k = 1; k < B; ++k)
            {
                const float q = pv * std::pow ((float)k / pv, 1 / e);
                const int i = (int)q;
                const float a = i < B - 1 ? lerp (tmp[(size_t)i], tmp[(size_t)i + 1], q - (float)i) : 0;
                ph[(size_t)k] += 0.25f * (float)k;
                ph[(size_t)k] -= std::floor (ph[(size_t)k]);
                x[k] = std::polar (a, std::arg (x[k]) * 0.0f + ph[(size_t)k] * kTwoPi);
            }
            x[0] = 0;
            break;
        }
        case 6: // Gate: keeps bins above a threshold relative to the frame maximum; character = tilt towards highs
        {
            float pk = 1e-9f;
            for (int k = 1; k < B; ++k)
                pk = std::max (pk, std::abs (x[k]));
            const float th = pk * std::pow (10.0f, -3.2f * (1 - amt));
            for (int k = 0; k < B; ++k)
            {
                const float a = std::abs (x[k]) * std::pow (1 + (float)k * 0.05f, prm),
                            g = clampv ((a / th - 0.7f) * 2.5f, 0.0f, 1.0f);
                m[(size_t)k] = std::max (g, m[(size_t)k] * 0.6f);
                x[k] *= m[(size_t)k];
            }
            break;
        }
        case 7: // Mutation: exchanges magnitudes between mirrored bin pairs under a slowly moving mask
        {
            const int w = 2 + (int)(prm * 40);
            const float t = (float)frames * 0.004f;
            for (int k = 0; k < B; ++k)
                tmp[(size_t)k] = std::abs (x[k]);
            for (int k = 1; k < B; ++k)
            {
                const int g = k / w, q = std::min (B - 1, g * w + (w - 1 - k % w));
                const float s = amt * (0.5f + 0.5f * sin01 (t * (1 + (float)(g % 5)) + 0.37f * (float)g)), a0 = tmp[(size_t)k],
                            a = lerp (a0, tmp[(size_t)q], std::min (1.0f, s * 2));
                x[k] *= a0 > 1e-9f ? std::min (8.0f, a / a0) : 0.0f;
            }
            break;
        }
        default: // Resynthesis: only the strongest peaks survive, rebuilt with clean phases
        {
            float pk = 1e-9f;
            for (int k = 1; k < B; ++k)
            {
                tmp[(size_t)k] = std::abs (x[k]);
                pk = std::max (pk, tmp[(size_t)k]);
            }
            const float th = pk * std::pow (10.0f, -4 * (1 - amt * 0.9f));
            float keep = 0;
            for (int k = 1; k < B; ++k)
            {
                const bool p = tmp[(size_t)k] > th && k < B - 1 && tmp[(size_t)k] >= tmp[(size_t)k - 1] &&
                               tmp[(size_t)k] >= tmp[(size_t)k + 1];
                keep = p ? 1.0f : keep;
                const bool close = p || (k < B - 1 && tmp[(size_t)k + 1] > th && tmp[(size_t)k + 1] > tmp[(size_t)k]) ||
                                   (tmp[(size_t)k - 1] > th && tmp[(size_t)k - 1] > tmp[(size_t)k]);
                if (! close)
                    x[k] *= 1 - amt;
                else if (prm > 0.5f)
                    x[k] = std::polar (std::abs (x[k]), std::arg (x[k]) + (prm - 0.5f) * 4 * rng.bi());
            }
            break;
        }
        }
        x[0] = x[0].real();
        x[B - 1] = x[B - 1].real();
    }
    if (energy > 1e-3f)
    {
        if (captured && grown < 40)
            ++grown;
        captured = true;
    }
}
