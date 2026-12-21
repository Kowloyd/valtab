#include "Organic.h"

void OrganicEngine::start (uint32_t seed, bool resetPhase)
{
    rng.seed (seed);
    if (resetPhase)
        for (int u = 0; u < 8; ++u)
        {
            o1.ph[u] = u == 0 ? 0 : rng.uni();
            o2.ph[u] = u == 0 ? 0 : rng.uni();
            y2z[u] = carryZ[u] = 0;
        }
    fresh = true;
}
namespace
{
struct Reader
{
    const float* d;
    int len, mask, nf;
    bool cubic;
    Reader (const Wavetable& w, float inc, bool cub)
    {
        const int m = Wavetable::levelFor (inc);
        d = w.level (m);
        len = Wavetable::levelLen (m);
        mask = len - 1;
        nf = w.numFrames;
        cubic = cub;
    }
    float frame (const float* f, int i, float t) const
    {
        const float b = f[i & mask], c = f[(i + 1) & mask];
        if (! cubic)
            return b + t * (c - b);
        const float a = f[(i - 1) & mask], e = f[(i + 2) & mask];
        return b + 0.5f * t * (c - a + t * (2 * a - 5 * b + 4 * c - e + t * (3 * (b - c) + e - a)));
    }
    float read (float ph, float fpos) const
    {
        ph -= std::floor (ph);
        const float x = ph * (float)len;
        const int i = (int)x;
        const float t = x - (float)i;
        const int f0 = (int)fpos;
        const float ft = fpos - (float)f0;
        const float* p0 = d + f0 * len;
        const float a = frame (p0, i, t);
        return f0 + 1 >= nf || ft < 1e-4f ? a : a + ft * (frame (p0 + len, i, t) - a);
    }
};
} // namespace
void OrganicEngine::render (const EngineContext& c, const float* p, float note, float* L, float* R, int n)
{
    std::fill (L, L + n, 0.0f);
    std::fill (R, R + n, 0.0f);
    const auto* w1 = c.tables[(size_t)clampv ((int)p[P::T1], 0, 17)];
    const auto* w2 = c.tables[(size_t)clampv ((int)p[P::T2], 0, 17)];
    if (w1 == nullptr || w2 == nullptr)
        return; // still being built on the worker thread
    const int uni = clampv ((int)(p[P::e (0, P::Uni)] + 0.5f), 1, 8), mode = (int)p[P::FmMode];
    const float det = p[P::e (0, P::Det)] * 0.01f, spr = p[P::e (0, P::Spr)], isr = 1.0f / (float)c.sr, inv = 1.0f / (float)n,
                norm = 1.0f / std::sqrt ((float)uni);
    const float fm = p[P::FmAmt], pos1 = p[P::Pos1] * (float)(w1->numFrames - 1), pos2 = p[P::Pos2] * (float)(w2->numFrames - 1);
    const bool sync = p[P::Sync] > 0.5f, need2 = p[P::Lvl2] > 1e-4f || o2.lvl > 1e-4f || fm > 1e-4f || lastFm > 1e-4f;
    if (fresh)
    {
        o1.pos = pos1;
        o2.pos = pos2;
        o1.lvl = p[P::Lvl1];
        o2.lvl = p[P::Lvl2];
        lastFm = fm;
        lastSub = p[P::Sub];
        lastNoise = p[P::Noise];
        fresh = false;
    }
    o1.pos = std::min (o1.pos, (float)(w1->numFrames - 1));
    o2.pos = std::min (o2.pos, (float)(w2->numFrames - 1));
    const float dp1 = (pos1 - o1.pos) * inv, dp2 = (pos2 - o2.pos) * inv, dl1 = (p[P::Lvl1] - o1.lvl) * inv,
                dl2 = (p[P::Lvl2] - o2.lvl) * inv, dfm = (fm - lastFm) * inv;
    const bool cubic = c.quality > 0;
    for (int u = 0; u < uni; ++u)
    {
        const float sp = unisonPos (u, uni);
        float gl, gr;
        panGains (sp * spr, gl, gr);
        gl *= norm * 1.414f;
        gr *= norm * 1.414f;
        const float i1 = std::min (0.49f, noteHz (note + p[P::Crs1] + p[P::Fin1] * 0.01f + sp * det) * isr),
                    i2 = std::min (0.49f, noteHz (note + p[P::Crs2] + p[P::Fin2] * 0.01f - sp * det * 0.9f) * isr);
        // Phase modulation widens the spectrum, so the carrier reads from a duller mip level as depth rises.
        const Reader r1 (*w1, i1 * (1 + fm * (mode < 2 ? 3.0f : 1.0f)), cubic), r2 (*w2, i2, cubic);
        float a = o1.ph[u], b = o2.ph[u], z = y2z[u], x1 = o1.pos, x2 = o2.pos, l1 = o1.lvl, l2 = o2.lvl, f = lastFm,
              carry = carryZ[u], pend = 0;
        const float ph1 = p[P::Phs1], ph2 = p[P::Phs2];
        for (int i = 0; i < n; ++i)
        {
            float y2 = 0, y2out = 0;
            if (need2)
            {
                y2 = r2.read (b + ph2, x2);
                y2out = z; // one-sample delay leaves room for the pre-step BLEP
                b += i2;
                if (b >= 1)
                    b -= 1;
            }
            float inc = i1;
            if (mode == 1)
                inc = i1 * (1 + f * 4 * y2);
            float y1 = r1.read (a + ph1 + (mode == 0 ? f * 0.8f * y2 : 0.0f), x1);
            if (mode == 2)
                y1 *= lerp (1.0f, y2, f);
            a += inc;
            if (a >= 1 || a < 0)
            {
                a -= std::floor (a);
                if (sync && need2)
                {
                    const float t = clampv (a / std::max (inc, 1e-6f), 0.0f, 1.0f), nb = i2 * t,
                                step = r2.read (nb + ph2, x2) - r2.read (b + ph2, x2);
                    b = nb;
                    y2 += step * 0.5f * t * t;
                    pend = -step * 0.5f * (1 - t) * (1 - t);
                }
            }
            const float o = l1 * y1 + l2 * y2out;
            z = y2 + carry;
            carry = pend;
            pend = 0;
            L[i] += o * gl;
            R[i] += o * gr;
            x1 += dp1;
            x2 += dp2;
            l1 += dl1;
            l2 += dl2;
            f += dfm;
        }
        carryZ[u] = carry;
        o1.ph[u] = a;
        o2.ph[u] = b;
        y2z[u] = z;
    }
    o1.pos = pos1;
    o2.pos = pos2;
    o1.lvl = p[P::Lvl1];
    o2.lvl = p[P::Lvl2];
    lastFm = fm;
    if (p[P::Sub] > 1e-4f || lastSub > 1e-4f || p[P::Noise] > 1e-4f || lastNoise > 1e-4f)
    {
        const float si = noteHz (note - 12) * isr, ds = (p[P::Sub] - lastSub) * inv, dn = (p[P::Noise] - lastNoise) * inv;
        for (int i = 0; i < n; ++i)
        {
            sub += si;
            if (sub >= 1)
                sub -= 1;
            lastSub += ds;
            lastNoise += dn;
            const float s = lastSub * softclip (1.6f * sin01 (sub)), wn = rng.bi();
            nz += 0.6f * (wn - nz);
            L[i] += s + lastNoise * nz;
            R[i] += s + lastNoise * (0.6f * nz + 0.4f * rng.bi());
        }
        lastSub = p[P::Sub];
        lastNoise = p[P::Noise];
    }
}
