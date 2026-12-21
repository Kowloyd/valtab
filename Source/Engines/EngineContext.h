#pragma once
#include "../Core/Params.h"
#include "../Core/Arrays.h"
#include "../Wavetable/Wavetable.h"
#include "../AudioImport/Sample.h"

/** Everything an engine may read while rendering. Pointers stay valid for one processBlock only. */
struct EngineContext
{
    double sr = 48000;
    int quality = 1;
    float bpm = 120;
    std::array<const Wavetable*, 18> tables {};
    std::array<const Sample*, 10> samples {};
    const Arr::Table* arr = nullptr;
    std::array<std::atomic<float>, 32>* grainView = nullptr; // GUI feedback, written by the newest voice
    bool isNewest = false;
};
/** Symmetric unison layout shared by all engines: u in -1..1. */
inline float unisonPos (int i, int n)
{
    return n < 2 ? 0.0f : 2.0f * (float)i / (float)(n - 1) - 1.0f;
}
inline void panGains (float p, float& l, float& r)
{
    p = clampv (p, -1.0f, 1.0f);
    l = std::sqrt (0.5f * (1 - p));
    r = std::sqrt (0.5f * (1 + p));
}
