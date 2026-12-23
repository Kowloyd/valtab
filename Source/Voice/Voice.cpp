#include "Voice.h"

void Voice::start (int noteId, int noteNum, float velocity, int channel, const VoiceShared& s, bool legato, float glideFrom)
{
    const bool wasActive = active;
    id = noteId;
    note = noteNum;
    vel = velocity;
    chan = channel;
    held = true;
    active = true;
    pitch = glideFrom >= 0 ? glideFrom : (float)noteNum;
    sliding = glideFrom >= 0 && s.glideCoef >= 0.999f;
    if (legato && wasActive)
        return;
    seed = seed * 1664525u + (uint32_t)noteNum * 7919u + 1013904223u;
    seqGateZ = s.seqGate;
    for (int i = 0; i < 4; ++i)
    {
        lfoPh[i] = 0;
        lfoCyc[i] = 0;
    }
    lfoFresh = true;
    std::fill (&fbRing[0][0][0], &fbRing[0][0][0] + 4 * 2 * 64, 0.0f);
    for (int e = 0; e < 4; ++e)
    {
        if (wasActive)
            declick[e].arm();
        else
        {
            filter[e].reset();
            declick[e].reset();
            gainZ[e] = -1;
            panL[e] = -1;
        }
        amp[e].on();
        fil[e].on();
        engineLive[e] = false;
    }
    org.start (seed, true);
    spc.start (seed + 1, true, *s.ctx.arr, s.base[P::SpPhase]);
    tex.start (seed + 2);
    mut.start (seed + 3, true);
}
void Voice::render (const VoiceShared& s, float* const busL[4], float* const busR[4], int n)
{
    const float* b = s.base;
    const float sr = (float)s.ctx.sr;
    std::copy (b, b + P::kNumVoiceParams, vp);
    float src[kNumSrc];
    std::copy (s.src, s.src + kNumSrc, src);
    const int ch = clampv (chan, 0, 16);
    src[sVel] = vel;
    src[sPolyAT] = s.polyAT[note & 127];
    src[sMpeP] = s.chanPress[ch];
    src[sMpeS] = s.chanSlide[ch];
    src[sKey] = (float)(note - 60) / 60.0f;
    for (int e = 0; e < 4; ++e)
    {
        src[sAmp1 + e] = amp[e].level();
        src[sFil1 + e] = fil[e].level();
    }
    // LFOs in Note Loop or One Shot mode run per voice, so every note of a chord starts its own cycle.
    const float dt = (float)n / sr;
    for (int i = 0; i < 4; ++i)
    {
        const float* g = s.gp;
        const int mode = (int)g[P::lfo (i, P::LMode)];
        if (mode != 1 && mode != 2)
            continue;
        const bool sync = g[P::lfo (i, P::LSync)] > 0.5f;
        const float inc = sync ? dt * s.ctx.bpm / 60 / (float)P::divBeats ((int)g[P::lfo (i, P::LDiv)]) : g[P::lfo (i, P::LRate)] * dt;
        float ph = lfoPh[i];
        int64_t cyc = lfoCyc[i];
        if (mode == 2 && cyc > 0)
            ph = 0.99999f;
        ph += g[P::lfo (i, P::LPhase)];
        if (ph >= 1)
            ph -= 1;
        const float y = ModEngine::shape ((int)g[P::lfo (i, P::LShape)], ph, (uint32_t)cyc + seed, 100 + (uint32_t)i, &(*s.ctx.arr)[(size_t)Arr::lfo (i, 0)]) * g[P::lfo (i, P::LDepth)];
        lfoY[i] = lfoFresh ? y : lfoY[i] + (y - lfoY[i]) * (1 - std::exp (-dt / 0.0012f));
        src[sLfo1 + i] = lfoY[i];
        lfoPh[i] += inc;
        while (lfoPh[i] >= 1)
        {
            lfoPh[i] -= 1;
            ++lfoCyc[i];
        }
    }
    lfoFresh = false;
    std::copy (src, src + kNumSrc, lastSrc);
    const auto& defs = P::defs();
    float acc[32];
    int dst[32], nd = 0; // several rows may target one parameter: sum first, then map
    for (int i = 0; i < s.numMods; ++i)
    {
        const auto& m = s.mods[i];
        if (m.dst >= P::kNumVoiceParams)
            continue;
        const float a = m.amt * ModEngine::curve (m.curve, src[m.src]);
        int k = 0;
        while (k < nd && dst[k] != m.dst)
            ++k;
        if (k == nd)
        {
            dst[nd] = m.dst;
            acc[nd++] = a;
        }
        else
            acc[k] += a;
    }
    for (int k = 0; k < nd; ++k)
    {
        const auto& d = defs[(size_t)dst[k]];
        vp[dst[k]] = d.real (d.norm (vp[dst[k]]) + acc[k]);
    }

    pitch += ((float)note - pitch) * (sliding ? s.slideCoef : s.glideCoef);
    if (std::fabs ((float)note - pitch) < 0.003f)
        pitch = (float)note;
    const float bend = s.mpe && ch > 1 ? s.chanBend[ch] * 48 + s.globalBend : s.globalBend, played = pitch + bend + s.seqPitch;
    const auto plan = RoutingPlan::resolve (vp, (int)s.gp[P::RouteMode], s.gp[P::RouteFb] > 0.5f);
    float out[4][2][kTick], env[kTick], fenv[kTick];
    const float inv = 1.0f / (float)n;
    bool any = false;
    const float g0 = seqGateZ, dg = (s.seqGate - g0) * inv;
    seqGateZ = s.seqGate;
    for (int oi = 0; oi < 4; ++oi)
    {
        const int e = plan.order[oi];
        const float* q = vp + e * P::kEng;
        float *L = out[e][0], *R = out[e][1];
        amp[e].render (env, n, q[P::A], q[P::D], q[P::S], q[P::R], sr);
        fil[e].render (fenv, n, q[P::FA], q[P::FD], q[P::FS], q[P::FR], sr);
        if (q[P::On] < 0.5f)
        {
            engineLive[e] = false;
            std::fill (L, L + n, 0.0f);
            std::fill (R, R + n, 0.0f);
            if (std::fabs (declick[e].lastL) + std::fabs (declick[e].lastR) > 1e-5f)
            {
                declick[e].arm();
                declick[e].process (L, R, n, 1 - 250 / sr);
                for (int i = 0; i < n; ++i)
                {
                    busL[e][i] += L[i];
                    busR[e][i] += R[i];
                }
                if (std::fabs (declick[e].lastL) < 1e-4f && std::fabs (declick[e].lastR) < 1e-4f)
                    declick[e].reset();
            }
            continue;
        }
        engineLive[e] = true;
        const float note1 = played + q[P::Coarse] + q[P::Fine] * 0.01f;
        const bool live = amp[e].active();
        if (live)
            switch (e)
            {
            case 0:
                org.render (s.ctx, vp, note1, L, R, n);
                break;
            case 1:
                spc.render (s.ctx, vp, note1, L, R, n);
                break;
            case 2:
                tex.render (s.ctx, vp, note1, L, R, n);
                break;
            default:
                mut.render (s.ctx, vp, note1, L, R, n);
                break;
            }
        else
        {
            std::fill (L, L + n, 0.0f);
            std::fill (R, R + n, 0.0f);
        }
        any = any || (live && ! (e == 2 && tex.finished() && ! held));
        bool fed = false;
        for (int a = 0; a < 4; ++a)
            if (plan.send[a][e] > 0)
            {
                fed = true;
                const float g = plan.send[a][e];
                for (int i = 0; i < n; ++i)
                {
                    L[i] += out[a][0][i] * g;
                    R[i] += out[a][1][i] * g;
                }
            }
        for (int a = 0; a < 4; ++a)
            if (plan.fb[a][e] > 0) // feedback from the previous control tick: 32 samples late, soft limited
            {
                fed = true;
                const float g = plan.fb[a][e];
                for (int i = 0; i < n; ++i)
                {
                    L[i] += softclip (fbRing[a][0][(fbW - kTick + i) & 63]) * g;
                    R[i] += softclip (fbRing[a][1][(fbW - kTick + i) & 63]) * g;
                }
            }
        if (live || fed)
        {
            const float oct = q[P::FEnv] * fenv[n - 1] * 7 + q[P::KTrk] * (played - 60) / 12;
            filter[e].process ((int)q[P::FType], q[P::Cut] * std::exp2 (oct), q[P::Res], q[P::Drive], sr, L, R, n);
        }
        // Amp envelope sits after the filter; incoming serial audio is shaped by this engine's envelope too.
        const float g1 = q[P::Level] * q[P::Level] * lerp (1.0f, vel * vel, q[P::Vel]) * 1.15f;
        if (gainZ[e] < 0)
            gainZ[e] = g1;
        const float gs = (g1 - gainZ[e]) * inv;
        for (int i = 0; i < n; ++i)
        {
            const float g = env[i] * (gainZ[e] + gs * (float)i) * (g0 + dg * (float)i);
            L[i] *= g;
            R[i] *= g;
        }
        gainZ[e] = g1;
        const float key = q[P::FType] * 1000 + (e == 0   ? vp[P::T1] * 31 + vp[P::T2] + vp[P::FmMode] * 7
                                                : e == 2 ? vp[P::TxMode] * 31 + vp[P::TxSample]
                                                : e == 3 ? vp[P::MuAlgo]
                                                         : 0);
        if (key != discreteZ[e])
        {
            if (discreteZ[e] != 0)
                declick[e].arm();
            discreteZ[e] = key;
        }
        declick[e].process (L, R, n, 1 - 250 / sr);
        float pl, pr;
        panGains (q[P::Pan], pl, pr);
        pl *= 1.4142f;
        pr *= 1.4142f;
        if (panL[e] < 0)
        {
            panL[e] = pl;
            panR[e] = pr;
        }
        const float dl = (pl - panL[e]) * inv, dr = (pr - panR[e]) * inv;
        if (plan.out[e])
            for (int i = 0; i < n; ++i)
            {
                busL[e][i] += L[i] * (panL[e] + dl * (float)i);
                busR[e][i] += R[i] * (panR[e] + dr * (float)i);
            }
        panL[e] = pl;
        panR[e] = pr;
    }
    for (int e = 0; e < 4; ++e)
        for (int i = 0; i < n; ++i)
        {
            fbRing[e][0][(fbW + i) & 63] = out[e][0][i];
            fbRing[e][1][(fbW + i) & 63] = out[e][1][i];
        }
    fbW = (fbW + n) & 63;
    if (! any)
    {
        active = false;
        for (auto& a : amp)
            a.kill();
    }
}
