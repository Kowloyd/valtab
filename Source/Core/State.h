#pragma once
#include "Params.h"
#include "Arrays.h"

/** Complete sound: every parameter (real units) plus all drawn data. Used for scenes, variations and A/B compare. */
struct Snapshot
{
    std::vector<float> v;
    Arr::Table a {};
    Snapshot()
    {
        for (auto& d : P::defs())
            v.push_back (d.def);
        for (int i = 0; i < Arr::kSize; ++i)
            a[(size_t)i] = Arr::defaultCell (i);
    }
    float& operator[] (int i) { return v[(size_t)i]; }
    float operator[] (int i) const { return v[(size_t)i]; }
    void set (int i, float x)
    {
        const auto& d = P::defs()[(size_t)i];
        x = juce::jlimit (d.lo, d.hi, x);
        v[(size_t)i] = d.discrete ? std::round (x) : x;
    }
    /** "id=value id=value ..." - compact text form used by factory presets. Unknown ids are reported by the tests. */
    bool apply (const juce::String& text)
    {
        bool ok = true;
        for (auto& t : juce::StringArray::fromTokens (text, " \n", ""))
        {
            if (t.trim().isEmpty())
                continue;
            const int i = P::find (t.upToFirstOccurrenceOf ("=", false, false));
            const auto x = t.fromFirstOccurrenceOf ("=", false, false);
            if (i < 0 || x.isEmpty())
            {
                ok = false;
                DBG ("bad preset token " + t);
                continue;
            }
            set (i, x.getFloatValue());
        }
        return ok;
    }
    void mod (int row, int src, int dstParam, float amt, int curve = 0)
    {
        set (P::mat (row, P::MxSrc), (float)src);
        set (P::mat (row, P::MxDst), (float)P::destForParam (dstParam));
        set (P::mat (row, P::MxAmt), amt);
        set (P::mat (row, P::MxCurve), (float)curve);
    }
};
struct Scene
{
    std::vector<std::atomic<float>> v;
    Arr::Shared a;
    std::atomic<bool> filled { false };
    Scene() : v ((size_t)P::kNum)
    {
        for (int i = 0; i < P::kNum; ++i)
            v[(size_t)i] = P::defs()[(size_t)i].def;
    }
    void store (const Snapshot& s)
    {
        filled = false;
        for (int i = 0; i < P::kNum; ++i)
            v[(size_t)i].store (s[i], std::memory_order_relaxed);
        a.copyFrom (s.a);
        filled = true;
    }
    void load (Snapshot& s) const
    {
        for (int i = 0; i < P::kNum; ++i)
            s[i] = v[(size_t)i].load (std::memory_order_relaxed);
        a.copyTo (s.a);
    }
};
