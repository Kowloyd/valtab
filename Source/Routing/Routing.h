#pragma once
#include "../Core/Params.h"

/** Turns the 4x4 send matrix into a safe processing order. Edges are accepted strongest first; an edge that would
    close a loop is rejected, so a feedback cycle can never reach the audio path. Fixed size, allocation free. */
struct RoutingPlan
{
    int order[4] = { 0, 1, 2, 3 };
    float send[4][4] = {};
    bool rejected[4][4] = {};
    float fb[4][4] = {}; // loop-closing edges, delayed by one control tick
    bool out[4] = { true, true, true, true };

    /** p holds at least the per-voice parameters; mode and feedback come from the global part. */
    static RoutingPlan resolve (const float* p, int mode, bool feedback)
    {
        RoutingPlan r;
        bool on[4];
        for (int e = 0; e < 4; ++e)
        {
            on[e] = p[P::e (e, P::On)] > 0.5f;
            r.out[e] = on[e];
        }
        if (mode == 0)
            return r;
        if (mode == 1) // chain 1 > 2 > 3 > 4, skipping inactive engines
        {
            int prev = -1;
            for (int e = 0; e < 4; ++e)
                if (on[e])
                {
                    if (prev >= 0)
                    {
                        r.send[prev][e] = 1;
                        r.out[prev] = false;
                    }
                    prev = e;
                }
            return r;
        }
        bool reach[4][4] = {}, seen[4][4] = {};
        for (int step = 0; step < 12; ++step)
        {
            int ba = -1, bb = -1;
            float best = 1e-4f;
            for (int a = 0; a < 4; ++a)
                for (int b = 0; b < 4; ++b)
                    if (a != b && on[a] && on[b] && ! seen[a][b] && p[P::send (a, b)] > best)
                    {
                        best = p[P::send (a, b)];
                        ba = a;
                        bb = b;
                    }
            if (ba < 0)
                break;
            seen[ba][bb] = true;
            if (reach[bb][ba])
            {
                r.rejected[ba][bb] = true;
                if (feedback)
                    r.fb[ba][bb] = std::min (best, 0.92f);
                continue;
            }
            r.send[ba][bb] = best;
            reach[ba][bb] = true;
            for (int k = 0; k < 4; ++k)
                for (int i = 0; i < 4; ++i)
                    for (int j = 0; j < 4; ++j)
                        reach[i][j] = reach[i][j] || (reach[i][k] && reach[k][j]);
        }
        for (int e = 0; e < 4; ++e)
            r.out[e] = on[e] && p[P::e (e, P::Out)] > 0.5f;
        bool done[4] = {};
        int n = 0;
        while (n < 4)
            for (int e = 0; e < 4; ++e)
                if (! done[e])
                {
                    bool ok = true;
                    for (int a = 0; a < 4; ++a)
                        if (r.send[a][e] > 0 && ! done[a])
                            ok = false;
                    if (ok)
                    {
                        done[e] = true;
                        r.order[n++] = e;
                    }
                }
        return r;
    }
};
