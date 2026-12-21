#include "Mutation.h"

void MutationEngine::start (uint32_t seed, bool resetPhase)
{
    rng.seed (seed);
    fresh = true;
    if (! resetPhase)
        return;
    for (int u = 0; u < 8; ++u)
    {
        v[u] = {};
        v[u].ph = u == 0 ? 0 : rng.uni();
        v[u].chX = 0.2f + 0.6f * rng.uni();
    }
    for (int i = 0; i < 2; ++i)
    {
        dl[i].reset();
        dr[i].reset();
        dcx[i] = dcy[i] = 0;
    }
}
void MutationEngine::prepareShape (const float* p, Shape& s)
{
    s.amt = p[P::MuInt];
    s.pd = p[P::MuPD];
    s.warp = p[P::MuWarp];
    s.fold = p[P::MuFold];
    s.ring = p[P::MuRing];
    s.am = p[P::MuAM];
    s.bits = std::exp2 (p[P::MuBits] - 1);
    s.srr = p[P::MuSRR];
    s.chaos = p[P::MuChaos];
    // The seed is continuous: neighbouring integers are interpolated, so modulating it morphs instead of jumping.
    const float sd = p[P::MuSeed];
    const int k = (int)sd;
    const float t = sd - (float)k;
    for (uint32_t i = 0; i < 6; ++i)
    {
        s.h[i] = std::floor (1 + hash01 ((uint32_t)k, i) * (4 + 3 * (float)i)); // integer ratios keep the cycle closed
        s.a[i] = lerp (hash01 ((uint32_t)k, i + 20), hash01 ((uint32_t)k + 1, i + 20), t) / (1 + 0.35f * (float)i);
        s.q[i] = lerp (hash01 ((uint32_t)k, i + 40), hash01 ((uint32_t)k + 1, i + 40), t);
    }
}
float MutationEngine::shape (int algo, const Shape& s, Uv& u, float ph, float chaos, Rng& rng)
{
    ph += s.warp * 0.25f * sin01 (ph) + s.warp * s.warp * 0.12f * sin01 (3 * ph + 0.1f); // frequency warping inside the cycle
    ph -= std::floor (ph);
    if (s.pd > 0)
    {
        const float knee = 0.5f - 0.47f * s.pd;
        ph = ph < knee ? 0.5f * ph / knee : 0.5f + 0.5f * (ph - knee) / (1 - knee);
    }
    const float amt = clampv (s.amt + chaos * 0.5f, 0.0f, 1.2f);
    float y = 0;
    switch (algo)
    {
    case 0:
    {
        float g = 0.5f;
        y = sin01 (ph) * (1 - 0.4f * amt);
        for (int i = 0; i < 6; ++i)
        {
            y += amt * s.a[i] * sin01 (s.h[i] * ph + s.q[i]);
            g += amt * s.a[i] * 0.5f;
        }
        y /= std::max (0.8f, g);
        break;
    }
    case 1:
        y = sin01 (sin01 (ph) * (0.25f + amt * 2.2f) + s.q[0] * 0.25f * amt);
        break;
    case 2:
    {
        const float r = ph * (1 + amt * 9);
        y = (1 - ph) * (1 - sin01 (r + 0.25f)) - 0.5f;
        break;
    } // resonant sweep under a falling window
    case 3:
    {
        const float k = std::pow (std::max (ph, 1e-6f), 1 + amt * 5);
        y = sin01 (k * (1 + std::floor (s.h[1])));
        break;
    }
    case 4:
    {
        float o = 1, a = 1, g = 0.3f + 0.55f * std::min (1.0f, amt), z = 0;
        for (int i = 0; i < 7; ++i)
        {
            y += a * sin01 (o * ph + s.q[i % 6] * amt);
            z += a;
            a *= g;
            o *= s.q[0] > 0.5f ? 3.0f : 2.0f;
        }
        y /= 0.4f + 0.6f * z;
        break;
    }
    case 5:
    {
        const float st = ph * (2 + std::floor (amt * 14));
        const int k = (int)st;
        float x = 0.31f + 0.3f * s.q[0];
        const float r = 3.57f + 0.43f * std::min (1.0f, amt);
        for (int i = 0; i < k; ++i)
            x = r * x * (1 - x);
        const float nx = r * x * (1 - x), t = st - (float)k;
        y = lerp (x, nx, t * t * (3 - 2 * t)) * 2 - 1;
        const float edge = std::min (1.0f, std::min (ph, 1 - ph) * 30);
        y *= edge;
        break;
    }
    case 6:
    {
        const int a = (int)(ph * 255), b = (int)(amt * 212) + (int)(s.q[1] * 43);
        y = (float)((a ^ b) & 255) / 127.5f - 1;
        break;
    }
    case 7:
    {
        const float w = 1 - 0.85f * std::min (1.0f, amt);
        if (ph < w)
        {
            const float x = ph / w;
            y = sin01 (x * (1 + std::floor (s.h[0]))) * (1 - x) * (1 - x) * 1.4f;
        }
        break;
    }
    case 8:
        y = sin01 (ph + u.fb * (0.02f + amt * 0.42f));
        u.fb = 0.5f * (u.fb + y);
        break;
    default:
    {
        if (rng.uni() < 0.0004f + amt * amt * 0.02f)
            u.fb = rng.bi() * 2;
        u.fb *= 0.93f;
        y = sin01 (ph) * (1 - 0.7f * amt) + u.fb;
        break;
    }
    }
    if (s.fold > 0)
        y = lerp (y, sin01 (y * (0.25f + s.fold * 1.6f)), std::min (1.0f, s.fold * 4));
    return y;
}
void MutationEngine::render (const EngineContext& c, const float* p, float note, float* L, float* R, int n)
{
    std::fill (L, L + n, 0.0f);
    std::fill (R, R + n, 0.0f);
    const int stages = c.quality, os = 1 << stages, algo = clampv ((int)p[P::MuAlgo], 0, 9),
              uni = clampv ((int)(p[P::e (3, P::Uni)] + 0.5f), 1, 8);
    Shape now;
    prepareShape (p, now);
    if (fresh)
    {
        last = now;
        fresh = false;
    }
    const float det = p[P::e (3, P::Det)] * 0.01f, spr = p[P::e (3, P::Spr)], isr = 1.0f / (float)(c.sr * os),
                norm = 1.0f / std::sqrt ((float)uni);
    const int N = n * os;
    const float inv = 1.0f / (float)N;
    float bl[kTick * 4] = {}, br[kTick * 4] = {};
    for (int u = 0; u < uni; ++u)
    {
        auto& x = v[u];
        const float sp = unisonPos (u, uni), hz = std::min (noteHz (note + sp * det), 16000.0f), inc = hz * isr,
                    minc = std::min (0.49f, hz * p[P::MuRatio] * isr);
        float gl, gr;
        panGains (sp * spr, gl, gr);
        gl *= norm * 1.1f;
        gr *= norm * 1.1f;
        Shape s = last;
        const float dAmt = (now.amt - last.amt) * inv, dPd = (now.pd - last.pd) * inv, dW = (now.warp - last.warp) * inv,
                    dF = (now.fold - last.fold) * inv, dR = (now.ring - last.ring) * inv, dA = (now.am - last.am) * inv;
        for (int i = 0; i < 6; ++i)
        {
            s.h[i] = now.h[i];
            s.a[i] = now.a[i];
            s.q[i] = now.q[i];
        }
        s.bits = now.bits;
        s.srr = now.srr;
        s.chaos = now.chaos;
        const float hrate = std::min (1.0f, (float)std::exp2 (-6.5f * s.srr) * 0.5f * (float)c.sr * isr * 2);
        for (int i = 0; i < N; ++i)
        {
            x.ph += inc * (1 + s.chaos * s.chaos * 0.12f * x.chOut);
            if (x.ph >= 1)
            {
                x.ph -= 1;
                x.chPrev = x.chX * 2 - 1;
                x.chX = 3.93f * x.chX * (1 - x.chX);
            } // logistic map advances once per cycle
            x.chOut = lerp (x.chPrev, x.chX * 2 - 1, x.ph);
            float y = shape (algo, s, x, x.ph, s.chaos * x.chOut, rng);
            x.mod += minc;
            if (x.mod >= 1)
                x.mod -= 1;
            const float m = sin01 (x.mod);
            y *= lerp (1.0f, m, s.ring);
            y *= 1 - s.am * (0.5f + 0.5f * m);
            if (s.srr > 1e-3f)
            {
                x.holdPh += hrate;
                if (x.holdPh >= 1)
                {
                    x.holdPh -= 1;
                    x.hold = y;
                }
                y = x.hold;
            }
            if (s.bits < 30000)
                y = std::round (y * s.bits) / s.bits;
            bl[i] += y * gl;
            br[i] += y * gr;
            s.amt += dAmt;
            s.pd += dPd;
            s.warp += dW;
            s.fold += dF;
            s.ring += dR;
            s.am += dA;
        }
    }
    last = now;
    int m = N;
    for (int k = 0; k < stages; ++k)
    {
        m >>= 1;
        for (int i = 0; i < m; ++i)
        {
            bl[i] = dl[k].process (bl[2 * i], bl[2 * i + 1]);
            br[i] = dr[k].process (br[2 * i], br[2 * i + 1]);
        }
    }
    const float hp = 1 - kTwoPi * 12.0f / (float)c.sr; // several algorithms are asymmetric: remove DC
    for (int i = 0; i < n; ++i)
    {
        const float yl = bl[i] - dcx[0] + hp * dcy[0], yr = br[i] - dcx[1] + hp * dcy[1];
        dcx[0] = bl[i];
        dcx[1] = br[i];
        dcy[0] = L[i] = yl;
        dcy[1] = R[i] = yr;
    }
}
void MutationEngine::drawCycle (const float* p, float* out, int n)
{
    Shape s;
    prepareShape (p, s);
    Uv u;
    Rng r (5);
    const int algo = clampv ((int)p[P::MuAlgo], 0, 9);
    float hold = 0, hp = 1;
    const float hr = std::exp2 (-6.5f * s.srr);
    for (int pass = 0; pass < 2; ++pass)
        for (int i = 0; i < n; ++i) // second pass has settled feedback
        {
            const float ph = (float)i / (float)n;
            float y = shape (algo, s, u, ph, 0, r);
            const float m = sin01 (ph * std::max (1.0f, std::round (p[P::MuRatio])));
            y *= lerp (1.0f, m, s.ring);
            y *= 1 - s.am * (0.5f + 0.5f * m);
            hp += hr;
            if (hp >= 1)
            {
                hp -= 1;
                hold = y;
            }
            if (s.srr > 1e-3f)
                y = hold;
            if (s.bits < 30000)
                y = std::round (y * s.bits) / s.bits;
            out[i] = y;
        }
}
