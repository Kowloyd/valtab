#include "Params.h"
#include <map>
using juce::String;
using juce::StringArray;
namespace P
{
const StringArray engineNames { "ORGANIC", "SPECTRAL", "TEXTURE", "MUTATION" };
const StringArray tableNames { "Analog Morph",  "Pulse Width", "Harmonic Sweep", "Vowels",   "FM Glass", "Sync Sweep",
                               "Inharmonic",    "Noise Bands", "Chebyshev",      "Drawbars", "Fractal",  "Bit Lattice",
                               "Bowed Strings", "Procedural",  "User 1",         "User 2",   "User 3",   "User 4" };
const StringArray sampleNames { "Breath Choir", "Struck Metal", "Bowed Wood", "Rain Glass", "Tape Piano",
                                "Deep Tunnel",  "User 1",       "User 2",     "User 3",     "User 4" };
const StringArray filterNames { "Off",    "Low-pass",          "High-pass", "Band-pass", "Notch",
                                "Ladder", "State Variable 24", "Comb",      "Formant" };
const StringArray mutationNames { "Procedural Sines", "Wavefolder",  "Phase Distortion", "Frequency Warp", "Fractal",
                                  "Chaotic Map",      "Bitwise XOR", "Pulsar",           "Feedback FM",    "Crackle Field" };
const StringArray textureModes { "Granular", "Sample One-shot", "Sample Loop", "Sample Ping-pong" };
// The last three need FFT blocks or impulse responses and are only offered in the global rack.
const StringArray fxNames {
    "Empty",          "Analog Distortion", "Multiband Distortion", "Saturation",    "Wavefolder",       "Frequency Shifter",
    "Ring Modulator", "Bit Crusher",       "Tape Saturation",      "Chorus",        "Flanger",          "Phaser",
    "Granular Delay", "Multitap Delay",    "Shimmer Reverb",       "Freeze Reverb", "Feedback Network", "Stereo Imager",
    "Spectral Delay", "Convolution Reverb"
};
const StringArray divNames { "8/1", "4/1",  "2/1",  "1/1",  "1/2",   "1/2.",  "1/2T", "1/4",   "1/4.", "1/4T",
                             "1/8", "1/8.", "1/8T", "1/16", "1/16.", "1/16T", "1/32", "1/32.", "1/32T" };
const StringArray spectralNames { "Off", "Freeze", "Blur", "Shatter", "Shift", "Stretch", "Gate", "Mutation", "Resynthesis" };
const StringArray sourceNames {
    "None",      "LFO 1",      "LFO 2",           "LFO 3",        "LFO 4",        "Motion 1",     "Motion 2",     "Motion 3",
    "Motion 4",  "Random 1",   "Random 2",        "Step Mod 1",   "Step Mod 2",   "Chaos",        "Sequencer",    "Arpeggiator",
    "Velocity",  "Aftertouch", "Poly Aftertouch", "MPE Pressure", "MPE Slide",    "Pitch Bend",   "Mod Wheel",    "Key Track",
    "Amp Env 1", "Amp Env 2",  "Amp Env 3",       "Amp Env 4",    "Filter Env 1", "Filter Env 2", "Filter Env 3", "Filter Env 4"
};

double divBeats (int i)
{
    static const double b[] = { 32,  16,   8,       4,    2,     3,       4.0 / 3, 1,      1.5,     2.0 / 3,
                                0.5, 0.75, 1.0 / 3, 0.25, 0.375, 1.0 / 6, 0.125,   0.1875, 1.0 / 12 };
    return b[juce::jlimit (0, 18, i)];
}

StringArray fxLabels (int t)
{
    static const char* l[][3] = { { "", "", "" },
                                  { "Drive", "Tone", "Bias" },
                                  { "Low", "Mid", "High" },
                                  { "Drive", "Tone", "Output" },
                                  { "Folds", "Symmetry", "Tone" },
                                  { "Shift", "Feedback", "Stereo" },
                                  { "Freq", "Shape", "Spread" },
                                  { "Bits", "Rate", "Jitter" },
                                  { "Drive", "Wow", "Loss" },
                                  { "Rate", "Depth", "Voices" },
                                  { "Rate", "Depth", "Feedback" },
                                  { "Rate", "Depth", "Feedback" },
                                  { "Time", "Feedback", "Scatter" },
                                  { "Time", "Feedback", "Taps" },
                                  { "Decay", "Shimmer", "Damp" },
                                  { "Decay", "Freeze", "Damp" },
                                  { "Size", "Feedback", "Tone" },
                                  { "Width", "Haas", "Bass mono" },
                                  { "Time", "Feedback", "Tilt" },
                                  { "Length", "Tone", "Density" } };
    t = juce::jlimit (0, (int)std::size (l) - 1, t);
    return { l[t][0], l[t][1], l[t][2] };
}

String Def::text (float v) const
{
    if (! choices.isEmpty())
        return choices[juce::roundToInt (v)];
    if (discrete)
        return String (juce::roundToInt (v));
    if (unit == "Hz")
        return v >= 1000 ? String (v / 1000.0f, 2) + " kHz" : String (v, v < 20 ? 2 : 0) + " Hz";
    if (unit == "s")
        return v < 1 ? String (juce::roundToInt (v * 1000)) + " ms" : String (v, 2) + " s";
    if (unit == "%")
        return String (juce::roundToInt (v * 100)) + " %";
    return String (v, std::abs (hi - lo) > 20 ? 1 : 2) + (unit.isEmpty() ? "" : " " + unit);
}

static std::vector<Def> build()
{
    std::vector<Def> v ((size_t)kNum);
    auto set =
        [&] (int i, const String& id, const String& n, float lo, float hi, float def, const String& unit = {}, float centre = 0)
    {
        Def d;
        d.id = id;
        d.name = n;
        d.lo = lo;
        d.hi = hi;
        d.def = def;
        d.unit = unit;
        if (centre != 0)
            d.skew = std::log (0.5f) / std::log ((centre - lo) / (hi - lo));
        jassert (v[(size_t)i].id.isEmpty());
        v[(size_t)i] = d;
    };
    auto pct = [&] (int i, const String& id, const String& n, float def, float lo = 0)
    {
        set (i, id, n, lo, 1, def, "%");
    };
    auto cho = [&] (int i, const String& id, const String& n, const StringArray& c, int def)
    {
        set (i, id, n, 0, (float)c.size() - 1, (float)def);
        v[(size_t)i].choices = c;
        v[(size_t)i].discrete = true;
    };
    auto num = [&] (int i, const String& id, const String& n, int lo, int hi, int def)
    {
        set (i, id, n, (float)lo, (float)hi, (float)def);
        v[(size_t)i].discrete = true;
    };
    auto tog = [&] (int i, const String& id, const String& n, bool def)
    {
        cho (i, id, n, { "Off", "On" }, def);
    };

    for (int k = 0; k < 4; ++k)
    {
        static const char* cap[] = { "Organic ", "Spectral ", "Texture ", "Mutation " };
        const String p = "e" + String (k + 1) + "_", c = cap[k];
        tog (e (k, On), p + "on", c + "On", k == 0);
        pct (e (k, Level), p + "level", c + "Level", 0.7f);
        set (e (k, Pan), p + "pan", c + "Pan", -1, 1, 0);
        num (e (k, Coarse), p + "coarse", c + "Coarse", -36, 36, 0);
        v[(size_t)e (k, Coarse)].discrete = false;
        set (e (k, Fine), p + "fine", c + "Fine", -100, 100, 0, "ct");
        set (e (k, A), p + "a", c + "Attack", 0.001f, 15, k == 2 ? 0.05f : 0.004f, "s", 0.6f);
        set (e (k, D), p + "d", c + "Decay", 0.002f, 15, 0.5f, "s", 0.8f);
        pct (e (k, S), p + "s", c + "Sustain", 0.8f);
        set (e (k, R), p + "r", c + "Release", 0.003f, 20, 0.3f, "s", 0.8f);
        cho (e (k, FType), p + "ftype", c + "Filter", filterNames, 1);
        set (e (k, Cut), p + "cut", c + "Cutoff", 20, 20000, 14000, "Hz", 900);
        pct (e (k, Res), p + "res", c + "Resonance", 0.1f);
        pct (e (k, Drive), p + "drive", c + "Drive", 0);
        pct (e (k, KTrk), p + "ktrk", c + "Key Tracking", 0);
        pct (e (k, FEnv), p + "fenv", c + "Env Amount", 0, -1);
        set (e (k, FA), p + "fa", c + "Filter Attack", 0.001f, 15, 0.004f, "s", 0.6f);
        set (e (k, FD), p + "fd", c + "Filter Decay", 0.002f, 15, 0.4f, "s", 0.8f);
        pct (e (k, FS), p + "fs", c + "Filter Sustain", 0.3f);
        set (e (k, FR), p + "fr", c + "Filter Release", 0.003f, 20, 0.3f, "s", 0.8f);
        num (e (k, Uni), p + "uni", c + "Unison", 1, 8, 1);
        set (e (k, Det), p + "det", c + "Unison Detune", 0, 100, 15, "ct", 25);
        pct (e (k, Spr), p + "spr", c + "Unison Spread", 0.7f);
        pct (e (k, Vel), p + "vel", c + "Velocity", 0.6f);
        tog (e (k, Out), p + "out", c + "Direct Out", true);
        for (int s = 0; s < 3; ++s)
        {
            const String q = p + "fx" + String (s + 1) + "_", d = c + "FX" + String (s + 1) + " ";
            StringArray types (fxNames);
            types.removeRange (18, 2);
            tog (efx (k, s, FxOn), q + "on", d + "On", true);
            cho (efx (k, s, FxType), q + "type", d + "Type", types, 0);
            pct (efx (k, s, FxMix), q + "mix", d + "Mix", 0.5f);
            pct (efx (k, s, Fx1), q + "p1", d + "1", 0.4f);
            pct (efx (k, s, Fx2), q + "p2", d + "2", 0.4f);
            pct (efx (k, s, Fx3), q + "p3", d + "3", 0.5f);
        }
        for (int b = 0; b < 4; ++b)
            if (b != k)
                pct (send (k, b), "send" + String (k + 1) + String (b + 1), "Send " + String (k + 1) + " > " + String (b + 1), 0);
    }
    for (int o = 0; o < 2; ++o)
    {
        const int b = o == 0 ? T1 : T2;
        const String p = "osc" + String (o + 1) + "_", c = "Osc " + String (o + 1) + " ";
        cho (b, p + "table", c + "Table", tableNames, o == 0 ? 0 : 1);
        pct (b + 1, p + "pos", c + "Position", o == 0 ? 0.66f : 0.3f);
        num (b + 2, p + "coarse", c + "Coarse", -36, 36, 0);
        v[(size_t)b + 2].discrete = false;
        set (b + 3, p + "fine", c + "Fine", -100, 100, o == 0 ? 0 : 6.0f, "ct");
        pct (b + 4, p + "level", c + "Level", o == 0 ? 0.8f : 0.0f);
        pct (b + 5, p + "phase", c + "Phase", 0);
    }
    cho (FmMode, "fm_mode", "Osc 2>1 Mode", { "Phase Mod", "Frequency Mod", "Ring Mod" }, 0);
    pct (FmAmt, "fm_amt", "Osc 2>1 Amount", 0);
    tog (Sync, "sync", "Hard Sync", false);
    pct (Sub, "sub", "Sub Level", 0);
    pct (Noise, "noise", "Noise Level", 0);

    set (SpCount, "sp_count", "Partials", 1, 64, 32);
    v[SpCount].skew = 0.7f;
    set (SpTilt, "sp_tilt", "Spectral Tilt", -12, 6, -3, "dB");
    set (SpOdd, "sp_odd", "Odd / Even", -1, 1, 0);
    set (SpStretch, "sp_stretch", "Stretch", -1, 1, 0);
    set (SpShift, "sp_shift", "Shift", -500, 500, 0, "Hz");
    set (SpFormF, "sp_formf", "Formant Freq", 80, 8000, 900, "Hz", 900);
    pct (SpFormA, "sp_forma", "Formant Amount", 0);
    pct (SpMorph, "sp_morph", "Morph A > B", 0);
    set (SpAnimR, "sp_animr", "Animate Rate", 0.02f, 12, 0.4f, "Hz", 1);
    pct (SpAnimA, "sp_anima", "Animate Depth", 0);
    pct (SpDist, "sp_dist", "Harmonic Distortion", 0);
    pct (SpPhase, "sp_phase", "Phase Scatter", 0.3f);

    cho (TxMode, "tx_mode", "Playback Mode", textureModes, 0);
    cho (TxSample, "tx_sample", "Sample", sampleNames, 0);
    pct (TxPos, "tx_pos", "Position", 0.25f);
    pct (TxPosR, "tx_posr", "Position Random", 0.08f);
    set (TxSize, "tx_size", "Grain Size", 0.005f, 1, 0.12f, "s", 0.12f);
    set (TxDens, "tx_dens", "Density", 1, 200, 24, "Hz", 25);
    set (TxPitch, "tx_pitch", "Grain Pitch", -24, 24, 0, "st");
    pct (TxPitR, "tx_pitr", "Pitch Random", 0);
    pct (TxRev, "tx_rev", "Reverse Chance", 0);
    pct (TxPan, "tx_pan", "Pan Spread", 0.6f);
    pct (TxShape, "tx_shape", "Envelope Shape", 0.2f);
    set (TxScan, "tx_scan", "Scan Speed", -2, 2, 0.15f, "x");
    tog (TxFreeze, "tx_freeze", "Freeze", false);
    pct (TxStart, "tx_start", "Start", 0);
    pct (TxEnd, "tx_end", "End", 1);
    tog (TxKey, "tx_key", "Key Tracking", true);

    cho (MuAlgo, "mu_algo", "Algorithm", mutationNames, 0);
    pct (MuInt, "mu_int", "Intensity", 0.35f);
    pct (MuPD, "mu_pd", "Phase Distortion", 0);
    pct (MuWarp, "mu_warp", "Frequency Warp", 0);
    pct (MuFold, "mu_fold", "Wavefold", 0);
    pct (MuRing, "mu_ring", "Ring Mod", 0);
    set (MuRatio, "mu_ratio", "Ring Ratio", 0.125f, 8, 1.5f, "x", 1);
    pct (MuAM, "mu_am", "Amplitude Mod", 0);
    set (MuBits, "mu_bits", "Bit Depth", 1, 16, 16, "bit");
    pct (MuSRR, "mu_srr", "Rate Reduction", 0);
    pct (MuChaos, "mu_chaos", "Chaos", 0);
    set (MuSeed, "mu_seed", "Mutation Seed", 0, 100, 7);

    set (Master, "master", "Master Volume", -60, 6, -6, "dB", -12);
    set (Width, "width", "Stereo Width", 0, 2, 1, "x");
    pct (MSat, "msat", "Master Saturation", 0);
    set (MLow, "mlow", "Low Band", -12, 12, 0, "dB");
    set (MMid, "mmid", "Mid Band", -12, 12, 0, "dB");
    set (MHigh, "mhigh", "High Band", -12, 12, 0, "dB");
    pct (MComp, "mcomp", "Multiband Compression", 0);
    tog (Limiter, "limiter", "Limiter", true);
    set (Tempo, "tempo", "Internal Tempo", 40, 240, 120, "BPM"); // used only when the host supplies no tempo
    cho (VMode, "vmode", "Voice Mode", { "Poly", "Mono", "Legato" }, 0);
    cho (Polyphony, "poly", "Polyphony", { "8", "12", "16", "24" }, 2);
    cho (Priority, "prio", "Note Priority", { "Last", "Low", "High" }, 0);
    set (Glide, "glide", "Glide", 0, 5, 0, "s", 0.3f);
    num (Bend, "bend", "Bend Range", 0, 24, 2);
    tog (MpeOn, "mpe", "MPE", false);
    cho (Quality, "quality", "Quality", { "ECO", "NORMAL", "HIGH" }, 1);
    tog (MidiOut, "midiout", "MIDI Out", false);
    cho (RouteMode, "route", "Routing", { "Parallel", "Serial", "Hybrid" }, 0);
    cho (GType, "gtype", "Global Filter", filterNames, 0);
    set (GCut, "gcut", "Global Cutoff", 20, 20000, 20000, "Hz", 900);
    pct (GRes, "gres", "Global Resonance", 0.1f);
    cho (SxMode, "sx_mode", "Spectral Process", spectralNames, 0);
    pct (SxAmt, "sx_amt", "Spectral Amount", 0.5f);
    pct (SxParam, "sx_param", "Spectral Character", 0.5f);
    pct (SxMix, "sx_mix", "Spectral Mix", 1);
    cho (FxPar, "fx_par", "Rack Mode", { "Serial", "Parallel" }, 0);
    tog (RouteFb, "route_fb", "Engine Feedback", false); // hybrid edges that close a loop run through a 32-sample delay
    cho (IrUser, "ir_user", "Convolution Source", { "Generated space", "User impulse" }, 0);
    for (int k = 0; k < 4; ++k)
    {
        static const char* cap[] = { "Organic ", "Spectral ", "Texture ", "Mutation " };
        const String p = "e" + String (k + 1) + "_sx_", c = String (cap[k]) + "Spectral ";
        cho (esx (k, EMode), p + "mode", c + "Process", spectralNames, 0);
        pct (esx (k, EAmt), p + "amt", c + "Amount", 0.5f);
        pct (esx (k, EParam), p + "param", c + "Character", 0.5f);
        pct (esx (k, EMix), p + "mix", c + "Mix", 1);
    }
    tog (MorphOn, "morph_on", "Scene Morph", false);
    pct (MorphX, "morph_x", "Morph X", 0);
    pct (MorphY, "morph_y", "Morph Y", 0);
    pct (MorphAmt, "morph_amt", "Morph Amount", 1);
    set (MorphSmooth, "morph_smooth", "Morph Smoothing", 0.01f, 5, 0.1f, "s", 0.5f);
    for (int i = 0; i < 4; ++i)
    {
        const String p = "lfo" + String (i + 1) + "_", c = "LFO " + String (i + 1) + " ";
        cho (lfo (i, LShape), p + "shape", c + "Shape",
             { "Sine", "Triangle", "Saw", "Reverse Saw", "Square", "Sample & Hold", "Smooth Random", "Drawn" }, 0);
        set (lfo (i, LRate), p + "rate", c + "Rate", 0.01f, 40, i == 0 ? 2.0f : 0.5f, "Hz", 2);
        tog (lfo (i, LSync), p + "sync", c + "Sync", false);
        cho (lfo (i, LDiv), p + "div", c + "Division", divNames, 7);
        cho (lfo (i, LMode), p + "mode", c + "Mode", { "Free Loop", "Note Loop", "One Shot", "Ping Pong" }, 0);
        pct (lfo (i, LPhase), p + "phase", c + "Phase", 0);
        pct (lfo (i, LDepth), p + "depth", c + "Depth", 1);
        const String q = "mot" + String (i + 1) + "_", d = "Motion " + String (i + 1) + " ";
        cho (motion (i, MDiv), q + "div", d + "Length", divNames, 3);
        pct (motion (i, MSmooth), q + "smooth", d + "Smooth", 1);
        pct (motion (i, MPhase), q + "phase", d + "Phase", 0);
        cho (motion (i, MMode), q + "mode", d + "Mode", { "Loop", "One Shot" }, 0);
    }
    for (int i = 0; i < 2; ++i)
    {
        const String n (i + 1);
        set (rnd (i, RRate), "rnd" + n + "_rate", "Random " + n + " Rate", 0.05f, 40, 2, "Hz", 3);
        pct (rnd (i, RSmooth), "rnd" + n + "_smooth", "Random " + n + " Smooth", 0.5f);
        cho (step (i, SDiv), "stp" + n + "_div", "Step Mod " + n + " Division", divNames, 13);
        pct (step (i, SGlide), "stp" + n + "_glide", "Step Mod " + n + " Glide", 0.1f);
    }
    set (ChaosRate, "chaos_rate", "Chaos Rate", 0.02f, 10, 0.6f, "Hz", 1);

    tog (ArpOn, "arp_on", "Arpeggiator", false);
    cho (ArpMode, "arp_mode", "Arp Mode",
         { "Up", "Down", "Up/Down", "Down/Up", "Up and Down", "Random", "As Played", "Chord", "Order", "Custom" }, 0);
    tog (ArpSync, "arp_sync", "Arp Sync", true);
    cho (ArpDiv, "arp_div", "Arp Division", divNames, 10);
    set (ArpRate, "arp_rate", "Arp Free Rate", 0.25f, 40, 8, "Hz", 6);
    num (ArpOct, "arp_oct", "Arp Octaves", 1, 4, 1);
    set (ArpGate, "arp_gate", "Arp Gate", 0.05f, 1, 0.6f, "%");
    pct (ArpSwing, "arp_swing", "Arp Swing", 0);
    pct (ArpHuman, "arp_human", "Arp Humanize", 0);
    pct (ArpVel, "arp_velvar", "Arp Velocity Variation", 0);
    pct (ArpProb, "arp_prob", "Arp Probability", 1);
    pct (ArpRnd, "arp_rnd", "Arp Randomize", 0);
    cho (ArpDir, "arp_dir", "Arp Pattern Direction", { "Forward", "Reverse", "Ping Pong", "Random" }, 0);
    num (ArpLen, "arp_len", "Arp Pattern Length", 1, 16, 16);
    tog (ArpRetrig, "arp_retrig", "Arp Retrigger", true);
    tog (ArpLatch, "arp_latch", "Arp Latch", false);

    tog (SeqOn, "seq_on", "Sequencer", false);
    cho (SeqMode, "seq_mode", "Seq Mode", { "Note", "Pitch", "Rhythmic", "Modulation", "Hybrid" }, 0);
    tog (SeqSync, "seq_sync", "Seq Sync", true);
    cho (SeqDiv, "seq_div", "Seq Division", divNames, 13);
    set (SeqRate, "seq_rate", "Seq Free Rate", 0.25f, 40, 8, "Hz", 6);
    pct (SeqSwing, "seq_swing", "Seq Swing", 0);
    pct (SeqHuman, "seq_human", "Seq Humanize", 0);
    cho (SeqPoly, "seq_poly", "Seq Input", { "Each Note", "Full Chord", "Lowest Note", "Highest Note", "Latest Note" }, 1);
    cho (SeqTrig, "seq_trig", "Seq Start", { "First Note (legato)", "Every Note", "Host Position" }, 0);
    tog (SeqLatch, "seq_latch", "Seq Latch", false);
    num (SeqLen, "seq_len", "Seq Length", 1, 16, 16);
    cho (SeqDir, "seq_dir", "Seq Direction", { "Forward", "Reverse", "Ping Pong", "Random" }, 0);
    cho (SeqPat, "seq_pat", "Seq Pattern", { "A", "B", "C", "D" }, 0);
    for (int s = 0; s < 8; ++s)
    {
        const String q = "fx" + String (s + 1) + "_", d = "FX " + String (s + 1) + " ";
        tog (gfx (s, FxOn), q + "on", d + "On", true);
        cho (gfx (s, FxType), q + "type", d + "Type", fxNames, 0);
        pct (gfx (s, FxMix), q + "mix", d + "Mix", 0.35f);
        pct (gfx (s, Fx1), q + "p1", d + "1", 0.4f);
        pct (gfx (s, Fx2), q + "p2", d + "2", 0.4f);
        pct (gfx (s, Fx3), q + "p3", d + "3", 0.5f);
    }
    // Destination list: every continuous parameter defined so far.
    StringArray dst { "None" };
    for (int i = 0; i < matStart; ++i)
        if (! v[(size_t)i].discrete)
            dst.add (v[(size_t)i].name);
    for (int m = 0; m < 32; ++m)
    {
        const String q = "m" + String (m + 1) + "_", d = "Mod " + String (m + 1) + " ";
        tog (mat (m, MxOn), q + "on", d + "On", true);
        cho (mat (m, MxSrc), q + "src", d + "Source", sourceNames, 0);
        cho (mat (m, MxDst), q + "dst", d + "Destination", dst, 0);
        pct (mat (m, MxAmt), q + "amt", d + "Amount", 0, -1);
        cho (mat (m, MxCurve), q + "curve", d + "Curve",
             { "Linear", "Exponential", "Logarithmic", "S-Curve", "Unipolar +", "Unipolar -" }, 0);
    }
    for (auto& d : v)
    {
        juce::ignoreUnused (d);
        jassert (d.id.isNotEmpty());
    }
    return v;
}
const std::vector<Def>& defs()
{
    static const auto v = build();
    return v;
}
const std::vector<int>& modDestParams()
{
    static const auto v = []
    {
        std::vector<int> r { -1 };
        for (int i = 0; i < matStart; ++i)
            if (! defs()[(size_t)i].discrete)
                r.push_back (i);
        return r;
    }();
    return v;
}
const StringArray& modDestNames()
{
    return defs()[(size_t)mat (0, MxDst)].choices;
}
int destForParam (int p)
{
    auto& d = modDestParams();
    for (int i = 1; i < (int)d.size(); ++i)
        if (d[(size_t)i] == p)
            return i;
    return 0;
}
int find (const String& id)
{
    static const auto m = []
    {
        std::map<String, int> r;
        for (int i = 0; i < kNum; ++i)
            r[defs()[(size_t)i].id] = i;
        return r;
    }();
    auto it = m.find (id);
    return it == m.end() ? -1 : it->second;
}
juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    for (auto& d : defs())
    {
        const juce::ParameterID pid { d.id, 1 };
        if (d.choices.size() == 2 && d.choices[0] == "Off")
            l.add (std::make_unique<juce::AudioParameterBool> (pid, d.name, d.def > 0.5f));
        else if (! d.choices.isEmpty())
            l.add (std::make_unique<juce::AudioParameterChoice> (pid, d.name, d.choices, (int)d.def));
        else if (d.discrete)
            l.add (std::make_unique<juce::AudioParameterInt> (pid, d.name, (int)d.lo, (int)d.hi, (int)d.def));
        else
        {
            const auto* pd = &d;
            l.add (std::make_unique<juce::AudioParameterFloat> (
                pid, d.name, juce::NormalisableRange<float> (d.lo, d.hi, 0.0f, d.skew), d.def,
                juce::AudioParameterFloatAttributes()
                    .withStringFromValueFunction ([pd] (float x, int) { return pd->text (x); })
                    .withValueFromStringFunction (
                        [pd] (const String& s)
                        {
                            float x = s.getFloatValue();
                            const auto t = s.toLowerCase();
                            if (pd->unit == "Hz" && t.contains ("k"))
                                x *= 1000;
                            if (pd->unit == "s" && t.contains ("ms"))
                                x *= 0.001f;
                            if (pd->unit == "%")
                                x *= 0.01f;
                            return x;
                        })));
        }
    }
    return l;
}
} // namespace P
