#include "Texture.h"

void TextureEngine::start (uint32_t seed)
{
    rng.seed (seed);
    for (auto& x : g)
        x.on = false;
    untilNext = 0;
    scan = 0;
    fresh = true;
    done = false;
    fade = 0;
}

static inline float tap (const float* d, int len, double pos, bool cubic)
{
    const int i = (int)pos;
    const float t = (float)(pos - i);
    if (i < 0 || i >= len)
        return 0;
    const float b = d[i], c = d[i + 1];
    if (! cubic)
        return b + t * (c - b);
    const float a = i > 0 ? d[i - 1] : b, e = d[i + 2];
    return b + 0.5f * t * (c - a + t * (2 * a - 5 * b + 4 * c - e + t * (3 * (b - c) + e - a)));
}
void TextureEngine::spawn (const EngineContext& c, const Sample&, const float* p, float rate, float a, float b, float len,
                           float gain)
{
    const int limit = c.quality == 0 ? 16 : c.quality == 1 ? 32 : kGrains;
    int slot = -1;
    for (int i = 0; i < limit; ++i)
    {
        const int k = (turn + i) % limit;
        if (! g[k].on)
        {
            slot = k;
            break;
        }
    }
    if (slot < 0)
        return; // pool is full: skip instead of cutting a grain
    turn = slot + 1;
    auto& x = g[slot];
    const float samples = std::max (32.0f, p[P::TxSize] * (float)c.sr);
    const float r = rate * std::exp2 (p[P::TxPitR] * rng.bi() * 12.0f / 12.0f);
    const bool rev = rng.uni() < p[P::TxRev];
    float at = p[P::TxPos] + scan + p[P::TxPosR] * rng.bi() * 0.5f;
    at -= std::floor (at);
    const float span = samples * r, lo = a * len, hi = b * len;
    double start = lo + at * (hi - lo);
    if (start + span > hi)
        start = std::max ((double)lo, (double)hi - span);
    x.pos = rev ? std::min ((double)len - 2, start + span) : start;
    x.inc = rev ? -r : r;
    x.ph = 0;
    x.dph = 1 / samples;
    panGains (p[P::TxPan] * rng.bi(), x.gl, x.gr);
    x.gl *= gain;
    x.gr *= gain;
    x.slope = lerp (2.0f, 24.0f, p[P::TxShape]);
    x.on = true;
}
void TextureEngine::render (const EngineContext& c, const float* p, float note, float* L, float* R, int n)
{
    std::fill (L, L + n, 0.0f);
    std::fill (R, R + n, 0.0f);
    const auto* s = c.samples[(size_t)clampv ((int)p[P::TxSample], 0, 9)];
    if (s == nullptr || s->length < 64)
        return;
    const float* d[2] = { s->audio.getReadPointer (0), s->audio.getReadPointer (1) };
    const int len = s->length;
    const bool cubic = c.quality > 0;
    const int mode = (int)p[P::TxMode], uni = clampv ((int)(p[P::e (2, P::Uni)] + 0.5f), 1, 8);
    float a = p[P::TxStart], b = p[P::TxEnd];
    if (b < a)
        std::swap (a, b);
    b = std::min (1.0f, std::max (b, a + 0.002f));
    a = std::min (a, b - 0.002f);
    const float key = p[P::TxKey] > 0.5f ? note : 60.0f + (p[P::e (2, P::Coarse)] + p[P::e (2, P::Fine)] * 0.01f);
    const float base = noteHz (key + p[P::TxPitch]) / s->rootHz * (float)(s->sampleRate / c.sr),
                det = p[P::e (2, P::Det)] * 0.01f, spr = p[P::e (2, P::Spr)];
    if (mode == 0)
    {
        const float dens = p[P::TxDens], overlap = std::max (1.0f, dens * p[P::TxSize] * (float)uni),
                    gain = 1.8f / std::sqrt (overlap);
        if (p[P::TxFreeze] < 0.5f)
        {
            scan += p[P::TxScan] * (float)n / (float)(c.sr * len / s->sampleRate);
            scan -= std::floor (scan);
        }
        untilNext -= (float)n;
        if (untilNext <= 0)
            for (int guard = 0; untilNext <= 0 && guard < 8; ++guard)
            {
                for (int u = 0; u < uni; ++u)
                    spawn (c, *s, p, base * std::exp2 (unisonPos (u, uni) * det / 12), a, b, (float)len, gain);
                untilNext += (float)c.sr / dens * (0.5f + rng.uni()); // jittered onsets avoid a pitched buzz
            }
        for (auto& x : g)
        {
            if (! x.on)
                continue;
            for (int i = 0; i < n; ++i)
            {
                const float e0 = std::min (1.0f, std::min (x.ph, 1 - x.ph) * x.slope), e = e0 * e0 * (3 - 2 * e0);
                L[i] += tap (d[0], len, x.pos, cubic) * e * x.gl;
                R[i] += tap (d[1], len, x.pos, cubic) * e * x.gr;
                x.pos += x.inc;
                x.ph += x.dph;
                if (x.ph >= 1)
                {
                    x.on = false;
                    break;
                }
            }
        }
        if (c.isNewest && c.grainView != nullptr)
            for (int i = 0; i < 32; ++i)
                (*c.grainView)[(size_t)i].store (g[i].on ? (float)(g[i].pos / len) : -1.0f, std::memory_order_relaxed);
        fresh = true;
        return;
    }
    const double lo = a * len, hi = b * len, span = hi - lo;
    const bool freeze = p[P::TxFreeze] > 0.5f;
    if (fresh)
    {
        for (int u = 0; u < 8; ++u)
        {
            dir[u] = p[P::TxRev] >= 0.5f ? -1.0f : 1.0f;
            head[u] = dir[u] > 0 ? lo + p[P::TxPos] * span : hi - 2 - p[P::TxPos] * span;
        }
        fresh = false;
        done = false;
        fade = 0;
    }
    const double xf = std::min (0.25 * span, 0.02 * s->sampleRate);
    int alive = 0;
    const float norm = 1.414f / std::sqrt ((float)uni);
    for (int u = 0; u < uni; ++u)
    {
        const float sp = unisonPos (u, uni), inc = freeze ? 0 : base * std::exp2 (sp * det / 12);
        float gl, gr;
        panGains (sp * spr, gl, gr);
        gl *= norm;
        gr *= norm;
        double h = head[u];
        for (int i = 0; i < n; ++i)
        {
            float env = 1;
            double alt = -1;
            float w = 0;
            if (mode == 1)
            {
                const double left = dir[u] > 0 ? hi - h : h - lo;
                if (left <= 0)
                    break;
                env = (float)std::min (1.0, left / 200.0);
            }
            else if (mode == 2) // forward/reverse loop with equal-power crossfade
            {
                if (dir[u] > 0)
                {
                    if (h >= hi)
                        h -= span - xf;
                    if (h > hi - xf)
                    {
                        w = (float)((h - (hi - xf)) / xf);
                        alt = lo + (h - (hi - xf));
                    }
                }
                else
                {
                    if (h <= lo)
                        h += span - xf;
                    if (h < lo + xf)
                    {
                        w = (float)((lo + xf - h) / xf);
                        alt = hi - (lo + xf - h);
                    }
                }
            }
            else
            {
                if (h >= hi - 2)
                {
                    h = hi - 2;
                    dir[u] = -1;
                }
                else if (h <= lo)
                {
                    h = lo;
                    dir[u] = 1;
                }
            }
            float l = tap (d[0], len, h, cubic), r = tap (d[1], len, h, cubic);
            if (alt >= 0)
            {
                const float g1 = std::sqrt (std::max (0.0f, 1 - w)), g2 = std::sqrt (w);
                l = l * g1 + tap (d[0], len, alt, cubic) * g2;
                r = r * g1 + tap (d[1], len, alt, cubic) * g2;
            }
            L[i] += l * gl * env;
            R[i] += r * gr * env;
            h += inc * dir[u];
        }
        head[u] = h;
        if (mode != 1 || (dir[u] > 0 ? h < hi : h > lo))
            ++alive;
    }
    done = mode == 1 && alive == 0;
    if (c.isNewest && c.grainView != nullptr)
        for (int i = 0; i < 32; ++i)
            (*c.grainView)[(size_t)i].store (i < uni ? (float)(head[i] / len) : -1.0f, std::memory_order_relaxed);
}
