#pragma once
#include "../Engines/Organic.h"
#include "../Engines/Spectral.h"
#include "../Engines/Texture.h"
#include "../Engines/Mutation.h"
#include "../Modulation/ModEngine.h"
#include "../Routing/Routing.h"
#include "Envelope.h"
#include "Filter.h"

struct ActiveMod
{
    int src, dst, curve;
    float amt;
}; // pre-filtered matrix rows, rebuilt per tick
struct VoiceShared
{
    EngineContext ctx;
    const float* base = nullptr;
    const float* gp = nullptr; // all parameters after global modulation
    const float* src = nullptr;
    const ActiveMod* mods = nullptr;
    int numMods = 0;
    float seqPitch = 0, seqGate = 1, globalBend = 0, glideCoef = 1, slideCoef = 0.02f;
    float chanBend[17] = {}, chanPress[17] = {}, chanSlide[17] = {}, polyAT[128] = {};
    bool mpe = false;
};
/** One of 24 voices. Owns an instance of each engine, plus filter and envelopes per engine. */
class Voice
{
public:
    void prepare()
    {
        for (auto& f : filter)
            f.reset();
        for (auto& d : declick)
            d.reset();
        for (auto& e : amp)
            e.kill();
        active = held = false;
    }
    void start (int noteId, int noteNum, float velocity, int channel, const VoiceShared&, bool legato, float glideFrom);
    void release()
    {
        held = false;
        for (auto& e : amp)
            e.off();
        for (auto& e : fil)
            e.off();
    }
    /** Adds n <= kTick samples into four stereo engine buses. */
    void render (const VoiceShared&, float* const busL[4], float* const busR[4], int n);
    float loudness() const
    {
        float m = 0;
        for (auto& e : amp)
            m = std::max (m, e.level());
        return m;
    }

    bool active = false, held = false;
    int id = -1, note = 60, chan = 1;
    float vel = 0;
    uint64_t age = 0;
    float pitch = 60;
    float lastSrc[kNumSrc] = {};

private:
    OrganicEngine org;
    SpectralEngine spc;
    TextureEngine tex;
    MutationEngine mut;
    Filter filter[4];
    Envelope amp[4], fil[4];
    Declick declick[4];
    float gainZ[4] = {}, panL[4] = {}, panR[4] = {}, discreteZ[4] = {}, seqGateZ = 1;
    float vp[P::kNumVoiceParams];
    bool engineLive[4] = {}, sliding = false, lfoFresh = true;
    float lfoPh[4] = {}, lfoY[4] = {}, fbRing[4][2][64] = {};
    int64_t lfoCyc[4] = {};
    int fbW = 0;
    uint32_t seed = 1;
};
