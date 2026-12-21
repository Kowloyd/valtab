#pragma once
#include "../Core/Params.h"
#include "../Core/Arrays.h"
#include "../Utilities/Dsp.h"

enum Src
{
    sNone,
    sLfo1,
    sMot1 = 5,
    sRnd1 = 9,
    sStp1 = 11,
    sChaos = 13,
    sSeq,
    sArp,
    sVel,
    sAT,
    sPolyAT,
    sMpeP,
    sMpeS,
    sBend,
    sWheel,
    sKey,
    sAmp1,
    sFil1 = 28,
    kNumSrc = 32
};

/** Global modulation generators, advanced once per tick. Per-voice sources are filled in by Voice. */
class ModEngine
{
public:
    void reset() { *this = ModEngine(); }
    void noteStart (bool first)
    {
        for (auto& l : lfo)
            l.note = true;
        if (first)
            for (auto& m : mot)
                m.note = true;
    }
    void tick (const float* p, const Arr::Table& arr, int n, double sr, double beat, bool playing, float* src)
    {
        const float dt = (float)n / (float)sr, dBeat = dt * bpm / 60;
        for (int i = 0; i < 4; ++i)
        {
            auto& l = lfo[i];
            const int mode = (int)p[P::lfo (i, P::LMode)];
            const float len = (float)P::divBeats ((int)p[P::lfo (i, P::LDiv)]);
            const bool sync = p[P::lfo (i, P::LSync)] > 0.5f;
            const float inc = sync ? dBeat / len : p[P::lfo (i, P::LRate)] * dt;
            if (l.note)
            {
                if (mode == 1 || mode == 2)
                {
                    l.ph = 0;
                    l.cyc = 0;
                }
                l.note = false;
            }
            if (sync && playing && (mode == 0 || mode == 3))
            {
                const double c = beat / len;
                l.cyc = (int64_t)std::floor (c);
                l.ph = (float)(c - std::floor (c));
            }
            else
            {
                l.ph += inc;
                while (l.ph >= 1)
                {
                    l.ph -= 1;
                    ++l.cyc;
                }
            }
            float ph = l.ph;
            int64_t cyc = l.cyc;
            if (mode == 2 && cyc > 0)
            {
                ph = 0.99999f;
                cyc = 0;
            }
            if (mode == 3 && (cyc & 1))
                ph = 1 - ph;
            ph += p[P::lfo (i, P::LPhase)];
            if (ph >= 1)
                ph -= 1;
            phase[i] = ph;
            float y = 0;
            const uint32_t c = (uint32_t)cyc, id = 100 + (uint32_t)i;
            switch ((int)p[P::lfo (i, P::LShape)])
            {
            case 0:
                y = sin01 (ph);
                break;
            case 1:
                y = 1 - 4 * std::fabs (wrap01 (ph + 0.25f) - 0.5f);
                break;
            case 2:
                y = 1 - 2 * ph;
                y = -y;
                break;
            case 3:
                y = 1 - 2 * ph;
                break;
            case 4:
                y = ph < 0.5f ? 1.0f : -1.0f;
                break;
            case 5:
                y = hash01 (c, id) * 2 - 1;
                break;
            case 6:
            {
                const float t = ph * ph * (3 - 2 * ph);
                y = lerp (hash01 (c, id), hash01 (c + 1, id), t) * 2 - 1;
                break;
            }
            default:
                y = lane (&arr[(size_t)Arr::lfo (i, 0)], 64, ph, 1.0f, true);
                break;
            }
            // Short slew removes the click of square / S&H edges without rounding the shape audibly.
            l.y += (y * p[P::lfo (i, P::LDepth)] - l.y) * (1 - std::exp (-dt / 0.0012f));
            src[sLfo1 + i] = l.y;
        }
        for (int i = 0; i < 4; ++i)
        {
            auto& m = mot[i];
            const double len = P::divBeats ((int)p[P::motion (i, P::MDiv)]);
            const bool once = p[P::motion (i, P::MMode)] > 0.5f;
            if (m.note)
            {
                m.note = false;
                if (once || ! playing)
                    m.pos = 0;
            }
            if (playing && ! once)
                m.pos = beat / len;
            else
                m.pos += dBeat / len;
            double ph = once ? std::min (m.pos, 0.99999) : m.pos - std::floor (m.pos);
            ph += p[P::motion (i, P::MPhase)];
            ph -= std::floor (ph);
            motionPhase[i] = (float)ph;
            const float y = lane (&arr[(size_t)Arr::motion (i, 0)], 64, (float)ph, p[P::motion (i, P::MSmooth)], ! once);
            m.y += (y - m.y) * (1 - std::exp (-dt / 0.002f));
            src[sMot1 + i] = m.y;
        }
        for (int i = 0; i < 2; ++i)
        {
            auto& r = rnd[i];
            r.ph += p[P::rnd (i, P::RRate)] * dt;
            if (r.ph >= 1)
            {
                r.ph -= std::floor (r.ph);
                r.a = r.b;
                r.b = rng.bi();
            }
            const float sm = p[P::rnd (i, P::RSmooth)], t = sm < 0.01f ? 1.0f : std::min (1.0f, r.ph / sm);
            src[sRnd1 + i] = lerp (r.a, r.b, t * t * (3 - 2 * t));
            auto& s = stp[i];
            const double len = P::divBeats ((int)p[P::step (i, P::SDiv)]);
            s.pos = playing ? beat / len : s.pos + dBeat / len;
            const int k = (int)((int64_t)std::floor (s.pos) & 15);
            stepPos[i] = k;
            const float g = p[P::step (i, P::SGlide)] * 0.2f + 0.0015f;
            s.y += (arr[(size_t)Arr::stp (i, k)] - s.y) * (1 - std::exp (-dt / g));
            src[sStp1 + i] = s.y;
        }
        // Lorenz attractor, integrated in small fixed steps so it stays on the attractor at any rate or buffer size.
        for (float left = p[P::ChaosRate] * dt * 1.2f; left > 0; left -= 0.005f)
        {
            const float h = std::min (left, 0.005f), dx = 10 * (cy - cx), dy = cx * (28 - cz) - cy, dz = cx * cy - 2.6667f * cz;
            cx += dx * h;
            cy += dy * h;
            cz += dz * h;
        }
        if (! (std::fabs (cx) < 100))
        {
            cx = 1;
            cy = 1;
            cz = 20;
        }
        src[sChaos] = clampv (cx / 19.0f, -1.0f, 1.0f);
    }
    static float lane (const float* v, int n, float ph, float smooth, bool loop)
    {
        const float x = ph * (float)n;
        const int i = clampv ((int)x, 0, n - 1), j = i + 1 < n ? i + 1 : (loop ? 0 : i);
        float t = x - (float)i;
        t = smooth < 0.01f ? 0 : clampv ((t - (1 - smooth)) / smooth, 0.0f, 1.0f);
        t = t * t * (3 - 2 * t);
        return lerp (v[i], v[j], t);
    }
    static float curve (int c, float x)
    {
        switch (c)
        {
        case 1:
            return x * std::fabs (x);
        case 2:
            return x < 0 ? -std::sqrt (-x) : std::sqrt (x);
        case 3:
            return x * (1.5f - 0.5f * x * x);
        case 4:
            return 0.5f + 0.5f * x;
        case 5:
            return -(0.5f + 0.5f * x);
        default:
            return x;
        }
    }
    float bpm = 120, phase[4] = {}, motionPhase[4] = {};
    int stepPos[2] = {};

private:
    struct L
    {
        float ph = 0, y = 0;
        int64_t cyc = 0;
        bool note = false;
    } lfo[4];
    struct M
    {
        double pos = 0;
        float y = 0;
        bool note = false;
    } mot[4], stp[2];
    struct Rn
    {
        float ph = 0, a = 0, b = 0.3f;
    } rnd[2];
    float cx = 1, cy = 1.5f, cz = 20;
    Rng rng { 4242 };
};
