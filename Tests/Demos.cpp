// Demo compositions. Every layer is its own plugin instance; layers are only levelled, summed and faded here.
#include "../Source/Core/Processor.h"
#include "../Source/Presets/PresetManager.h"
#include <iostream>

namespace
{
struct Note
{
    double t, len;
    int note;
    float vel;
    int chan = 1;
};
struct Auto
{
    const char* id;
    std::vector<std::pair<double, float>> pts;
};
struct Layer
{
    const char* name;
    float db; // loudness of the active parts in the mix
    juce::String body;
    std::vector<Note> notes;
    std::vector<Auto> autos;
    std::vector<juce::String> scenes; // up to four, enables morphing
    std::vector<Auto> bends;          // id is ignored, chan = index + 2 (MPE)
};
struct Piece
{
    const char* name;
    double bpm, secs, fadeIn, fadeOut;
    std::vector<Layer> layers;
};
struct Clock : juce::AudioPlayHead
{
    double bpm = 120, ppq = 0;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i;
        i.setBpm (bpm);
        i.setPpqPosition (ppq);
        i.setIsPlaying (true);
        return i;
    }
};
float at (const Auto& a, double t)
{
    if (t <= a.pts.front().first)
        return a.pts.front().second;
    for (size_t i = 1; i < a.pts.size(); ++i)
        if (t < a.pts[i].first)
        {
            const auto &p = a.pts[i - 1], &q = a.pts[i];
            return p.second + (q.second - p.second) * (float)((t - p.first) / (q.first - p.first));
        }
    return a.pts.back().second;
}
std::vector<Note> chord (double t, double len, std::initializer_list<int> n, float v = 0.75f)
{
    std::vector<Note> r;
    double k = 0;
    for (int x : n)
        r.push_back ({ t + 0.03 * k++, len, x, v });
    return r;
}
std::vector<Note> operator+ (std::vector<Note> a, const std::vector<Note>& b)
{
    a.insert (a.end(), b.begin(), b.end());
    return a;
}

juce::AudioBuffer<float> renderLayer (const Layer& l, const Piece& pc, double sr)
{
    auto own = std::make_unique<EwsProcessor>();
    auto& p = *own;
    Clock clock;
    clock.bpm = pc.bpm;
    p.setPlayHead (&clock);
    p.setNonRealtime (true);
    juce::StringArray bad;
    auto live = PresetManager::parse (l.body, &bad);
    for (size_t i = 0; i < l.scenes.size(); ++i)
        p.scenes[i].store (PresetManager::parse (l.scenes[i], &bad));
    if (! l.scenes.empty())
        live.set (P::MorphOn, 1);
    live.set (P::Quality, 2);
    live.set (P::Polyphony, 3);
    p.applySnapshot (live);
    p.ensureResources();
    p.prepareToPlay (sr, 128);
    for (auto& b : bad)
        std::cout << "  unknown token in " << l.name << ": " << b << std::endl;
    const int total = (int)(pc.secs * sr);
    juce::AudioBuffer<float> out (2, total), b (2, 128);
    std::vector<std::pair<int, juce::MidiMessage>> ev;
    for (auto& n : l.notes)
    {
        ev.push_back ({ (int)(n.t * sr), juce::MidiMessage::noteOn (n.chan, n.note, n.vel) });
        ev.push_back ({ (int)((n.t + n.len) * sr), juce::MidiMessage::noteOff (n.chan, n.note) });
    }
    for (int pos = 0; pos < total; pos += 128)
    {
        const double t = pos / sr;
        for (auto& a : l.autos)
        {
            const int i = P::find (a.id);
            if (i < 0)
            {
                std::cout << "  unknown automation " << a.id << std::endl;
                return out;
            }
            p.setValue (i, at (a, t));
        }
        juce::MidiBuffer m;
        for (size_t c = 0; c < l.bends.size(); ++c)
            m.addEvent (juce::MidiMessage::pitchWheel ((int)c + 2, juce::jlimit (0, 16383, 8192 + (int)(at (l.bends[c], t) / 48 * 8192))), 0);
        for (auto& e : ev)
            if (e.first >= pos && e.first < pos + 128)
                m.addEvent (e.second, e.first - pos);
        clock.ppq = t * pc.bpm / 60;
        p.processBlock (b, m);
        const int n = std::min (128, total - pos);
        for (int c = 0; c < 2; ++c)
            out.copyFrom (c, pos, b, c, 0, n);
    }
    // loudness of the active parts: mean of the 100 ms windows within 25 dB of the loudest one
    const int w = (int)(sr / 10);
    std::vector<float> e;
    float top = 1e-9f;
    for (int i = 0; i + w < total; i += w)
    {
        e.push_back (0.5f * (std::pow (out.getRMSLevel (0, i, w), 2.0f) + std::pow (out.getRMSLevel (1, i, w), 2.0f)));
        top = std::max (top, e.back());
    }
    double sum = 0;
    int cnt = 0;
    for (float x : e)
        if (x > top * 0.003f)
        {
            sum += x;
            ++cnt;
        }
    const float now = 10 * std::log10 ((float)(sum / std::max (1, cnt)) + 1e-12f), peak = out.getMagnitude (0, total);
    std::cout << "  " << l.name << ": active " << juce::String (now, 1) << " dB, peak " << juce::String (peak, 2) << ", active "
              << cnt * 100 / (int)e.size() << " % of the time" << std::endl;
    out.applyGain (std::min (juce::Decibels::decibelsToGain (l.db - now), 0.75f / std::max (peak, 1e-6f)));
    return out;
}

