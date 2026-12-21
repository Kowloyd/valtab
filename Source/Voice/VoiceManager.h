#pragma once
#include "Voice.h"

/** Allocates 24 preconstructed voices; handles poly, mono and legato with note priority and stealing. */
class VoiceManager
{
public:
    static constexpr int kVoices = 24;
    VoiceShared shared;
    int limit = 16, mode = 0, priority = 0;
    float glide = 0;
    void prepare()
    {
        for (auto& v : voices)
            v.prepare();
        numHeld = 0;
        lastPitch = -1;
    }
    void noteOn (int id, int note, float vel, int chan, bool slide)
    {
        ++clock;
        const float from = (glide > 0.0005f || slide) ? lastPitch : -1.0f;
        if (mode == 0)
        {
            auto& v = pick (note, chan, id);
            v.start (id, note, vel, chan, shared, false, from);
            v.age = clock;
            newest = &v;
            lastPitch = (float)note;
            return;
        }
        if (numHeld == 32)
            removeHeld (held[0].id);
        held[numHeld++] = { id, note, chan, vel };
        playMono (true, from, slide);
    }
    void noteOff (int id) { doOff (id); }
    void releaseAll()
    {
        numHeld = 0;
        for (auto& v : voices)
            if (v.active && v.held)
                v.release();
    }
    void setMode (int m)
    {
        if (m != mode)
        {
            releaseAll();
            mode = m;
        }
    }
    int activeCount() const
    {
        int n = 0;
        for (auto& v : voices)
            n += v.active;
        return n;
    }
    int heldCount() const
    {
        int n = 0;
        for (auto& v : voices)
            n += v.active && v.held;
        return n;
    }
    void render (float* const L[4], float* const R[4], int n)
    {
        for (auto& v : voices)
            if (v.active)
            {
                shared.ctx.isNewest = &v == newest;
                v.render (shared, L, R, n);
            }
    }
    Voice* newest = nullptr;

private:
    struct H
    {
        int id, note, chan;
        float vel;
    };
    void doOff (int id)
    {
        if (mode == 0)
        {
            for (auto& v : voices)
                if (v.active && v.held && v.id == id)
                    v.release();
            return;
        }
        removeHeld (id);
        auto& v = voices[0];
        if (numHeld == 0)
        {
            for (auto& x : voices)
                if (x.active && x.held)
                    x.release();
        }
        else if (v.id == id)
            playMono (false, glide > 0.0005f ? v.pitch : -1.0f, false);
    }
    void removeHeld (int id)
    {
        for (int i = 0; i < numHeld; ++i)
            if (held[i].id == id)
            {
                for (int j = i; j + 1 < numHeld; ++j)
                    held[j] = held[j + 1];
                --numHeld;
                return;
            }
    }
    void playMono (bool isNew, float from, bool slide)
    {
        int best = numHeld - 1;
        if (priority > 0)
            for (int i = 0; i < numHeld; ++i)
                if (priority == 1 ? held[i].note < held[best].note : held[i].note > held[best].note)
                    best = i;
        const auto& h = held[best];
        auto& v = voices[0];
        if (isNew && best != numHeld - 1 && v.active && v.held)
            return;
        for (int i = 1; i < kVoices; ++i)
            if (voices[i].active && voices[i].held)
                voices[i].release();
        const bool legato = v.active && v.held && (mode == 2 || ! isNew);
        const float cur = v.pitch;
        v.start (h.id, h.note, h.vel, h.chan, shared, legato, from >= 0 ? (v.active && v.held ? cur : from) : -1.0f);
        v.age = clock;
        newest = &v;
        lastPitch = (float)h.note;
        (void)slide;
    }
    Voice& pick (int note, int chan, int id)
    {
        for (auto& v : voices)
            if (v.active && v.id == id)
                return v; // same source note again: reuse, never double
        int n = 0;
        for (auto& v : voices)
            n += v.active;
        if (n < limit)
        {
            for (auto& v : voices)
                if (! v.active)
                    return v;
        }
        (void)note;
        (void)chan;
        Voice* best = nullptr;
        float score = 1e9f; // quietest released voice first, then the oldest held one
        for (auto& v : voices)
            if (v.active)
            {
                const float s = v.held ? 10 + (float)(1.0 / (1.0 + (double)(clock - v.age))) * 5 + v.loudness() : v.loudness();
                if (s < score)
                {
                    score = s;
                    best = &v;
                }
            }
        return *best;
    }
    Voice voices[kVoices];
    H held[32];
    int numHeld = 0;
    uint64_t clock = 0;
    float lastPitch = -1;
};
