#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>

/*  Central parameter registry.
    Every automatable value lives in one flat table. DSP reads plain floats by index, the host sees
    juce::AudioProcessorParameters with the same order. Indices below kNumVoiceParams can be modulated
    per voice; everything else is modulated globally. Never reorder: saved sessions rely on string IDs. */
namespace P
{
// ---- per engine (x4) ----
enum Eng
{
    On,
    Level,
    Pan,
    Coarse,
    Fine,
    A,
    D,
    S,
    R,
    FType,
    Cut,
    Res,
    Drive,
    KTrk,
    FEnv,
    FA,
    FD,
    FS,
    FR,
    Uni,
    Det,
    Spr,
    Vel,
    Out,
    kEng
};
inline constexpr int e (int engine, int p)
{
    return engine * kEng + p;
}

enum Index
{
    orgStart = 4 * kEng,
    T1 = orgStart,
    Pos1,
    Crs1,
    Fin1,
    Lvl1,
    Phs1,
    T2,
    Pos2,
    Crs2,
    Fin2,
    Lvl2,
    Phs2,
    FmMode,
    FmAmt,
    Sync,
    Sub,
    Noise,
    spStart,
    SpCount = spStart,
    SpTilt,
    SpOdd,
    SpStretch,
    SpShift,
    SpFormF,
    SpFormA,
    SpMorph,
    SpAnimR,
    SpAnimA,
    SpDist,
    SpPhase,
    txStart,
    TxMode = txStart,
    TxSample,
    TxPos,
    TxPosR,
    TxSize,
    TxDens,
    TxPitch,
    TxPitR,
    TxRev,
    TxPan,
    TxShape,
    TxScan,
    TxFreeze,
    TxStart,
    TxEnd,
    TxKey,
    muStart,
    MuAlgo = muStart,
    MuInt,
    MuPD,
    MuWarp,
    MuFold,
    MuRing,
    MuRatio,
    MuAM,
    MuBits,
    MuSRR,
    MuChaos,
    MuSeed,
    sendStart,
    kNumVoiceParams = sendStart + 12,

    Master = kNumVoiceParams,
    Width,
    MSat,
    MLow,
    MMid,
    MHigh,
    MComp,
    Limiter,
    Tempo,
    VMode,
    Polyphony,
    Priority,
    Glide,
    Bend,
    MpeOn,
    Quality,
    MidiOut,
    RouteMode,
    GType,
    GCut,
    GRes,
    SxMode,
    SxAmt,
    SxParam,
    SxMix,
    FxPar,
    RouteFb,
    IrUser,
    esxStart,
    MorphOn = esxStart + 16,
    MorphX,
    MorphY,
    MorphAmt,
    MorphSmooth,
    lfoStart,
    motionStart = lfoStart + 4 * 7,
    rndStart = motionStart + 4 * 4,
    stepStart = rndStart + 2 * 2,
    ChaosRate = stepStart + 2 * 2,
    arpStart,
    ArpOn = arpStart,
    ArpMode,
    ArpSync,
    ArpDiv,
    ArpRate,
    ArpOct,
    ArpGate,
    ArpSwing,
    ArpHuman,
    ArpVel,
    ArpProb,
    ArpRnd,
    ArpDir,
    ArpLen,
    ArpRetrig,
    ArpLatch,
    seqStart,
    SeqOn = seqStart,
    SeqMode,
    SeqSync,
    SeqDiv,
    SeqRate,
    SeqSwing,
    SeqHuman,
    SeqPoly,
    SeqTrig,
    SeqLatch,
    SeqLen,
    SeqDir,
    SeqPat,
    efxStart,                     // 4 engines x 3 slots
    gfxStart = efxStart + 12 * 6, // 8 global slots
    matStart = gfxStart + 8 * 6,  // 32 modulation assignments
    kNum = matStart + 32 * 5
};
enum Lfo
{
    LShape,
    LRate,
    LSync,
    LDiv,
    LMode,
    LPhase,
    LDepth
};
enum Motion
{
    MDiv,
    MSmooth,
    MPhase,
    MMode
};
enum Rnd
{
    RRate,
    RSmooth
};
enum Stp
{
    SDiv,
    SGlide
};
enum Fx
{
    FxOn,
    FxType,
    FxMix,
    Fx1,
    Fx2,
    Fx3,
    kFx
};
enum Mat
{
    MxOn,
    MxSrc,
    MxDst,
    MxAmt,
    MxCurve,
    kMat
};
inline constexpr int lfo (int i, int p)
{
    return lfoStart + i * 7 + p;
}
inline constexpr int motion (int i, int p)
{
    return motionStart + i * 4 + p;
}
inline constexpr int rnd (int i, int p)
{
    return rndStart + i * 2 + p;
}
inline constexpr int step (int i, int p)
{
    return stepStart + i * 2 + p;
}
inline constexpr int efx (int eng, int slot, int p)
{
    return efxStart + (eng * 3 + slot) * kFx + p;
}
inline constexpr int gfx (int slot, int p)
{
    return gfxStart + slot * kFx + p;
}
enum Esx
{
    EMode,
    EAmt,
    EParam,
    EMix
};
/** Spectral processor on one engine bus. */
inline constexpr int esx (int engine, int p) { return esxStart + engine * 4 + p; }
inline constexpr int mat (int row, int p)
{
    return matStart + row * kMat + p;
}
/** Send amount from engine a into engine b (a != b). */
inline constexpr int send (int a, int b)
{
    return sendStart + a * 3 + (b > a ? b - 1 : b);
}

struct Def
{
    juce::String id, name, unit;
    float lo = 0, hi = 1, def = 0, skew = 1;
    juce::StringArray choices;
    bool discrete = false;
    float norm (float v) const
    {
        const float n = juce::jlimit (0.0f, 1.0f, (v - lo) / (hi - lo));
        return skew == 1.0f ? n : std::pow (n, skew);
    }
    float real (float n) const
    {
        n = juce::jlimit (0.0f, 1.0f, n);
        return lo + (hi - lo) * (skew == 1.0f ? n : std::pow (n, 1.0f / skew));
    }
    juce::String text (float v) const;
};
const std::vector<Def>& defs();
const juce::StringArray& modDestNames(); // index 0 = none
const std::vector<int>& modDestParams(); // same order, value = parameter index (-1 = none)
int destForParam (int param);            // inverse lookup, 0 when not modulatable
int find (const juce::String& id);       // -1 when unknown
juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

extern const juce::StringArray engineNames, tableNames, sampleNames, filterNames, mutationNames, fxNames, divNames, spectralNames,
    sourceNames, textureModes;
inline constexpr int kUserTables = 4, kUserSamples = 4;
/** Length in quarter notes of a musical division index. */
double divBeats (int index);
/** Labels of the three macro controls for an effect type. */
juce::StringArray fxLabels (int type);
} // namespace P