// clang-format off
std::vector<Piece> pieces()
{
    const juce::String hall = " fx1_type=14 fx1_mix=0.45 fx1_p1=0.78 fx1_p2=0.25 fx1_p3=0.45 ";
    return {
    { "1 - Suma pod ledom", 60, 66, 1.5, 7, {
        { "morph of four scenes", -19, "morph_smooth=0.6" + hall, chord (0.2, 21, { 38, 45, 52, 57 }) + chord (21.5, 19, { 34, 46, 53, 60 }) + chord (41, 20, { 31, 43, 50, 57, 65 }),
          { { "morph_x", { { 0, 0 }, { 9, 0.15f }, { 20, 1 }, { 32, 0.85f }, { 45, 0.05f }, { 60, 0.5f } } }, { "morph_y", { { 0, 0 }, { 11, 0.1f }, { 22, 0.2f }, { 34, 1 }, { 47, 0.9f }, { 60, 0.35f } } } },
          { "e2_on=1 e2_level=0 sp_count=20 e2_a=1.5 e2_r=4 e4_on=1 e4_level=0 e4_a=2 e4_r=4 osc1_table=12 osc1_pos=0.35 osc2_table=3 osc2_level=0.5 osc2_pos=0.2 e1_uni=5 e1_det=17 e1_a=2 e1_r=4 e1_cut=2100 e3_on=1 e3_level=0.6 tx_sample=0 tx_size=0.3 tx_dens=22 tx_posr=0.4 e3_a=2 e3_r=4 lfo1_rate=0.07 ~1>osc1_pos=0.35 ~13>e1_cut=0.12 fx2_type=9 fx2_mix=0.4" + hall,
            "e1_level=0 osc1_table=12 osc2_table=3 e1_a=2 e1_r=4 e3_on=1 e3_level=0.15 tx_sample=0 tx_posr=0.4 e3_a=2 e3_r=4 e2_on=1 e2_level=0.75 sp_count=46 sp_stretch=0.24 sp_shift=37 sp_anima=0.9 sp_animr=0.23 sp_forma=0.5 sp_formf=1400 e2_uni=2 e2_det=11 e2_a=1.5 e2_r=4 e4_on=1 e4_level=0.25 mu_algo=4 mu_int=0.5 e4_a=3 e4_r=4 e4_cut=1500 lfo2_rate=0.11 ~2>sp_stretch=0.05 ~13>sp_shift=0.06 fx2_type=5 fx2_mix=0.3 fx2_p1=0.54" + hall,
            "e1_level=0 osc1_table=12 osc2_table=3 e1_a=2 e1_r=4 e4_on=1 e4_level=0 e4_a=2 e4_r=4 e3_on=1 tx_sample=5 tx_size=0.5 tx_dens=30 tx_posr=0.9 tx_rev=0.7 tx_pitr=0.35 tx_pan=1 e3_a=2 e3_r=5 e3_cut=4200 e2_on=1 e2_level=0.35 e2_coarse=-12 sp_count=20 sp_anima=1 sp_animr=0.1 e2_a=2 e2_r=4 fx2_type=12 fx2_mix=0.35 fx2_p3=0.8" + hall,
            "e2_on=1 e2_level=0 sp_count=20 e2_a=2 e2_r=4 e3_on=1 e3_level=0.2 tx_sample=5 e3_a=2 e3_r=4 osc1_table=10 osc1_pos=0.6 e1_ftype=8 e1_cut=700 e1_res=0.6 e1_a=2 e1_r=4 e1_uni=3 e1_level=0.5 e4_on=1 e4_level=0.6 mu_algo=8 mu_int=0.55 mu_fold=0.25 mu_chaos=0.3 e4_cut=1900 e4_a=2 e4_r=4 e4_uni=4 e4_det=24 ~13>mu_int=0.35 ~5>e1_cut=0.3 fx2_type=11 fx2_mix=0.4" + hall } },
        { "ice drops", -27, "e1_on=0 e2_on=1 sp_count=14 sp_stretch=0.45 sp_tilt=-2 e2_a=0.001 e2_d=1.1 e2_s=0 e2_r=1.4 e2_ftype=0 seq_on=1 seq_poly=4 seq_div=12 seq_len=11 seq_human=0.6 fx1_type=12 fx1_mix=0.45 fx1_p1=0.5 fx1_p2=0.6 fx1_p3=0.7 fx2_type=14 fx2_mix=0.5 fx2_p1=0.8 fx2_p2=0.5 ~13>e2_pan=0.8 ~9>sp_stretch=0.12 #prob:.35,.15,.4,.1,.3,.2,.5,.1,.25,.35,.15 #pitch:0,7,14,-5,2,19,12,9,0,21,16 #ratchet:1,1,3,1,1,2,1,1,5,1,1 #vel:.6,.3,.7,.4,.5,.3,.8,.4,.5,.6,.3", { { 5, 17, 74, 0.7f }, { 22, 18, 77, 0.7f }, { 41, 18, 69, 0.7f } }, {}, {}, {} },
        { "sub", -24, "osc1_table=0 osc1_pos=0.08 sub=0.7 e1_a=3 e1_r=4 e1_cut=240 e1_drive=0.3 lfo1_rate=0.13 ~1>e1_level=0.12", { { 1, 20, 38, 0.8f }, { 21.5, 19, 34, 0.8f }, { 41, 19, 31, 0.8f } }, {}, {}, {} },
        { "reversed piano", -25, "e1_on=0 e3_on=1 tx_sample=4 tx_mode=1 tx_rev=1 tx_pos=0 e3_a=0.5 e3_r=0.4 e3_cut=6000 e3_uni=2 fx1_type=8 fx1_mix=0.7 fx1_p2=0.8 fx1_p3=0.5" + hall, chord (14, 4, { 57, 64 }) + chord (30, 4, { 53, 60, 67 }) + chord (36.4, 4, { 50, 57, 65 }) + chord (50, 5, { 55, 62, 69 }), { { "fx1_mix", { { 0, 0.7f } } } }, {}, {} } } },

    { "2 - Relej 11-7-5", 126, 61, 0.02, 2.5, {
        { "pulse", -17, "osc1_table=0 osc1_pos=0 e1_a=0.001 e1_d=0.28 e1_s=0 e1_r=0.08 e1_cut=2600 e1_fa=0.001 e1_fd=0.045 e1_fs=0 e1_drive=0.55 ~28>e1_coarse=0.42 seq_on=1 seq_mode=0 seq_div=13 msat=0.3 #on:1,0,0,0,0,0,1,0,1,0,0,1,0,0,0,0 #vel:1,0,0,0,0,0,.6,0,.9,0,0,.7,0,0,0,0 #ratchet:1,1,1,1,1,1,1,1,1,1,1,3,1,1,1,1", { { 3.81, 30.5, 33, 1 }, { 38.1, 19, 33, 1 } }, {}, {}, {} },
        { "relay", -23, "e1_on=0 e4_on=1 e4_level=1 msat=0.6 mcomp=0.7 master=3 mu_algo=6 mu_int=0.35 mu_bits=5 mu_srr=0.3 mu_ring=0.5 mu_ratio=2.7 e4_a=0.001 e4_d=0.13 e4_s=0 e4_r=0.05 e4_ftype=3 e4_cut=3800 e4_res=0.4 seq_on=1 seq_mode=4 seq_div=13 seq_len=11 ~14>mu_ratio=0.5 ~11>mu_int=0.6 ~13>e4_pan=0.9 fx1_type=16 fx1_mix=0.22 fx1_p1=0.06 fx1_p2=0.75 fx2_type=13 fx2_mix=0.2 fx2_p1=0.18 #on:1,1,0,1,1,1,0,1,0,1,1 #ratchet:1,1,1,2,1,4,1,1,1,3,1 #vel:1,.4,0,.7,.3,.9,0,.5,0,.8,.4 #pitch:0,12,0,-5,24,0,0,7,0,19,-12 #mod:0,.8,-1,.3,1,-.6,.2,-.8,.5,.9,-.3 #prob:1,.7,1,1,.6,.9,1,.8,1,.9,.5", { { 0, 57, 57, 0.8f } }, { { "mu_seed", { { 0, 7 }, { 28, 44 }, { 57, 90 } } }, { "e4_cut", { { 0, 900 }, { 14, 4200 }, { 40, 7500 }, { 57, 1500 } } } }, {}, {} },
        { "growl, seven steps", -18, "route=1 osc1_table=5 osc1_pos=0.35 osc2_table=0 osc2_pos=1 osc2_level=0.4 osc2_fine=9 e1_a=0.002 e1_r=0.08 e1_ftype=8 e1_cut=500 e1_res=0.7 e4_on=1 e4_level=0.6 mu_algo=1 mu_int=0.75 e4_a=0.002 e4_r=0.08 e4_ftype=5 e4_cut=1300 e4_res=0.35 e4_drive=0.6 sub=0.4 seq_on=1 seq_mode=4 seq_div=13 seq_len=7 lfo1_sync=1 lfo1_div=11 ~1>e1_cut=0.4 ~14>e4_cut=0.4 ~14>osc1_pos=0.4 fx1_type=2 fx1_mix=0.5 fx2_type=11 fx2_mix=0.25 #on:1,1,0,1,1,0,1 #pitch:0,0,0,12,3,0,-2 #slide:0,1,0,0,1,0,1 #gate:.9,.5,.5,.6,1,.5,.8 #accent:1,0,0,1,0,0,0 #mod:.2,.9,0,-.5,.7,0,-.8 #vel:1,.6,.6,.9,.8,.6,.7", { { 11.43, 15.2, 33, 1 }, { 26.7, 7.6, 36, 1 }, { 38.1, 11.4, 33, 1 }, { 49.5, 7.6, 31, 1 } }, {}, {}, {} },
        { "steam", -30, "osc1_level=0 noise=1 e1_a=0.001 e1_d=0.05 e1_s=0 e1_r=0.04 e1_ftype=2 e1_cut=6500 seq_on=1 seq_mode=4 seq_div=13 seq_len=5 ~14>e1_d=0.35 ~9>e1_cut=0.15 ~10>e1_pan=0.6 fx1_type=10 fx1_mix=0.4 #on:0,1,1,0,1 #vel:0,.9,.4,0,.6 #ratchet:1,1,2,1,1 #mod:0,-.5,-1,0,1", { { 7.62, 26.7, 60, 0.9f }, { 36.2, 21, 60, 0.9f } }, {}, {}, {} },
        { "girder", -23, "e1_on=0 e2_on=1 sp_count=52 sp_stretch=0.75 sp_shift=71 sp_tilt=-1 e2_a=0.001 e2_d=1.2 e2_s=0 e2_r=1 e3_on=1 tx_mode=1 tx_sample=1 tx_pos=0 e3_a=0.001 e3_r=1 seq_on=1 seq_div=10 seq_len=9 ~9>sp_stretch=0.25 ~10>sp_shift=0.15 fx1_type=6 fx1_mix=0.35 fx1_p1=0.6 fx2_type=19 fx2_mix=0.35 fx2_p1=0.6 #on:0,0,1,0,0,0,0,1,0 #pitch:0,0,0,0,0,0,0,13,0 #ratchet:1,1,1,1,1,1,1,3,1 #prob:1,1,.8,1,1,1,1,.6,1", { { 19, 39, 41, 0.9f } }, {}, {}, {} },
        { "gated choir", -22, "osc1_table=3 osc1_pos=0.3 e1_uni=6 e1_det=22 e1_a=0.4 e1_r=1 e1_cut=3000 e3_on=1 e3_level=0.6 tx_sample=0 tx_dens=30 tx_posr=0.5 e3_a=0.4 e3_r=1 seq_on=1 seq_mode=2 seq_div=13 seq_len=13 ~5>osc1_pos=0.5 mot1_div=1 sx_mode=2 sx_amt=0.35 sx_param=0.1 fx1_type=13 fx1_mix=0.35 fx1_p1=0.36 fx1_p2=0.6 fx2_type=14 fx2_mix=0.35 #on:1,0,1,1,0,1,0,0,1,0,1,1,0 #vel:1,0,.5,.8,0,.6,0,0,.9,0,.4,.7,0", chord (26.7, 11.2, { 57, 60, 67 }) + chord (38.1, 11.2, { 57, 62, 69, 72 }) + chord (49.5, 7.6, { 55, 59, 66, 71 }), { { "e1_cut", { { 26, 500 }, { 45, 6000 }, { 57, 1500 } } } }, {}, {} } } },

    { "3 - Dubina", 60, 70, 2, 9, {
        { "black water", -20, "osc1_table=10 osc1_pos=0.4 e1_uni=4 e1_det=13 e1_a=3 e1_r=5 e1_ftype=5 e1_cut=360 e1_res=0.35 sub=0.5 e4_on=1 e4_level=0.5 mu_algo=8 mu_int=0.4 mu_chaos=0.25 e4_coarse=-12 e4_a=4 e4_r=5 e4_cut=900 e3_on=1 e3_level=0.5 tx_sample=5 tx_size=0.6 tx_dens=12 tx_posr=0.6 e3_a=4 e3_r=5 chaos_rate=0.09 ~13>e1_cut=0.2 ~13>mu_int=0.35 ~2>osc1_pos=0.3 lfo2_rate=0.05 fx1_type=16 fx1_mix=0.22 fx1_p1=0.7 fx1_p2=0.65 fx2_type=14 fx2_mix=0.35 fx2_p1=0.75", { { 0, 34, 36, 0.8f }, { 0.5, 33.5, 43, 0.6f }, { 41, 21, 29, 0.8f }, { 41, 21, 44, 0.5f } }, {}, {}, {} },
        { "distant bodies", -25, "e1_on=0 e2_on=1 sp_count=40 sp_stretch=0.55 sp_shift=-40 sp_tilt=-2 e2_a=0.02 e2_d=4 e2_s=0 e2_r=4 e4_on=1 e4_level=0.3 mu_algo=4 mu_int=0.6 mu_ring=0.7 mu_ratio=1.41 e4_a=0.5 e4_d=2 e4_s=0 e4_r=3 ~13>sp_shift=0.12 ~16>sp_tilt=0.3 fx1_type=18 fx1_mix=0.45 fx1_p1=0.4 fx1_p2=0.7 fx1_p3=0.9 fx2_type=19 fx2_mix=0.5 fx2_p1=0.9", { { 7, 1, 55, 0.8f }, { 12.5, 1, 42, 0.9f }, { 17, 1, 66, 0.5f }, { 21, 1, 49, 0.8f }, { 24.5, 1, 61, 0.7f }, { 27, 1, 55, 0.8f }, { 45, 1, 48, 0.7f }, { 52, 1, 63, 0.5f }, { 57, 1, 41, 0.7f } }, {}, {}, {} },
        { "rise", -19, "e4_on=1 mu_algo=3 mu_int=0.2 e4_uni=7 e4_det=35 e4_a=9 e4_r=0.25 e4_ftype=6 e4_cut=300 osc1_level=0.4 osc1_table=5 e1_uni=6 e1_det=30 noise=0.5 e1_a=10 e1_r=0.25 e1_ftype=3 e1_cut=400 e1_res=0.35 fx1_type=10 fx1_mix=0.35 fx1_p1=0.15 fx2_type=14 fx2_mix=0.3", chord (20, 16, { 36, 43, 49, 55 }, 0.9f), { { "e4_coarse", { { 20, 0 }, { 30, 4 }, { 36, 19 } } }, { "e1_coarse", { { 20, -5 }, { 36, 14 } } }, { "e4_cut", { { 20, 250 }, { 30, 2200 }, { 36, 11000 } } }, { "e1_cut", { { 20, 300 }, { 36, 9000 } } }, { "mu_int", { { 20, 0.1f }, { 36, 0.9f } } }, { "osc1_pos", { { 20, 0.1f }, { 36, 1 } } } }, {}, {} },
        { "impact", -15, "osc1_table=0 osc1_pos=0 sub=0.9 e1_coarse=-12 e1_a=0.001 e1_d=3.5 e1_s=0 e1_r=3 e1_drive=0.6 e1_cut=1100 e1_fenv=0.6 e1_fd=0.2 e1_fs=0 ~28>e1_coarse=0.3 noise=0.3 e3_on=1 tx_mode=1 tx_sample=1 tx_pos=0 e3_coarse=-19 e3_a=0.001 e3_d=3 e3_s=0 e3_r=3 e2_on=1 e2_level=0.5 sp_count=60 sp_stretch=0.9 e2_a=0.001 e2_d=2 e2_s=0 e2_r=2 fx1_type=1 fx1_mix=0.35 fx1_p1=0.35 fx2_type=19 fx2_mix=0.5 fx2_p1=0.85 fx2_p2=0.3 msat=0.4", { { 36.15, 2, 36, 1 }, { 36.15, 2, 29, 1 }, { 38.6, 1, 31, 0.5f }, { 40.4, 1, 29, 0.35f } }, {}, {}, {} },
        { "frozen choir", -21, "osc1_table=3 osc1_pos=0.45 e1_uni=6 e1_det=20 e1_a=0.05 e1_r=1 e3_on=1 tx_sample=0 tx_dens=40 tx_posr=0.6 e3_a=0.05 e3_r=1 sx_mode=1 sx_amt=1 sx_param=0.5 fx1_type=12 fx1_mix=0.3 fx1_p3=0.9 fx2_type=14 fx2_mix=0.5 fx2_p1=0.85 fx2_p2=0.5 lfo1_rate=0.12 ~1>sx_param=0.4", chord (36.6, 2.5, { 53, 60, 63, 68, 72 }), { { "sx_amt", { { 0, 0 }, { 38.3, 0 }, { 38.5, 1 } } }, { "gtype", { { 0, 1 } } }, { "gcut", { { 36, 300 }, { 46, 5200 }, { 56, 1400 }, { 66, 350 } } } }, {}, {} } } },

    { "4 - Roj", 104, 64, 0.5, 6, {
        { "bending voices (MPE)", -19, "mpe=1 osc1_table=12 osc1_pos=0.4 osc2_table=4 osc2_level=0.35 osc2_pos=0.3 fm_amt=0.12 e1_uni=3 e1_det=9 e1_a=1.2 e1_r=2.5 e1_cut=2400 e4_on=1 e4_level=0.4 mu_algo=0 mu_int=0.6 mu_warp=0.3 e4_a=2 e4_r=2.5 e4_cut=2600 lfo1_rate=0.17 ~1>osc1_pos=0.4 ~13>fm_amt=0.25 ~3>mu_seed=0.15 lfo3_rate=0.05" + hall,
          { { 0.3, 57, 50, 0.7f, 2 }, { 0.8, 57, 50, 0.7f, 3 }, { 1.2, 57, 50, 0.7f, 4 }, { 1.6, 57, 50, 0.7f, 5 } }, { { "e1_cut", { { 0, 700 }, { 30, 3800 }, { 58, 900 } } } }, {},
          { { "", { { 0, 0 }, { 8, 0 }, { 14, 7 }, { 26, 7 }, { 32, 3 }, { 44, 3 }, { 54, 0 } } }, { "", { { 0, 0 }, { 6, 0 }, { 15, -5 }, { 25, -5 }, { 34, 10 }, { 46, 10 }, { 56, 0 } } }, { "", { { 0, 0 }, { 10, 0 }, { 13, 14 }, { 27, 13 }, { 33, 17 }, { 42, 17 }, { 55, 0 } } }, { "", { { 0, 0 }, { 9, 0 }, { 16, -12 }, { 24, -12 }, { 35, -14 }, { 47, -14 }, { 57, -12 } } } } },
        { "swarm", -23, "e1_on=0 e3_on=1 tx_sample=3 tx_size=0.03 tx_dens=90 tx_posr=1 tx_pitr=0.5 tx_pan=1 tx_rev=0.4 tx_shape=0.6 e3_uni=2 e3_a=2 e3_r=2 e3_ftype=7 e3_cut=440 e3_res=0.6 ~5>tx_dens=0.4 ~13>e3_cut=0.3 ~6>tx_size=0.4 mot1_div=1 mot2_div=0 fx1_type=12 fx1_mix=0.4 fx1_p2=0.7 fx1_p3=1 fx2_type=14 fx2_mix=0.4", { { 9, 49, 62, 0.8f } }, { { "tx_pitch", { { 0, -12 }, { 24, 0 }, { 40, 12 }, { 58, -5 } } } }, {}, {} },
        { "five against seven", -22, "e1_on=0 e2_on=1 sp_count=26 sp_stretch=0.18 sp_forma=0.6 e2_a=0.001 e2_d=0.45 e2_s=0 e2_r=0.5 seq_on=1 seq_poly=0 seq_trig=0 seq_mode=4 seq_div=13 seq_len=5 ~14>sp_formf=0.5 ~14>sp_dist=0.6 ~9>e2_pan=0.9 fx1_type=13 fx1_mix=0.35 fx1_p1=0.35 fx1_p2=0.6 fx1_p3=0.7 fx2_type=18 fx2_mix=0.3 fx2_p1=0.3 #pitch:0,7,14,2,-5 #vel:1,.4,.7,.3,.6 #mod:-1,.3,1,-.4,.7 #prob:1,.8,.9,.6,.8", { { 13.8, 20, 62, 0.8f }, { 15.0, 18.8, 69, 0.6f }, { 34.6, 21, 65, 0.8f }, { 36.1, 19, 72, 0.6f }, { 41.5, 14, 76, 0.5f } }, { { "sp_shift", { { 0, 0 }, { 30, 0 }, { 45, 90 }, { 58, -30 } } } }, {}, {} },
        { "seven", -22, "osc1_table=8 osc1_pos=0.2 osc2_table=6 osc2_level=0.6 osc2_pos=0.6 fm_mode=2 fm_amt=0.6 e1_a=0.001 e1_d=0.3 e1_s=0 e1_r=0.3 e1_ftype=5 e1_cut=1200 e1_res=0.55 e1_fenv=0.4 e1_fd=0.12 seq_on=1 seq_mode=4 seq_div=13 seq_len=7 ~14>osc1_pos=0.5 ~10>osc2_coarse=0.12 fx1_type=9 fx1_mix=0.4 fx2_type=12 fx2_mix=0.35 fx2_p1=0.45 fx2_p2=0.55 #on:1,0,1,1,0,1,1 #pitch:0,0,12,-12,0,7,3 #ratchet:1,1,1,2,1,1,3 #vel:1,0,.6,.9,0,.5,.7 #mod:0,0,1,-1,0,.5,-.4", { { 20.8, 13.8, 38, 0.9f }, { 34.6, 11.5, 41, 0.9f }, { 46.2, 9.2, 36, 0.9f } }, {}, {}, {} },
        { "floor", -20, "osc1_table=0 osc1_pos=0.1 sub=0.8 e1_a=0.05 e1_r=1.5 e1_cut=300 e1_drive=0.4 vmode=1 glide=0.5", { { 20.8, 13.7, 38, 0.9f }, { 34.6, 11.4, 29, 0.9f }, { 46.2, 11, 36, 0.9f } }, {}, {}, {} } } } };
}
// clang-format on
}
int renderDemo (int index, const juce::File& dir)
{
    const auto all = pieces();
    if (index < 0 || index >= (int)all.size())
        return 1;
    const auto& pc = all[(size_t)index];
    const double sr = 48000;
    const int total = (int)(pc.secs * sr);
    std::cout << pc.name << std::endl;
    juce::AudioBuffer<float> mix (2, total);
    mix.clear();
    for (auto& l : pc.layers)
    {
        const auto b = renderLayer (l, pc, sr);
        for (int c = 0; c < 2; ++c)
            mix.addFrom (c, 0, b, c, 0, total);
    }
    mix.applyGainRamp (0, (int)(pc.fadeIn * sr), 0, 1);
    const int f = (int)(pc.fadeOut * sr);
    mix.applyGainRamp (total - f, f, 1, 0);
    std::cout << "  mix peak " << mix.getMagnitude (0, total) << std::endl;
    dir.createDirectory();
    auto file = dir.getChildFile (juce::String (pc.name) + ".wav");
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> o (file.createOutputStream().release());
    juce::WavAudioFormat w;
    auto wr = w.createWriterFor (o, juce::AudioFormatWriterOptions{}
                                        .withSampleRate (sr)
                                        .withNumChannels (2)
                                        .withBitsPerSample (32)
                                        .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
    return wr != nullptr && wr->writeFromAudioSampleBuffer (mix, 0, total) ? 0 : 1;
}
