#pragma once
#include <atomic>
#include <array>

/*  All drawable data (partials, motion lanes, user LFOs, step patterns) lives in one flat float table.
    The GUI writes atomics; the audio thread copies them into a private working table once per block. */
namespace Arr
{
enum StepLane
{
    SOn,
    SVel,
    SGate,
    SProb,
    SPitch,
    SOct,
    SRatchet,
    SAccent,
    STie,
    SSlide,
    SLen,
    SMod,
    kSeqLanes
};
enum ArpLane
{
    AOn,
    AVel,
    AGate,
    AOct,
    AProb,
    ARatchet,
    AAccent,
    ATie,
    AIndex,
    kArpLanes
};
inline constexpr int partialA = 0, partialB = 64, partialTune = 128, partialPhase = 192, lfoUser = 256, motionLane = 512,
                     stepMod = 768, seqSteps = 800, arpSteps = seqSteps + 4 * kSeqLanes * 16, kSize = arpSteps + kArpLanes * 16;
inline constexpr int lfo (int i, int n)
{
    return lfoUser + i * 64 + n;
}
inline constexpr int motion (int i, int n)
{
    return motionLane + i * 64 + n;
}
inline constexpr int stp (int i, int n)
{
    return stepMod + i * 16 + n;
}
inline constexpr int seq (int pat, int lane, int s)
{
    return seqSteps + (pat * kSeqLanes + lane) * 16 + s;
}
inline constexpr int arp (int lane, int s)
{
    return arpSteps + lane * 16 + s;
}

using Table = std::array<float, (size_t)kSize>;
/** Legal range of one cell; every write from GUI, presets or files goes through clampCell. */
inline void range (int i, float& lo, float& hi)
{
    lo = 0;
    hi = 1;
    if (i >= partialTune && i < partialPhase)
    {
        lo = -1;
    }
    else if (i >= lfoUser && i < seqSteps)
    {
        lo = -1;
    }
    else if (i >= seqSteps && i < arpSteps)
    {
        const int l = ((i - seqSteps) / 16) % kSeqLanes;
        if (l == SPitch)
        {
            lo = -24;
            hi = 24;
        }
        if (l == SOct)
        {
            lo = -3;
            hi = 3;
        }
        if (l == SRatchet)
        {
            lo = 1;
            hi = 8;
        }
        if (l == SLen)
        {
            lo = 1;
            hi = 8;
        }
        if (l == SMod)
            lo = -1;
        if (l == SGate)
            lo = 0.05f;
    }
    else if (i >= arpSteps)
    {
        const int l = (i - arpSteps) / 16;
        if (l == AOct)
        {
            lo = -3;
            hi = 3;
        }
        if (l == ARatchet)
        {
            lo = 1;
            hi = 8;
        }
        if (l == AIndex)
        {
            lo = 0;
            hi = 15;
        }
        if (l == AGate)
            lo = 0.05f;
    }
}
inline float clampCell (int i, float v)
{
    float lo, hi;
    range (i, lo, hi);
    return v >= lo ? (v <= hi ? v : hi) : lo; // also maps NaN to lo
}
inline float defaultCell (int i)
{
    if (i < partialB)
        return 1.0f;
    if (i < partialTune)
        return ((i - partialB) % 3 == 0) ? 1.0f : 0.15f;
    if (i < lfoUser)
        return 0.0f;
    if (i < motionLane)
    {
        const float x = (float)((i - lfoUser) % 64) / 64.0f;
        return 1.0f - 2.0f * x;
    }
    if (i < stepMod)
    {
        const float x = (float)((i - motionLane) % 64) / 63.0f;
        return 2.0f * x - 1.0f;
    }
    if (i < seqSteps)
        return ((i - stepMod) % 16) / 7.5f - 1.0f;
    if (i < arpSteps)
    {
        const int l = ((i - seqSteps) / 16) % kSeqLanes;
        return l == SOn                     ? 1.0f
               : l == SVel                  ? 0.8f
               : l == SGate                 ? 0.6f
               : l == SProb                 ? 1.0f
               : l == SRatchet || l == SLen ? 1.0f
                                            : 0.0f;
    }
    const int l = (i - arpSteps) / 16, s = (i - arpSteps) % 16;
    return l == AOn        ? 1.0f
           : l == AVel     ? 0.8f
           : l == AGate    ? 1.0f
           : l == AProb    ? 1.0f
           : l == ARatchet ? 1.0f
           : l == AIndex   ? (float)(s % 4)
                           : 0.0f;
}
struct Shared
{
    std::array<std::atomic<float>, (size_t)kSize> v;
    Shared() { reset(); }
    void reset()
    {
        for (int i = 0; i < kSize; ++i)
            v[(size_t)i].store (defaultCell (i), std::memory_order_relaxed);
    }
    float get (int i) const { return v[(size_t)i].load (std::memory_order_relaxed); }
    void set (int i, float x) { v[(size_t)i].store (clampCell (i, x), std::memory_order_relaxed); }
    void copyTo (Table& t) const
    {
        for (size_t i = 0; i < t.size(); ++i)
            t[i] = v[i].load (std::memory_order_relaxed);
    }
    void copyFrom (const Table& t)
    {
        for (int i = 0; i < kSize; ++i)
            set (i, t[(size_t)i]);
    }
};
} // namespace Arr
