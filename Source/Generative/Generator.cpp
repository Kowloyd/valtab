#include "Generator.h"
using juce::String;
namespace Generator
{
const juce::StringArray moduleNames { "Wave Mutation", "Spectral", "Texture", "Evolution", "Cinematic", "Related Preset" };
const juce::StringArray cinematicNames { "Impact",  "Sub Drop",        "Boom",        "Riser",      "Fall",   "Sweep", "Drone",
                                         "Tension", "Metallic Impact", "Noise Burst", "Atmosphere", "Reverse" };

static void jitter (Snapshot& s, int i, float amount, Rng& r)
{
    const auto& d = P::defs()[(size_t)i];
    s.set (i, d.real (d.norm (s[i]) + amount * r.bi()));
}
static int freeRow (const Snapshot& s)
{
    for (int i = 0; i < 32; ++i)
        if (s[P::mat (i, P::MxSrc)] < 0.5f)
            return i;
    return -1;
}
static void addMod (Snapshot& s, int src, int dst, float amt)
{
    if (const int r = freeRow (s); r >= 0)
        s.mod (r, src, dst, amt);
}

static Wavetable::Frames mutate (const Wavetable::Frames& in, const Settings& g, Rng& r)
{
    const int L = Wavetable::kLen, n = 256;
    Wavetable::Frames out;
    juce::dsp::FFT fft (11);
    std::vector<float> a ((size_t)L * 2);
    const int bands = 3 + (int)(g.complexity * 28);
    std::vector<float> gain ((size_t)bands), rot ((size_t)bands), rate ((size_t)bands);
    for (int b = 0; b < bands; ++b)
    {
        gain[(size_t)b] = r.bi();
        rot[(size_t)b] = r.uni();
        rate[(size_t)b] = (float)(1 + r.below (3));
    }
    const float warp = r.bi() * g.intensity * 0.35f, fold = g.intensity * r.uni() * 0.8f;
    for (int f = 0; f < n; ++f)
    {
        const float t = (float)f / (n - 1), evo = g.evolution;
        const auto& src = in[(size_t)((float)(in.size() - 1) * t)];
        std::fill (a.begin(), a.end(), 0.0f);
        for (int i = 0; i < L; ++i)
        {
            const float x = (float)i / L;
            float y = src[(size_t)((int)(wrap01 (x + warp * (0.3f + evo * t) * sin01 (x)) * L) & (L - 1))];
            y = lerp (y, sin01 (y * (0.25f + fold)), std::min (1.0f, g.variation * 1.5f * (1 - evo + evo * t)));
            a[(size_t)i] = y;
        }
        fft.performRealOnlyForwardTransform (a.data(), true);
        auto* c = reinterpret_cast<std::complex<float>*> (a.data());
        for (int h = 1; h < 1024; ++h)
        {
            const float p = std::log2 ((float)h) / 10 * (float)(bands - 1);
            const int b = std::min (bands - 2, (int)p);
            const float q = p - (float)b;
            auto at = [&] (int k)
            {
                return gain[(size_t)k] * lerp (1.0f, sin01 (rot[(size_t)k] + t * rate[(size_t)k]), evo);
            };
            c[h] *= std::exp2 (lerp (at (b), at (b + 1), q) * g.variation * 5);
        }
        fft.performRealOnlyInverseTransform (a.data());
        out.emplace_back (a.begin(), a.begin() + L);
    }
    return out;
}
static void spectralVar (Snapshot& s, const Settings& g, Rng& r)
{
    s.set (P::e (1, P::On), 1);
    const int peaks = 2 + (int)(g.complexity * 6);
    for (int set = 0; set < 2; ++set)
    {
        float c[8], w[8], a[8];
        for (int k = 0; k < peaks; ++k)
        {
            c[k] = std::exp2 (r.uni() * 6);
            w[k] = 0.4f + r.uni() * 3;
            a[k] = 0.3f + 0.7f * r.uni();
        }
        const float dens = 0.15f + 0.85f * g.spectralDensity;
        for (int h = 0; h < 64; ++h)
        {
            float x = h == 0 ? 0.8f : 0;
            for (int k = 0; k < peaks; ++k)
            {
                const float z = ((float)h + 1 - c[k]) / w[k];
                x += a[k] * std::exp (-z * z);
            }
            if (r.uni() > dens)
                x *= 0.08f;
            auto& cell = s.a[(size_t)((set ? Arr::partialB : Arr::partialA) + h)];
            cell = clampv (lerp (cell, x, std::min (1.0f, g.variation * 2)), 0.0f, 1.0f);
        }
    }
    for (int h = 1; h < 64; ++h)
        s.a[(size_t)(Arr::partialTune + h)] = clampv (r.bi() * g.intensity * g.intensity * 0.6f, -1.0f, 1.0f);
    s.set (P::SpCount, 12 + g.spectralDensity * 52);
    jitter (s, P::SpStretch, g.intensity * 0.25f, r);
    jitter (s, P::SpTilt, g.variation * 0.3f, r);
    s.set (P::SpAnimA, g.evolution * r.uni());
    s.set (P::SpAnimR, 0.05f + g.evolution * r.uni() * 1.5f);
}
static void textureVar (Snapshot& s, const Settings& g, Rng& r)
{
    s.set (P::e (2, P::On), 1);
    s.set (P::TxMode, 0);
    s.set (P::TxDens, 4 + std::pow (g.textureDensity, 1.5f) * 110 * (0.5f + r.uni()));
    s.set (P::TxSize, 0.02f + r.uni() * 0.4f * (1.2f - g.textureDensity * 0.6f));
    s.set (P::TxPos, r.uni());
    s.set (P::TxPosR, g.variation * r.uni());
    s.set (P::TxPitR, g.intensity * g.intensity * r.uni() * 0.5f);
    s.set (P::TxRev, r.uni() * g.variation);
    s.set (P::TxPan, 0.4f + 0.6f * r.uni());
    s.set (P::TxShape, r.uni() * g.complexity);
    s.set (P::TxScan, r.bi() * g.evolution);
    if (r.uni() < g.variation)
        s.set (P::TxSample, (float)r.below (6));
}
static void evolutionVar (Snapshot& s, const Settings& g, Rng& r)
{
    std::vector<int> d;
    auto add = [&] (int e, std::initializer_list<int> l)
    {
        if (s[P::e (e, P::On)] > 0.5f)
            for (int x : l)
                d.push_back (x);
    };
    add (0, { P::Pos1, P::Pos2, P::e (0, P::Cut), P::FmAmt });
    add (1, { P::SpMorph, P::SpTilt, P::SpFormF, P::e (1, P::Cut) });
    add (2, { P::TxPos, P::TxSize, P::e (2, P::Cut) });
    add (3, { P::MuInt, P::MuWarp, P::MuFold, P::e (3, P::Cut) });
    if (d.empty())
        return;
    for (int m = 0; m < 4; ++m)
    {
        float y = r.bi(), v = 0;
        for (int i = 0; i < 64; ++i)
        {
            v = v * 0.8f + r.bi() * (0.05f + 0.2f * g.complexity);
            y = clampv (y + v, -1.0f, 1.0f);
            if (std::fabs (y) >= 1)
                v = -v;
            s.a[(size_t)Arr::motion (m, i)] = y;
        }
        s.set (P::motion (m, P::MDiv), (float)r.below (4));
    }
    const int n = 2 + (int)(g.complexity * 6);
    for (int i = 0; i < n; ++i)
    {
        const int src = r.uni() < 0.6f ? sMot1 + r.below (4) : (r.uni() < 0.7f ? sLfo1 + r.below (4) : (int)sChaos);
        addMod (s, src, d[(size_t)r.below ((int)d.size())], r.bi() * g.evolution * 0.6f);
    }
    for (int i = 0; i < 4; ++i)
        s.set (P::lfo (i, P::LRate), 0.04f + r.uni() * r.uni() * 2 * g.intensity);
}
static void related (Snapshot& s, const Settings& g, Rng& r)
{
    // Timbre moves, identity stays: engines, routing, envelopes' order of magnitude, pitch and levels are preserved.
    const float a = g.variation * 0.35f;
    for (int e = 0; e < 4; ++e)
        if (s[P::e (e, P::On)] > 0.5f)
            for (int k : { (int)P::Cut, (int)P::Res, (int)P::Drive, (int)P::FEnv, (int)P::Det, (int)P::Spr })
                if (s[P::e (e, k)] != 0)
                    jitter (s, P::e (e, k), a * 0.6f, r);
    for (int i : { (int)P::Pos1, (int)P::Pos2, (int)P::SpTilt, (int)P::SpMorph, (int)P::SpAnimR, (int)P::TxPos, (int)P::TxSize,
                   (int)P::TxDens, (int)P::MuInt, (int)P::MuSeed })
        jitter (s, i, a, r);
    for (int i : { (int)P::FmAmt, (int)P::SpFormA, (int)P::SpDist, (int)P::MuFold, (int)P::MuWarp, (int)P::MuPD, (int)P::MuRing,
                   (int)P::TxPosR })
        if (s[i] > 0 || r.uni() < g.intensity * 0.3f)
            jitter (s, i, a * (0.4f + g.intensity), r);
    for (int m = 0; m < 32; ++m)
        if (s[P::mat (m, P::MxSrc)] > 0)
            s.set (P::mat (m, P::MxAmt), s[P::mat (m, P::MxAmt)] * (1 + r.bi() * g.variation));
    for (int i = 0; i < 4; ++i)
        jitter (s, P::lfo (i, P::LRate), a * 0.5f, r);
    for (int h = 0; h < 128; ++h)
        s.a[(size_t)h] = clampv (s.a[(size_t)h] * (1 + r.bi() * g.variation), 0.0f, 1.0f);
    for (int q = 0; q < 8; ++q)
        if (s[P::gfx (q, P::FxType)] > 0)
            for (int k : { (int)P::FxMix, (int)P::Fx1, (int)P::Fx3 })
                jitter (s, P::gfx (q, k), a * 0.5f, r);
}
static Snapshot cinematicVar (const Settings& g, Rng& r)
{
    Snapshot s;
    const float q = g.cinematic, v = g.variation;
    auto R = [&] (float lo, float hi)
    {
        return lo + (hi - lo) * r.uni();
    };
    auto env = [&] (int e, float a, float d, float su, float re)
    {
        s.set (P::e (e, P::A), a);
        s.set (P::e (e, P::D), d);
        s.set (P::e (e, P::S), su);
        s.set (P::e (e, P::R), re);
    };
    auto on = [&] (int e, bool b)
    {
        s.set (P::e (e, P::On), b);
    };
    auto fx = [&] (int slot, int t, float m, float a, float b, float c)
    {
        s.set (P::gfx (slot, P::FxType), (float)t);
        s.set (P::gfx (slot, P::FxMix), m);
        s.set (P::gfx (slot, P::Fx1), a);
        s.set (P::gfx (slot, P::Fx2), b);
        s.set (P::gfx (slot, P::Fx3), c);
    };
    auto ramp = [&] (bool up)
    {
        for (int i = 0; i < 64; ++i)
        {
            const float x = (float)i / 63, y = std::pow (x, 1.4f + v);
            s.a[(size_t)Arr::motion (0, i)] = up ? y : 1 - y;
        }
        s.set (P::motion (0, P::MMode), 1);
        s.set (P::motion (0, P::MDiv), (float)(q > 0.6f ? 1 : 2));
    };
    fx (0, 14, 0.3f + q * 0.2f, 0.45f + q * 0.35f, 0.1f * v, 0.4f);
    switch (g.category)
    {
    case 0:
    case 2:
        s.set (P::T1, 0);
        s.set (P::Pos1, R (0, 0.3f));
        s.set (P::Sub, 0.8f);
        s.set (P::e (0, P::Coarse), g.category == 2 ? -24.0f : -12.0f);
        env (0, 0.001f, R (1.2f, 3), 0, 2.5f);
        s.set (P::e (0, P::Cut), R (300, 900));
        s.set (P::e (0, P::Drive), 0.3f + 0.5f * q);
        s.set (P::e (0, P::FS), 0);
        s.set (P::e (0, P::FD), R (0.08f, 0.25f));
        s.set (P::e (0, P::FEnv), 0.5f);
        s.mod (0, sFil1, P::e (0, P::Coarse), R (0.15f, 0.35f));
        on (2, true);
        s.set (P::TxMode, 1);
        s.set (P::TxSample, r.uni() < 0.5f ? 1.0f : 5.0f);
        s.set (P::TxPos, 0);
        s.set (P::e (2, P::Coarse), R (-24, -7));
        env (2, 0.001f, R (0.6f, 2), 0, 1.5f);
        s.set (P::Noise, g.category == 0 ? 0.25f * q : 0);
        fx (1, 19, 0.35f, 0.7f, 0.3f, 0.8f);
        s.set (P::MSat, 0.4f * q);
        break;
    case 1:
        s.set (P::T1, 0);
        s.set (P::Pos1, 0);
        s.set (P::Sub, 0.6f);
        env (0, 0.005f, 6, 0.4f, 1.5f);
        ramp (false);
        s.mod (0, sMot1, P::e (0, P::Coarse), R (0.25f, 0.4f));
        s.set (P::e (0, P::Coarse), -30);
        s.set (P::e (0, P::Drive), 0.2f + 0.4f * q);
        break;
    case 3:
    case 4:
    case 5:
        on (3, true);
        s.set (P::MuAlgo, (float)r.below (5));
        s.set (P::MuSeed, R (0, 100));
        s.set (P::e (3, P::Uni), 5);
        s.set (P::e (3, P::Det), R (15, 45));
        s.set (P::Lvl1, R (0, 0.4f));
        s.set (P::Noise, 0.3f + 0.4f * q);
        s.set (P::e (0, P::FType), 3);
        ramp (g.category != 4);
        for (int e : { 0, 3 })
        {
            env (e, g.category == 3 ? 3.5f : 0.4f, 1, 1, 0.8f);
            s.set (P::e (e, P::Cut), 350);
            s.set (P::e (e, P::Res), R (0.2f, 0.6f));
            s.mod (e == 0 ? 0 : 1, sMot1, P::e (e, P::Cut), R (0.4f, 0.65f));
        }
        if (g.category != 5)
            s.mod (2, sMot1, P::e (3, P::Coarse), R (0.15f, 0.33f));
        s.mod (3, sMot1, P::MuInt, 0.5f * q);
        fx (1, 10, 0.3f, R (0.1f, 0.4f), 0.5f, 0.7f);
        break;
    case 6:
    case 10:
        s.set (P::T1, (float)(r.uni() < 0.5f ? 10 : 12));
        s.set (P::Pos1, R (0.1f, 0.6f));
        s.set (P::e (0, P::Coarse), g.category == 6 ? -12.0f : 0.0f);
        s.set (P::e (0, P::Uni), 4);
        s.set (P::e (0, P::Cut), R (400, 2500));
        on (2, true);
        s.set (P::TxSample, (float)(r.uni() < 0.5f ? 0 : 5));
        s.set (P::TxSize, R (0.2f, 0.6f));
        s.set (P::TxDens, R (10, 30));
        s.set (P::TxPosR, 0.4f);
        for (int e : { 0, 2 })
            env (e, R (1.5f, 3.5f), 2, 0.9f, R (3, 6));
        s.set (P::e (0, P::Level), g.category == 6 ? 0.7f : 0.35f);
        evolutionVar (s, g, r);
        break;
    case 7:
        on (1, true);
        spectralVar (s, g, r);
        s.set (P::SpStretch, R (0.05f, 0.3f));
        s.set (P::e (1, P::Uni), 3);
        s.set (P::e (1, P::Det), R (30, 90));
        s.set (P::e (0, P::Level), 0.3f);
        s.set (P::T1, 6);
        s.set (P::Pos1, R (0.3f, 1));
        for (int e : { 0, 1 })
            env (e, R (1.5f, 4), 2, 1, 2.5f);
        addMod (s, sChaos, P::SpShift, 0.08f * q);
        evolutionVar (s, g, r);
        break;
    case 8:
        on (0, false);
        on (1, true);
        s.set (P::SpCount, 48);
        s.set (P::SpStretch, R (0.3f, 1));
        s.set (P::SpShift, R (-120, 200));
        s.set (P::SpTilt, R (-3, 1));
        env (1, 0.001f, R (1.5f, 4), 0, 3);
        on (2, true);
        s.set (P::TxMode, 1);
        s.set (P::TxSample, 1);
        s.set (P::TxPos, 0);
        s.set (P::e (2, P::Coarse), R (-12, 5));
        env (2, 0.001f, 2, 0, 2);
        fx (1, 6, 0.2f + 0.3f * v, R (0.4f, 0.8f), 0.1f, 0.4f);
        break;
    case 9:
        s.set (P::Lvl1, 0);
        s.set (P::Noise, 1);
        env (0, 0.001f, R (0.1f, 0.6f), 0, 0.3f);
        s.set (P::e (0, P::FType), r.uni() < 0.5f ? 3.0f : 1.0f);
        s.set (P::e (0, P::Cut), R (600, 6000));
        s.set (P::e (0, P::FEnv), R (-0.5f, 0.6f));
        s.set (P::e (0, P::Res), R (0.1f, 0.6f));
        fx (1, 2, 0.6f, 0.4f, 0.4f, 0.5f);
        break;
    default:
        on (0, false);
        on (2, true);
        s.set (P::TxMode, 1);
        s.set (P::TxSample, (float)(r.uni() < 0.6f ? 1 : 4));
        s.set (P::TxRev, 1);
        s.set (P::TxPos, 0);
        s.set (P::e (2, P::Coarse), R (-12, 0));
        env (2, 0.4f, 1, 1, 0.1f);
        s.set (P::e (2, P::Cut), R (3000, 12000));
        fx (1, 14, 0.4f, 0.7f, 0.3f, 0.3f);
        break;
    }
    return s;
}
std::vector<Variation> generate (const Snapshot& src, const Wavetable::Frames* tab, const Settings& g, int count)
{
    std::vector<Variation> out;
    for (int i = 0; i < count; ++i)
    {
        Rng r (g.seed * 131u + (uint32_t)i * 17u + (uint32_t)g.module * 1009u);
        Variation v;
        v.snap = src;
        v.name = (g.module == cinematic ? cinematicNames[g.category] : moduleNames[g.module]) + " " + String (g.seed) + "." +
                 String (i + 1);
        switch (g.module)
        {
        case waveMutation:
        {
            const auto base = tab != nullptr && ! tab->empty() ? *tab : Wavetable::factory (0);
            v.table = std::make_shared<Wavetable::Frames> (mutate (base, g, r));
            v.tableSlot = g.tableSlot;
            v.snap.set (P::T1, (float)(14 + g.tableSlot));
            v.snap.set (P::e (0, P::On), 1);
            if (v.snap[P::Lvl1] < 0.2f)
                v.snap.set (P::Lvl1, 0.7f);
            break;
        }
        case spectral:
            spectralVar (v.snap, g, r);
            break;
        case texture:
            textureVar (v.snap, g, r);
            break;
        case evolution:
            evolutionVar (v.snap, g, r);
            break;
        case cinematic:
            v.snap = cinematicVar (g, r);
            break;
        default:
            related (v.snap, g, r);
            break;
        }
        out.push_back (std::move (v));
    }
    return out;
}
} // namespace Generator
