#include "PresetManager.h"
#include "../Core/Processor.h"
using juce::File;
using juce::String;
const juce::StringArray PresetManager::categories { "Cinematic", "Atmospheric", "Experimental", "Organic",
                                                    "Spectral",  "Granular",    "Industrial",   "Metallic",
                                                    "Drones",    "Pads",        "Leads",        "Bass",
                                                    "Impacts",   "Risers",      "Textures",     "Sequences" };

/*  Body syntax: "id=value ...". Extra tokens: "~src>dest_id=amount" adds a modulation row (source index from Src),
    "#lane:v,v,v,..." writes a sequencer lane of pattern A, "@table:n" style data is not needed because tables are parameters. */
const std::vector<PresetManager::Factory>& PresetManager::factory()
{
    static const std::vector<Factory> f {
        { "Init", "Organic", "basic", "" },
        { "Forest Floor", "Pads", "warm evolving organic",
          "osc1_table=12 osc1_pos=0.3 osc2_table=0 osc2_level=0.5 osc2_pos=0.5 osc2_fine=9 e1_uni=4 e1_det=14 e1_spr=0.9 "
          "e1_a=1.4 e1_r=2.5 e1_cut=2400 e1_fenv=0.2 e1_fa=2 e2_on=1 e2_level=0.35 sp_count=24 sp_anima=0.7 sp_animr=0.15 e2_a=2 "
          "e2_r=3 fx1_type=9 fx1_mix=0.35 fx2_type=14 fx2_mix=0.32 fx2_p2=0.1 lfo1_rate=0.09 ~1>osc1_pos=0.35 ~2>e1_cut=0.12" },
        { "Signal Lights", "Sequences", "long note sequence teal red",
          "osc1_table=1 osc1_pos=0.4 osc2_table=5 osc2_level=0.4 osc2_coarse=12 e1_a=0.002 e1_d=0.22 e1_s=0.25 e1_r=0.18 "
          "e1_ftype=5 e1_cut=900 e1_res=0.45 e1_fenv=0.45 e1_fd=0.16 seq_on=1 seq_mode=4 seq_div=13 ~14>e1_cut=0.4 "
          "~14>osc2_pos=0.5 fx1_type=13 fx1_mix=0.28 fx1_p1=0.3 fx1_p3=0.4 fx2_type=14 fx2_mix=0.18 "
          "#pitch:0,0,12,0,7,0,3,10,0,0,12,0,15,12,7,3 #vel:1,.5,.8,.4,.9,.5,.7,.6,1,.5,.8,.4,.9,.8,.6,.7 "
          "#on:1,1,1,0,1,1,1,1,1,0,1,1,1,1,0,1 #mod:0,.2,.8,0,.4,-.3,.6,.1,0,.2,1,0,.7,.4,-.5,.3 "
          "#ratchet:1,1,1,1,1,1,2,1,1,1,1,1,1,1,1,3 #slide:0,0,0,0,1,0,0,0,0,0,0,0,1,0,0,0" },
        { "Ember Bass", "Bass", "mono warm drive",
          "osc1_table=0 osc1_pos=0.7 osc2_table=0 osc2_pos=1 osc2_level=0.45 osc2_fine=-7 sub=0.55 e1_coarse=-12 e1_ftype=5 "
          "e1_cut=320 e1_res=0.25 e1_drive=0.35 e1_fenv=0.38 e1_fd=0.28 e1_d=0.6 e1_s=0.6 e1_r=0.12 vmode=2 glide=0.05 "
          "msat=0.25" },
        { "Night Avenue", "Leads", "bright expressive",
          "osc1_table=0 osc1_pos=0.67 osc2_table=0 osc2_pos=0.67 osc2_level=0.7 osc2_fine=11 e1_uni=5 e1_det=18 e1_cut=5200 "
          "e1_res=0.2 e1_a=0.01 e1_r=0.35 vmode=1 glide=0.08 fx1_type=13 fx1_mix=0.25 fx1_p1=0.55 fx2_type=9 fx2_mix=0.3 "
          "~22>e1_cut=0.35 ~1>e1_fine=0.03 lfo1_rate=5.2" },
        { "Cold Current", "Atmospheric", "deep water drone",
          "e1_on=0 e3_on=1 tx_sample=5 tx_size=0.4 tx_dens=16 tx_scan=0.05 tx_posr=0.3 e3_a=2.5 e3_r=5 e3_cut=1800 e2_on=1 "
          "e2_level=0.4 e2_coarse=-12 sp_count=40 sp_tilt=-4 sp_anima=1 sp_animr=0.08 e2_a=3 e2_r=5 fx1_type=14 fx1_mix=0.5 "
          "fx1_p1=0.8 fx1_p2=0.25 fx2_type=11 fx2_mix=0.3 fx2_p1=0.1 lfo1_rate=0.05 ~1>e3_cut=0.2 ~5>tx_pos=0.3" },
        { "Cashmere Keys", "Organic", "soft keys tape",
          "osc1_table=9 osc1_pos=0.12 osc2_table=4 osc2_pos=0.12 osc2_level=0.35 osc2_coarse=12 e1_a=0.003 e1_d=1.6 e1_s=0.15 "
          "e1_r=0.45 e1_cut=3600 e1_fenv=0.15 e1_fd=0.7 e1_vel=0.8 e3_on=1 e3_level=0.3 tx_mode=1 tx_sample=4 tx_pos=0 "
          "e3_a=0.003 e3_r=0.4 fx1_type=8 fx1_mix=0.7 fx1_p1=0.25 fx1_p2=0.3 fx1_p3=0.35 fx2_type=14 fx2_mix=0.18 fx2_p2=0" },
        { "Glass Partials", "Spectral", "bell inharmonic",
          "e1_on=0 e2_on=1 sp_count=22 sp_stretch=0.35 sp_tilt=-2 sp_odd=0.4 e2_a=0.002 e2_d=3.2 e2_s=0 e2_r=2.8 e2_ftype=0 "
          "fx1_type=14 fx1_mix=0.35 fx1_p2=0.2 ~16>sp_tilt=0.25" },
        { "Struck Girder", "Metallic", "metal hit industrial",
          "e1_on=0 e2_on=1 sp_count=48 sp_stretch=0.7 sp_shift=63 sp_tilt=-1 e2_a=0.001 e2_d=1.8 e2_s=0 e2_r=1.5 e3_on=1 "
          "tx_mode=1 tx_sample=1 tx_pos=0 e3_a=0.001 e3_r=1.2 e3_level=0.6 fx1_type=6 fx1_mix=0.25 fx1_p1=0.65 fx2_type=19 "
          "fx2_mix=0.3 fx2_p1=0.5" },
        { "Breath Cloud", "Granular", "vocal cloud",
          "e1_on=0 e3_on=1 tx_sample=0 tx_size=0.22 tx_dens=32 tx_posr=0.25 tx_pan=0.9 tx_scan=0.1 tx_pitr=0.01 e3_a=0.8 "
          "e3_r=2.4 e3_cut=7000 fx1_type=14 fx1_mix=0.42 fx1_p2=0.35 ~9>tx_pos=0.2 ~2>e3_cut=0.15" },
        { "Rain On Copper", "Textures", "droplets sparkling",
          "e1_on=0 e3_on=1 tx_sample=3 tx_size=0.05 tx_dens=22 tx_posr=1 tx_pitr=0.6 tx_pan=1 tx_rev=0.3 e3_a=0.3 e3_r=2 "
          "fx1_type=12 fx1_mix=0.4 fx1_p2=0.5 fx1_p3=0.6 fx2_type=15 fx2_mix=0.4 fx2_p1=0.7 fx2_p2=0" },
        { "Mutation Lab", "Experimental", "chaos fold",
          "e1_on=0 e4_on=1 mu_algo=0 mu_int=0.6 mu_seed=23 mu_fold=0.3 mu_chaos=0.35 e4_cut=4200 e4_ftype=6 e4_res=0.3 e4_a=0.01 "
          "e4_r=0.5 ~13>mu_fold=0.4 ~3>mu_seed=0.2 lfo3_rate=0.1 fx1_type=11 fx1_mix=0.4 fx2_type=13 fx2_mix=0.25" },
        { "Broken Relay", "Industrial", "bits rhythm",
          "e1_on=0 e4_on=1 mu_algo=6 mu_int=0.3 mu_bits=5 mu_srr=0.35 mu_ring=0.4 mu_ratio=2.7 e4_a=0.001 e4_d=0.12 e4_s=0.1 "
          "e4_r=0.08 e4_cut=6000 seq_on=1 seq_mode=0 seq_div=13 ~11>mu_int=0.5 ~12>mu_ratio=0.3 fx1_type=2 fx1_mix=0.6 "
          "fx2_type=16 fx2_mix=0.2 fx2_p1=0.1 fx2_p2=0.7 #on:1,0,1,1,0,1,0,1,1,1,0,1,0,1,1,0 "
          "#ratchet:1,1,1,2,1,1,1,1,4,1,1,1,1,2,1,1 #vel:1,.4,.6,.5,.4,.9,.4,.6,1,.4,.5,.7,.4,.8,.6,.4" },
        { "Four Rivers", "Cinematic", "all engines evolving",
          "e1_level=0.5 osc1_table=12 osc1_pos=0.5 e1_uni=3 e1_a=1.2 e1_r=3 e1_cut=2600 e2_on=1 e2_level=0.4 sp_count=32 "
          "sp_anima=0.8 sp_animr=0.12 e2_a=2 e2_r=3.5 e3_on=1 e3_level=0.5 tx_sample=2 tx_size=0.3 tx_dens=18 tx_posr=0.2 "
          "e3_a=1.5 e3_r=4 e3_cut=5000 e4_on=1 e4_level=0.25 mu_algo=4 mu_int=0.4 e4_a=3 e4_r=3 e4_cut=1800 e4_coarse=-12 "
          "fx1_type=14 fx1_mix=0.42 fx1_p1=0.7 fx1_p2=0.2 lfo1_rate=0.07 lfo2_rate=0.11 ~1>osc1_pos=0.3 ~2>e4_cut=0.2 "
          "~5>sp_morph=0.5 ~10>tx_pos=0.2" },
        { "Low Horizon", "Drones", "dark sub",
          "osc1_table=10 osc1_pos=0.35 e1_coarse=-12 sub=0.6 e1_uni=3 e1_det=9 e1_a=2 e1_r=4 e1_ftype=5 e1_cut=420 e1_res=0.3 "
          "e4_on=1 e4_level=0.35 mu_algo=8 mu_int=0.35 e4_coarse=-12 e4_a=3 e4_r=4 e4_cut=700 ~13>e1_cut=0.15 ~13>mu_int=0.25 "
          "chaos_rate=0.12 fx1_type=16 fx1_mix=0.25 fx1_p1=0.6 fx1_p2=0.6 fx1_p3=0.3" },
        { "Arc Weld Riser", "Risers", "tension noise",
          "e4_on=1 mu_algo=3 mu_int=0.2 e4_uni=5 e4_det=30 e4_a=4 e4_r=0.6 e4_cut=500 noise=0.5 osc1_level=0.3 e1_a=5 e1_r=0.6 "
          "e1_cut=600 e1_ftype=3 mot1_mode=1 mot1_div=1 ~5>e4_cut=0.5 ~5>e1_cut=0.55 ~5>e4_coarse=0.17 ~5>mu_int=0.4 fx1_type=14 "
          "fx1_mix=0.35 fx2_type=10 fx2_mix=0.3" },
        { "Black Door", "Impacts", "boom hit sub",
          "osc1_table=0 osc1_pos=0 sub=0.8 e1_coarse=-24 e1_a=0.001 e1_d=2.4 e1_s=0 e1_r=2 e1_drive=0.4 e1_cut=900 e1_fenv=0.5 "
          "e1_fd=0.15 e3_on=1 tx_mode=1 tx_sample=1 tx_pos=0 e3_coarse=-24 e3_a=0.001 e3_d=1.5 e3_s=0 e3_r=1.5 e3_level=0.6 "
          "~28>e1_coarse=0.25 e1_fs=0 fx1_type=19 fx1_mix=0.4 fx1_p1=0.75 fx1_p2=0.3 msat=0.35" },
        { "Morse Garden", "Sequences", "trance gate pad",
          "osc1_table=0 osc1_pos=0.66 e1_uni=6 e1_det=20 e1_a=0.3 e1_r=1.2 e1_cut=3200 seq_on=1 seq_mode=2 seq_div=13 "
          "fx1_type=13 fx1_mix=0.3 fx1_p1=0.6 fx2_type=14 fx2_mix=0.3 #on:1,0,1,1,0,1,0,1,1,0,1,0,1,1,0,1 "
          "#gate:.6,.5,.5,.9,.5,.4,.5,.5,.6,.5,.8,.5,.4,.6,.5,.9 #vel:1,.5,.7,.6,.5,.9,.5,.6,1,.5,.7,.5,.9,.6,.5,.8" },
        { "Lantern Arp", "Sequences", "arpeggio pluck",
          "osc1_table=1 osc1_pos=0.3 osc2_table=9 osc2_level=0.4 osc2_coarse=12 e1_a=0.002 e1_d=0.3 e1_s=0.05 e1_r=0.25 "
          "e1_cut=1400 e1_fenv=0.4 e1_fd=0.18 arp_on=1 arp_mode=2 arp_div=13 arp_oct=2 arp_gate=0.5 arp_swing=0.15 fx1_type=13 "
          "fx1_mix=0.32 fx1_p1=0.35 fx1_p3=0.6 fx2_type=14 fx2_mix=0.25 lfo2_rate=0.1 ~2>e1_cut=0.2" },
        { "Frozen Station", "Atmospheric", "spectral freeze",
          "osc1_table=3 osc1_pos=0.2 e1_uni=4 e1_a=0.6 e1_r=2 e1_cut=5000 sx_mode=2 sx_amt=0.92 sx_param=0.15 fx1_type=14 "
          "fx1_mix=0.4 fx1_p2=0.3 lfo1_rate=0.08 ~1>osc1_pos=0.5" },
        { "Serial Killer Whale", "Experimental", "serial routing growl",
          "route=1 osc1_table=5 osc1_pos=0.3 e1_coarse=-12 e1_ftype=8 e1_cut=600 e1_res=0.6 e4_on=1 e4_level=0.5 mu_algo=1 "
          "mu_int=0.7 e4_coarse=-12 e4_ftype=5 e4_cut=1800 e4_drive=0.5 ~1>e1_cut=0.35 lfo1_sync=1 lfo1_div=10 vmode=1 "
          "glide=0.06" },
        { "Bow And Wire", "Organic", "strings ensemble",
          "osc1_table=12 osc1_pos=0.15 osc2_table=12 osc2_pos=0.45 osc2_level=0.6 osc2_fine=8 e1_uni=6 e1_det=16 e1_a=0.35 "
          "e1_r=0.7 e1_cut=6500 e1_ktrk=0.4 fx1_type=9 fx1_mix=0.4 fx2_type=14 fx2_mix=0.25 fx2_p2=0 lfo1_rate=5 lfo1_depth=0.4 "
          "~1>e1_fine=0.04" },
        { "Paper Machine", "Granular", "reverse clicks",
          "e1_on=0 e3_on=1 tx_sample=4 tx_size=0.03 tx_dens=40 tx_rev=0.6 tx_shape=0.9 tx_posr=0.05 tx_scan=0 e3_a=0.002 "
          "e3_r=0.2 e3_ftype=3 e3_cut=2500 e3_res=0.4 seq_on=1 seq_mode=3 seq_div=13 ~14>tx_pos=0.5 ~14>e3_cut=0.3 fx1_type=7 "
          "fx1_mix=0.3 fx1_p1=0.5 #mod:-1,.2,.9,-.4,.5,-.8,0,.7,-.6,.3,1,-.2,.6,-.9,.1,.8" },
        { "Aurora Shift", "Spectral", "shift stretch pad",
          "e1_on=0 e2_on=1 sp_count=40 sp_forma=0.7 sp_formf=700 e2_uni=2 e2_det=12 sp_anima=0.5 sp_animr=0.2 e2_a=1.5 e2_r=3 "
          "e2_cut=9000 ~1>sp_formf=0.35 ~2>sp_stretch=0.04 lfo1_rate=0.12 lfo2_rate=0.07 fx1_type=5 fx1_mix=0.25 fx1_p1=0.53 "
          "fx2_type=14 fx2_mix=0.45 fx2_p2=0.4" },
#include "FactoryBank.inc"
    };
    return f;
}
Snapshot PresetManager::factorySnapshot (int index)
{
    return parse (factory()[(size_t)index].body);
}
Snapshot PresetManager::parse (const String& body, juce::StringArray* unknown)
{
    Snapshot s;
    int row = 0;
    static const char* lanes[] = {
        "on", "vel", "gate", "prob", "pitch", "oct", "ratchet", "accent", "tie", "slide", "len", "mod"
    };
    for (auto& t : juce::StringArray::fromTokens (body, " ", ""))
    {
        if (t.startsWithChar ('~'))
        {
            const int d = P::find (t.fromFirstOccurrenceOf (">", false, false).upToFirstOccurrenceOf ("=", false, false));
            if (d < 0 || P::destForParam (d) == 0)
            {
                if (unknown != nullptr)
                    unknown->add (t);
                continue;
            }
            s.mod (row++, t.substring (1).getIntValue(), d, t.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
        }
        else if (t.startsWithChar ('#'))
        {
            const auto n = t.substring (1).upToFirstOccurrenceOf (":", false, false);
            const auto v = juce::StringArray::fromTokens (t.fromFirstOccurrenceOf (":", false, false), ",", "");
            for (int l = 0; l < Arr::kSeqLanes; ++l)
                if (n == lanes[l])
                    for (int k = 0; k < std::min (16, v.size()); ++k)
                        s.a[(size_t)Arr::seq (0, l, k)] = Arr::clampCell (Arr::seq (0, l, k), v[k].getFloatValue());
        }
        else if (t.isNotEmpty())
        {
            if (! s.apply (t) && unknown != nullptr)
                unknown->add (t);
        }
    }
    return s;
}
PresetManager::PresetManager (EwsProcessor& p) : proc (p)
{
    favourites.addLines (favFile().loadFileAsString());
    favourites.removeEmptyStrings();
    rescan();
}
File PresetManager::favFile() const
{
    return EwsProcessor::userDir().getChildFile ("favourites.txt");
}
void PresetManager::rescan()
{
    list.clear();
    int i = 0;
    for (auto& f : factory())
        list.push_back ({ f.name, f.category, f.tags, i++, {} });
    for (auto& f : EwsProcessor::userDir().getChildFile ("Presets").findChildFiles (File::findFiles, true, "*.ewspreset"))
        if (auto x = juce::parseXML (f))
            list.push_back ({ x->getStringAttribute ("name", f.getFileNameWithoutExtension()),
                              x->getStringAttribute ("category", "Organic"), x->getStringAttribute ("tags"), -1, f });
}
void PresetManager::load (const PresetInfo& i)
{
    if (i.factory >= 0)
    {
        proc.presetName = i.name;
        for (auto& s : proc.scenes)
            s.filled = false;
        proc.applySnapshot (factorySnapshot (i.factory), false);
    }
    else
    {
        String e;
        if (! importFrom (i.file, e))
        {
            proc.setStatus (e);
            return;
        }
        proc.presetName = i.name;
    }
    for (int k = 0; k < (int)list.size(); ++k)
        if (list[(size_t)k].name == i.name)
            current = k;
    ++proc.assetStamp;
}
void PresetManager::step (int d)
{
    if (list.empty())
        return;
    const int n = (int)list.size();
    current = ((current + d) % n + n) % n;
    const auto p = list[(size_t)current];
    load (p);
}
static std::unique_ptr<juce::XmlElement> toXml (EwsProcessor& p)
{
    return p.saveState().createXml();
}
bool PresetManager::save (const String& name, const String& cat, const String& tags, String& err)
{
    if (name.trim().isEmpty())
    {
        err = "Give the preset a name";
        return false;
    }
    const auto dir = EwsProcessor::userDir().getChildFile ("Presets");
    dir.createDirectory();
    proc.presetName = name;
    auto x = toXml (proc);
    x->setAttribute ("name", name);
    x->setAttribute ("category", cat);
    x->setAttribute ("tags", tags);
    const auto f = dir.getChildFile (File::createLegalFileName (name) + ".ewspreset");
    if (! x->writeTo (f))
    {
        err = "Could not write " + f.getFullPathName();
        return false;
    }
    rescan();
    for (int k = 0; k < (int)list.size(); ++k)
        if (list[(size_t)k].file == f)
            current = k;
    return true;
}
bool PresetManager::exportTo (const File& f)
{
    return toXml (proc)->writeTo (f);
}
bool PresetManager::importFrom (const File& f, String& err)
{
    auto x = juce::parseXML (f);
    const auto t = x != nullptr ? juce::ValueTree::fromXml (*x) : juce::ValueTree();
    if (! t.hasType ("EWS4"))
    {
        err = "Not an EWS-4 preset: " + f.getFileName();
        return false;
    }
    proc.loadState (t);
    return true;
}
void PresetManager::toggleFavourite (const String& n)
{
    if (favourites.contains (n))
        favourites.removeString (n);
    else
        favourites.add (n);
    EwsProcessor::userDir().createDirectory();
    favFile().replaceWithText (favourites.joinIntoString ("\n"));
}
bool PresetManager::savePattern (int p, const File& f) const
{
    juce::StringArray l { "EWS-4 pattern" };
    for (int k = 0; k < Arr::kSeqLanes; ++k)
    {
        juce::StringArray r;
        for (int s = 0; s < 16; ++s)
            r.add (String (proc.arrays.get (Arr::seq (p, k, s)), 4));
        l.add (r.joinIntoString (","));
    }
    return f.replaceWithText (l.joinIntoString ("\n"));
}
bool PresetManager::loadPattern (int p, const File& f)
{
    juce::StringArray l;
    l.addLines (f.loadFileAsString());
    if (l.size() < Arr::kSeqLanes + 1 || l[0] != "EWS-4 pattern")
        return false;
    for (int k = 0; k < Arr::kSeqLanes; ++k)
    {
        const auto r = juce::StringArray::fromTokens (l[k + 1], ",", "");
        for (int s = 0; s < std::min (16, r.size()); ++s)
            proc.arrays.set (Arr::seq (p, k, s), r[s].getFloatValue());
    }
    return true;
}
