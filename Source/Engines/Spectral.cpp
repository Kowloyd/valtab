#include "Spectral.h"

void SpectralEngine::start (uint32_t seed, bool resetPhase, const Arr::Table& arr, float scatter)
{
    rng.seed (seed);
    if (! resetPhase)
        return;
    for (int i = 0; i < kMax; ++i)
    {
        const float ph = arr[(size_t)(Arr::partialPhase + i % 64)] + scatter * rng.uni() + (i >= 64 ? rng.uni() : 0.0f);
        re[i] = sin01 (ph + 0.25f);
        im[i] = sin01 (ph);
        aL[i] = aR[i] = 0;
    }
    used = 0;
    anim = 0;
}
float SpectralEngine::partialRatio (const float* p, const Arr::Table& arr, int k)
{
    const float h = (float)(k + 1), s = p[P::SpStretch];
    // positive = stiff-string style stretching, negative = compression towards a cluster
    const float r = s >= 0 ? h * std::sqrt (1 + s * s * 0.12f * (h * h - 1)) : std::pow (h, 1 + s * 0.85f);
    return r * std::exp2 (arr[(size_t)(Arr::partialTune + k)] / 12.0f * 2.0f); // +-2 semitones by hand
}
float SpectralEngine::partialAmp (const float* p, const Arr::Table& arr, int k, float hz, float anim)
{
    const float count = p[P::SpCount];
    if ((float)k >= count)
        return 0;
    float a = lerp (arr[(size_t)(Arr::partialA + k)], arr[(size_t)(Arr::partialB + k)], p[P::SpMorph]);
    a *= std::min (1.0f, count - (float)k); // fractional count fades the last partial
    a *= std::exp2 (p[P::SpTilt] / 6.0206f * std::log2 ((float)(k + 1)));
    const float oe = p[P::SpOdd];
    a *= (k & 1) ? 1 - std::max (0.0f, oe) : (k == 0 ? 1.0f : 1 - std::max (0.0f, -oe));
    if (p[P::SpFormA] > 0)
    {
        const float z = std::log2 (std::max (hz, 1.0f) / p[P::SpFormF]) * 1.8f;
        a *= lerp (1.0f, 2.2f / (1 + z * z * 4) + 0.03f, p[P::SpFormA]);
    }
    if (p[P::SpAnimA] > 0)
        a *= 1 - p[P::SpAnimA] * (0.5f + 0.5f * sin01 (anim * (1 + 0.31f * (float)(k % 7)) + 0.618f * (float)k));
    return a;
}
void SpectralEngine::render (const EngineContext& c, const float* p, float note, float* L, float* R, int n)
{
    const auto& arr = *c.arr;
    const int uni = clampv ((int)(p[P::e (1, P::Uni)] + 0.5f), 1, 8);
    const int budget = c.quality == 0 ? 64 : c.quality == 1 ? 128 : 256; // phasors per voice
    const int per = std::min (std::min (64, budget / uni), (int)std::ceil (p[P::SpCount])), total = per * uni;
    const float f0 = noteHz (note), isr = 1.0f / (float)c.sr, det = p[P::e (1, P::Det)] * 0.01f, spr = p[P::e (1, P::Spr)],
                inv = 1.0f / (float)n;
    anim += p[P::SpAnimR] * (float)n * isr;
    if (anim > 4096)
        anim -= 4096;
    float ratio[64], amp[64], energy = 1e-6f;
    for (int k = 0; k < per; ++k)
    {
        ratio[k] = partialRatio (p, arr, k);
        amp[k] = partialAmp (p, arr, k, f0 * ratio[k] + p[P::SpShift], anim);
        energy += amp[k] * amp[k];
    }
    const float norm = 0.62f / std::sqrt (energy * (float)uni) * std::min (1.0f, std::sqrt (energy) * 2);
    for (int u = 0; u < uni; ++u)
    {
        const float sp = unisonPos (u, uni), dm = std::exp2 (sp * det / 12.0f);
        float gl, gr;
        panGains (sp * spr, gl, gr);
        for (int k = 0; k < per; ++k)
        {
            const int i = u * per + k;
            const float f = std::fabs (f0 * ratio[k] * dm + p[P::SpShift]) * isr;
            const float fade = clampv ((0.48f - f) * 25.0f, 0.0f, 1.0f),
                        w = std::min (f, 0.49f); // partials fade out before Nyquist
            cr[i] = sin01 (w + 0.25f);
            ci[i] = sin01 (w);
            const float a = amp[k] * norm * fade * 1.414f;
            // Alternate partials lean left/right a little so a single voice is already wide when spread is up.
            const float lean = uni == 1 ? spr * 0.35f * ((k & 1) ? 1.0f : -1.0f) * (k > 0 ? 1.0f : 0.0f) : 0.0f;
            dL[i] = (a * gl * (1 - lean) - aL[i]) * inv;
            dR[i] = (a * gr * (1 + lean) - aR[i]) * inv;
        }
    }
    const int count = std::min (kMax, (std::max (total, used) + 7) & ~7);
    for (int i = total; i < count; ++i)
    {
        cr[i] = 1;
        ci[i] = 0;
        dL[i] = -aL[i] * inv;
        dR[i] = -aR[i] * inv;
    }
    for (int s = 0; s < n; ++s)
    {
        alignas (32) float sl[8] = {}, sr[8] = {};
        for (int i = 0; i < count; i += 8)
            for (int j = 0; j < 8; ++j)
            {
                const int q = i + j;
                const float x = re[q] * cr[q] - im[q] * ci[q], y = re[q] * ci[q] + im[q] * cr[q];
                re[q] = x;
                im[q] = y;
                sl[j] += y * aL[q];
                sr[j] += y * aR[q];
                aL[q] += dL[q];
                aR[q] += dR[q];
            }
        float l = 0, r = 0;
        for (int j = 0; j < 8; ++j)
        {
            l += sl[j];
            r += sr[j];
        }
        L[s] = l;
        R[s] = r;
    }
    for (int i = 0; i < count; ++i)
    {
        const float g = 1.5f - 0.5f * (re[i] * re[i] + im[i] * im[i]);
        re[i] *= g;
        im[i] *= g;
        if (i >= total)
            aL[i] = aR[i] = 0;
    }
    used = total;
    if (p[P::SpDist] > 1e-3f)
    {
        const float d = 1 + p[P::SpDist] * 9, g = 1 / (1 + p[P::SpDist] * 1.6f);
        for (int s = 0; s < n; ++s)
        {
            L[s] = softclip (L[s] * d + 0.15f * p[P::SpDist] * L[s] * L[s] * d) * g;
            R[s] = softclip (R[s] * d + 0.15f * p[P::SpDist] * R[s] * R[s] * d) * g;
        }
    }
}
