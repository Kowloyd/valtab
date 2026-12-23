#include "Processor.h"
#include "../Presets/PresetManager.h"
using juce::File;
using juce::String;
using juce::ValueTree;

EwsProcessor::EwsProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      juce::Thread ("EWS worker"), apvts (*this, nullptr, "PARAMS", P::createLayout()), notes (*this)
{
    for (auto& d : P::defs())
    {
        raw.push_back (apvts.getRawParameterValue (d.id));
        params.push_back (apvts.getParameter (d.id));
        target.push_back (d.def);
    }
    smooth = gp = target;
    morphable.assign ((size_t)P::kNum, 1);
    for (int i :
         { (int)P::Master, (int)P::Limiter, (int)P::MpeOn, (int)P::Quality, (int)P::MidiOut, (int)P::Polyphony, (int)P::Bend,
           (int)P::Tempo, (int)P::MorphOn, (int)P::MorphX, (int)P::MorphY, (int)P::MorphAmt, (int)P::MorphSmooth })
        morphable[(size_t)i] = 0;
    for (int i = 0; i < 18; ++i)
        tables.push_back (std::make_unique<RtSwap<Wavetable>> (epoch));
    for (int i = 0; i < 10; ++i)
        samples.push_back (std::make_unique<RtSwap<Sample>> (epoch));
    for (int i = 0; i < 8; ++i)
        irs.push_back (std::make_unique<RtSwap<ImpulseResponse>> (epoch));
    for (auto& c : ccMap)
        c = -1;
    for (auto& g : tele.grains)
        g = -1;
    for (int i = 0; i < P::matStart; ++i)
        tele.live[(size_t)i] = P::defs()[(size_t)i].def;
    P::modDestParams();
    P::divBeats (0); // build lazy statics before the audio thread needs them
    presets = std::make_unique<PresetManager> (*this);
    startThread (juce::Thread::Priority::low);
    startTimerHz (30);
}
EwsProcessor::~EwsProcessor()
{
    stopTimer();
    stopThread (20000);
}
File EwsProcessor::userDir()
{
    return userDirOverride != File() ? userDirOverride
                                     : File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("EWS-4");
}
void EwsProcessor::setValue (int i, float real)
{
    if (auto* p = param (i))
        p->setValueNotifyingHost (p->convertTo0to1 (real));
}

// ------------------------------------------------------------------ worker thread
void EwsProcessor::run()
{
    while (! threadShouldExit())
    {
        std::function<void()> job;
        {
            const juce::ScopedLock l (jobLock);
            if (! jobs.empty())
            {
                job = std::move (jobs.front());
                jobs.erase (jobs.begin());
            }
        }
        if (job)
        {
            job();
            --jobsRunning;
            continue;
        }
        ensureResources();
        wait (25);
    }
}
void EwsProcessor::enqueue (std::function<void()> f)
{
    ++jobsRunning;
    {
        const juce::ScopedLock l (jobLock);
        jobs.push_back (std::move (f));
    }
    notify();
}
bool EwsProcessor::waitForJobs (int ms)
{
    for (int t = 0; t < ms; t += 5)
    {
        if (! busy())
            return true;
        juce::Thread::sleep (5);
    }
    return ! busy();
}

void EwsProcessor::ensureResources()
{
    const juce::ScopedLock l (buildLock);
    bool wt[18] = {}, ws[10] = {};
    auto want = [&] (auto&& get)
    {
        if (get (P::e (0, P::On)) > 0.5f)
        {
            wt[(int)get (P::T1)] = true;
            wt[(int)get (P::T2)] = true;
        }
        if (get (P::e (2, P::On)) > 0.5f)
            ws[(int)get (P::TxSample)] = true;
    };
    want ([&] (int i) { return value (i); });
    for (auto& s : scenes)
        if (s.filled)
            want ([&] (int i) { return s.v[(size_t)i].load(); });
    wt[(int)value (P::T1)] = true;
    ws[(int)value (P::TxSample)] = true;
    bool changed = false;
    for (int i = 0; i < 14; ++i)
        if (wt[i] && tables[(size_t)i]->get() == nullptr)
        {
            tables[(size_t)i]->publish (Wavetable::build (Wavetable::factory (i), P::tableNames[i]));
            changed = true;
        }
    for (int i = 14; i < 18; ++i)
        if (tables[(size_t)i]->get() == nullptr)
        {
            tables[(size_t)i]->publish (Wavetable::build ({}, "Empty"));
            changed = true;
        }
    for (int i = 0; i < 6; ++i)
        if (ws[i] && samples[(size_t)i]->get() == nullptr)
        {
            samples[(size_t)i]->publish (Sample::factory (i));
            changed = true;
        }
    std::shared_ptr<const juce::AudioBuffer<float>> userImpulse;
    double userRate = 48000;
    int userStamp = 0;
    {
        const juce::ScopedLock l (assetLock);
        userImpulse = irAudio;
        userRate = irAudioRate;
        userStamp = irAudioStamp;
    }
    const bool fromFile = value (P::IrUser) > 0.5f && userImpulse != nullptr;
    for (int s = 0; s < 8; ++s)
        if ((int)value (P::gfx (s, P::FxType)) == 19)
        {
            const float a = value (P::gfx (s, P::Fx1)), b = value (P::gfx (s, P::Fx2)), c = value (P::gfx (s, P::Fx3));
            const double key = 1 + std::round (a * 50) + 64 * std::round (b * 50) + 4096 * std::round (c * 50) + (fromFile ? 1e6 * (1 + userStamp) : 0);
            if (key != irKey[s] || irRate != sr)
            {
                irs[(size_t)s]->publish (fromFile ? ImpulseResponse::fromAudio (*userImpulse, userRate, a, b, c, sr) : ImpulseResponse::make (a, b, c, sr));
                irKey[s] = key;
            }
        }
    for (auto& t : tables)
        t->collect();
    for (auto& s : samples)
        s->collect();
    for (auto& i : irs)
        i->collect();
    irRate = sr;
    if (changed)
        ++assetStamp;
}
void EwsProcessor::setUserTable (int slot, Wavetable::Frames f, const String& name, bool save)
{
    auto w = Wavetable::build (std::move (f), name);
    String path;
    if (save)
    {
        const auto file =
            userDir().getChildFile ("Wavetables").getNonexistentChildFile (File::createLegalFileName (name), ".wav", false);
        if (WaveImport::saveWav (*w, file))
            path = file.getFullPathName();
        else
            setStatus ("Could not write " + file.getFullPathName());
    }
    {
        const juce::ScopedLock l (assetLock);
        userTable[slot].path = path;
        userTable[slot].name = name;
        userTable[slot].error = {};
    }
    {
        const juce::ScopedLock l (buildLock);
        tables[(size_t)(14 + slot)]->publish (std::move (w));
    }
    ++assetStamp;
}
void EwsProcessor::importTable (int slot, const File& file, WaveImport::Method m)
{
    juce::AudioBuffer<float> b;
    double r = 0;
    String err;
    if (! WaveImport::loadAudio (file, b, r, err))
    {
        {
            const juce::ScopedLock l (assetLock);
            userTable[slot] = { file.getFullPathName(), file.getFileNameWithoutExtension(), err };
        }
        setStatus (err);
        ++assetStamp;
        return;
    }
    auto f = WaveImport::convert (b, r, WaveImport::isTableFile (file) ? WaveImport::Method::windows : m);
    if (f.empty())
    {
        setStatus ("No usable cycles in " + file.getFileName());
        return;
    }
    const int n = (int)f.size();
    const bool isTable = WaveImport::isTableFile (file);
    setUserTable (slot, std::move (f), file.getFileNameWithoutExtension(), ! isTable);
    if (isTable)
    {
        const juce::ScopedLock l (assetLock);
        userTable[slot].path = file.getFullPathName();
    }
    setStatus (file.getFileName() + ": " + String (n) + " frames in User " + String (slot + 1));
}
void EwsProcessor::importIR (const File& file)
{
    auto b = std::make_shared<juce::AudioBuffer<float>>();
    double r = 0;
    String err;
    if (! WaveImport::loadAudio (file, *b, r, err))
    {
        {
            const juce::ScopedLock l (assetLock);
            userIR = { file.getFullPathName(), file.getFileNameWithoutExtension(), err };
        }
        setStatus (err);
        ++assetStamp;
        return;
    }
    if (b->getNumSamples() > (int)(r * 12)) // a reverb tail longer than 12 s is almost certainly not an impulse
        b->setSize (b->getNumChannels(), (int)(r * 12), true);
    {
        const juce::ScopedLock l (assetLock);
        irAudio = b;
        irAudioRate = r;
        ++irAudioStamp;
        userIR = { file.getFullPathName(), file.getFileNameWithoutExtension(), {} };
    }
    setStatus ("Impulse " + file.getFileName() + ": " + String (b->getNumSamples() / r, 2) + " s, " + String (b->getNumChannels()) + " ch");
    ensureResources();
    ++assetStamp;
}
void EwsProcessor::importSample (int slot, const File& file)
{
    juce::AudioBuffer<float> b;
    double r = 0;
    String err;
    Asset a { file.getFullPathName(), file.getFileNameWithoutExtension(), {} };
    if (! WaveImport::loadAudio (file, b, r, err))
    {
        a.error = err;
        {
            const juce::ScopedLock l (assetLock);
            userSample[slot] = a;
        }
        setStatus (err);
        ++assetStamp;
        return;
    }
    const int n = b.getNumSamples(), w = std::min (n, 8192);
    float root = (float)WaveImport::detectPitch (b.getReadPointer (0) + (n - w) / 3, w, r);
    if (root < 25)
        root = 261.6256f;
    {
        const juce::ScopedLock l (buildLock);
        samples[(size_t)(6 + slot)]->publish (Sample::make (b, r, a.name, root));
    }
    {
        const juce::ScopedLock l (assetLock);
        userSample[slot] = a;
    }
    setStatus (file.getFileName() + ": " + String (n / r, 1) + " s, root " + String (root, 1) + " Hz");
    ++assetStamp;
}
static juce::AudioBuffer<float> trimmed (const Sample& s)
{
    juce::AudioBuffer<float> b (2, s.length);
    for (int c = 0; c < 2; ++c)
        b.copyFrom (c, 0, s.audio, c, 0, s.length);
    return b;
}
void EwsProcessor::sampleToTable (int i, int slot, WaveImport::Method m)
{
    juce::AudioBuffer<float> b;
    double r;
    String n;
    {
        const juce::ScopedLock l (buildLock);
        auto* s = sample (i);
        if (s == nullptr)
            return;
        b = trimmed (*s);
        r = s->sampleRate;
        n = s->name;
    }
    auto f = WaveImport::convert (b, r, m);
    if (! f.empty())
    {
        setUserTable (slot, std::move (f), n + " WT", true);
        setStatus (n + " converted to User " + String (slot + 1));
    }
}
void EwsProcessor::sampleToPartials (int i, bool toB)
{
    juce::AudioBuffer<float> b;
    double r;
    {
        const juce::ScopedLock l (buildLock);
        auto* s = sample (i);
        if (s == nullptr)
            return;
        b = trimmed (*s);
        r = s->sampleRate;
    }
    const auto h = WaveImport::partials (b, r, value (P::TxPos));
    for (int k = 0; k < 64; ++k)
        arrays.set ((toB ? Arr::partialB : Arr::partialA) + k, h[(size_t)k]);
    setStatus ("Partials analysed from sample");
}
void EwsProcessor::tableToPartials (int i, bool toB)
{
    juce::dsp::FFT fft (11);
    std::vector<float> s (4096, 0.0f);
    {
        const juce::ScopedLock l (buildLock);
        if (table (i) == nullptr)
            return;
        const auto& f = table (i)->source[(size_t)(value (P::Pos1) * (float)(table (i)->numFrames - 1))];
        std::copy (f.begin(), f.end(), s.begin());
    }
    fft.performRealOnlyForwardTransform (s.data(), true);
    auto* c = reinterpret_cast<std::complex<float>*> (s.data());
    float pk = 1e-6f;
    for (int k = 1; k <= 64; ++k)
        pk = std::max (pk, std::abs (c[k]));
    for (int k = 0; k < 64; ++k)
        arrays.set ((toB ? Arr::partialB : Arr::partialA) + k, std::pow (std::abs (c[k + 1]) / pk, 0.6f));
    setStatus ("Partials taken from wavetable frame");
}
void EwsProcessor::printMutation (int slot)
{
    auto s = capture();
    const float hi = s[P::MuInt];
    Wavetable::Frames f; // frames sweep intensity from zero to twice the current value
    for (int k = 0; k < 256; ++k)
    {
        s[P::MuInt] = std::min (1.0f, hi * 2 * (float)k / 255);
        std::vector<float> d (2048);
        MutationEngine::drawCycle (s.v.data(), d.data(), 2048);
        f.push_back (std::move (d));
    }
    setUserTable (slot, std::move (f), "Mutation " + P::mutationNames[(int)s[P::MuAlgo]], true);
    setStatus ("Mutation printed to User " + String (slot + 1));
}

// ------------------------------------------------------------------ state
Snapshot EwsProcessor::capture() const
{
    Snapshot s;
    for (int i = 0; i < P::kNum; ++i)
        s[i] = value (i);
    arrays.copyTo (s.a);
    return s;
}
void EwsProcessor::applySnapshot (const Snapshot& s, bool keep)
{
    panic = true;
    for (int i = 0; i < P::kNum; ++i)
        if ((morphable[(size_t)i] || ! keep) && std::fabs (value (i) - s[i]) > 1e-7f)
            setValue (i, s[i]);
    arrays.copyFrom (s.a);
    ++assetStamp;
}
void EwsProcessor::storeScene (int i)
{
    scenes[i].store (capture());
    setStatus ("Scene " + String::charToString ((juce::juce_wchar) ('A' + i)) + " stored");
}
void EwsProcessor::recallScene (int i)
{
    if (! scenes[i].filled)
        return;
    Snapshot s;
    scenes[i].load (s);
    applySnapshot (s, true);
}

static String packFloats (const float* d, size_t n)
{
    return juce::MemoryBlock (d, n * sizeof (float)).toBase64Encoding();
}
static bool unpackFloats (const String& t, std::vector<float>& d)
{
    juce::MemoryBlock m;
    if (! m.fromBase64Encoding (t))
        return false;
    d.resize (m.getSize() / 4);
    memcpy (d.data(), m.getData(), d.size() * 4);
    for (auto& x : d)
        if (! std::isfinite (x))
            x = 0;
    return true;
}

static ValueTree modDestById (const Snapshot& s)
{
    ValueTree md ("ModDest");
    for (int r = 0; r < 32; ++r)
        if (const int d = (int)s[P::mat (r, P::MxDst)]; d > 0)
            md.setProperty ("r" + String (r), P::defs()[(size_t)P::modDestParams()[(size_t)d]].id, nullptr);
    return md;
}
ValueTree EwsProcessor::saveState()
{
    // Tables that exist only in memory (auditioned variations) get a file the moment something refers to them.
    for (int k = 0; k < 4; ++k)
    {
        const juce::ScopedLock b (buildLock);
        const auto* w = table (14 + k);
        bool need;
        String nm;
        {
            const juce::ScopedLock l (assetLock);
            need = userTable[k].path.isEmpty() && userTable[k].name.isNotEmpty();
            nm = userTable[k].name;
        }
        if (! need || w == nullptr)
            continue;
        const auto f =
            userDir().getChildFile ("Wavetables").getNonexistentChildFile (File::createLegalFileName (nm), ".wav", false);
        if (WaveImport::saveWav (*w, f))
        {
            const juce::ScopedLock l (assetLock);
            userTable[k].path = f.getFullPathName();
        }
    }
    ValueTree t ("EWS4");
    t.setProperty ("version", 2, nullptr);
    t.setProperty ("name", presetName, nullptr);
    const auto now = capture();
    ValueTree p ("Params");
    for (int i = 0; i < P::kNum; ++i)
        if (std::fabs (now[i] - P::defs()[(size_t)i].def) > 1e-7f)
            p.setProperty (P::defs()[(size_t)i].id, now[i], nullptr);
    t.addChild (p, -1, nullptr);
    t.addChild (modDestById (now), -1, nullptr);
    t.setProperty ("arrays", packFloats (now.a.data(), now.a.size()), nullptr);
    for (int k = 0; k < 4; ++k)
        if (scenes[k].filled)
        {
            Snapshot s;
            scenes[k].load (s);
            ValueTree c ("Scene");
            c.setProperty ("index", k, nullptr);
            c.setProperty ("arrays", packFloats (s.a.data(), s.a.size()), nullptr);
            ValueTree q ("Params");
            for (int i = 0; i < P::kNum; ++i)
                if (std::fabs (s[i] - P::defs()[(size_t)i].def) > 1e-7f)
                    q.setProperty (P::defs()[(size_t)i].id, s[i], nullptr);
            c.addChild (q, -1, nullptr);
            c.addChild (modDestById (s), -1, nullptr);
            t.addChild (c, -1, nullptr);
        }
    {
        const juce::ScopedLock l (assetLock);
        for (int k = 0; k < 9; ++k)
        {
            const auto& a = assetAt (k);
            if (a.path.isEmpty())
                continue;
            ValueTree c ("Asset");
            c.setProperty ("slot", k, nullptr);
            c.setProperty ("path", a.path, nullptr);
            c.setProperty ("name", a.name, nullptr);
            t.addChild (c, -1, nullptr);
        }
    }
    ValueTree cc ("MidiMap");
    for (int i = 0; i < 128; ++i)
        if (ccMap[(size_t)i] >= 0)
            cc.setProperty ("cc" + String (i), P::defs()[(size_t)ccMap[(size_t)i].load()].id, nullptr);
    t.addChild (cc, -1, nullptr);
    return t;
}
void EwsProcessor::loadState (const ValueTree& t)
{
    if (! t.hasType ("EWS4"))
        return;
    auto read = [] (const ValueTree& n, Snapshot& s)
    {
        const auto p = n.getChildWithName ("Params");
        for (int i = 0; i < p.getNumProperties(); ++i)
        {
            const int k = P::find (p.getPropertyName (i).toString());
            if (k >= 0)
            {
                const float x = (float)(double)p[p.getPropertyName (i)];
                if (std::isfinite (x))
                    s.set (k, x);
            }
        }
        // Destinations are stored by parameter ID as well, so a later version with more parameters still finds them.
        if (const auto md = n.getChildWithName ("ModDest"); md.isValid())
            for (int r = 0; r < 32; ++r)
                if (md.hasProperty ("r" + String (r)))
                    s.set (P::mat (r, P::MxDst), (float)P::destForParam (P::find (md["r" + String (r)].toString())));
        std::vector<float> d;
        if (unpackFloats (n["arrays"].toString(), d))
            for (size_t i = 0; i < std::min (d.size(), s.a.size()); ++i)
                s.a[i] = Arr::clampCell ((int)i, d[i]);
    };
    for (auto& s : scenes)
        s.filled = false;
    for (auto c : t)
        if (c.hasType ("Scene"))
        {
            const int k = c["index"];
            if (k >= 0 && k < 4)
            {
                Snapshot s;
                read (c, s);
                scenes[k].store (s);
            }
        }
    for (auto c : t)
        if (c.hasType ("Asset"))
        {
            const int k = c["slot"];
            if (k < 0 || k >= 9)
                continue;
            const String path = c["path"].toString();
            File f = File::isAbsolutePath (path) ? File (path) : File();
            if (! f.existsAsFile())
            {
                const auto alt = userDir()
                                     .getChildFile (k < 4 ? "Wavetables" : k < 8 ? "Samples" : "Impulses")
                                     .getChildFile (path.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false));
                if (alt.existsAsFile())
                    f = alt;
            } // moved library
            if (f.existsAsFile())
            {
                if (k < 4)
                    importTable (k, f, WaveImport::Method::windows);
                else if (k < 8)
                    importSample (k - 4, f);
                else
                    importIR (f);
            }
            else
            {
                const juce::ScopedLock l (assetLock);
                assetAt (k) = Asset { path, c["name"].toString(), "Missing file" };
                statusText = "Missing: " + c["name"].toString() + " - use Relink";
                ++statusStamp;
            }
        }
    if (const auto cc = t.getChildWithName ("MidiMap"); cc.isValid())
        for (int i = 0; i < 128; ++i)
            ccMap[(size_t)i] = cc.hasProperty ("cc" + String (i)) ? P::find (cc["cc" + String (i)].toString()) : -1;
    Snapshot s;
    read (t, s);
    presetName = t.getProperty ("name", "Init").toString();
    applySnapshot (s);
    ensureResources();
    ++assetStamp;
}
void EwsProcessor::getStateInformation (juce::MemoryBlock& m)
{
    juce::MemoryOutputStream o (m, false);
    saveState().writeToStream (o);
}
void EwsProcessor::setStateInformation (const void* d, int n)
{
    loadState (ValueTree::readFromData (d, (size_t)n));
}

// ------------------------------------------------------------------ audio
void EwsProcessor::prepareToPlay (double rate, int block)
{
    sr = rate;
    ensureResources();
    for (auto& f : efx)
        f.prepare (rate, false);
    for (auto& f : gfx)
        f.prepare (rate, true);
    spectral.prepare();
    for (auto& x : engineSpectral)
        x.prepare();
    for (auto& e : busDelay)
        for (auto& c : e)
            c.assign ((size_t)SpectralFx::latency, 0.0f);
    busDelayW = 0;
    globalFilter.reset();
    master.prepare (rate);
    voices.prepare();
    mod.reset();
    notes.reset();
    midiOut.ensureSize (16384);
    load.reset (rate, block);
    firstBlock = true;
    duck = duckTarget = 1;
    bend = wheel = pressure = 0;
    std::fill (std::begin (voices.shared.chanBend), std::end (voices.shared.chanBend), 0.0f);
    std::fill (std::begin (voices.shared.chanPress), std::end (voices.shared.chanPress), 0.0f);
    std::fill (std::begin (voices.shared.chanSlide), std::end (voices.shared.chanSlide), 0.0f);
    std::fill (std::begin (voices.shared.polyAT), std::end (voices.shared.polyAT), 0.0f);
    wantLatency = latencyFor ([this] (int i) { return value (i); });
    setLatencySamples (wantLatency);
}
void EwsProcessor::reset()
{
    panic = true;
}

void EwsProcessor::computeTargets (int n)
{
    for (size_t i = 0; i < (size_t)P::kNum; ++i)
        target[i] = raw[i]->load (std::memory_order_relaxed);
    arrays.copyTo (work);
    const bool on = target[P::MorphOn] > 0.5f;
    const float c = firstBlock ? 1 : 1 - std::exp (-(float)n / (float)(sr * target[P::MorphSmooth] * 0.35f));
    mx += c * (gp[P::MorphX] - mx);
    my += c * (gp[P::MorphY] - my);
    tele.morphX = mx;
    tele.morphY = my;
    if (! on)
    {
        duckTarget = 1;
        return;
    }
    const float w[4] = { (1 - mx) * (1 - my), mx * (1 - my), (1 - mx) * my, mx * my }, amt = gp[P::MorphAmt];
    int best = 0;
    for (int k = 1; k < 4; ++k)
        if (w[k] > w[best] + (k == nearest ? 0.0f : 0.02f))
            best = k;
    if (firstBlock)
        nearest = best;
    if (best != nearest)
    {
        duckTarget = 0;
        if (duck < 0.001f)
        {
            nearest = best;
            duckTarget = 1;
        }
    }
    else
        duckTarget = 1; // switches of algorithm, table or routing happen in silence
    const auto& defs = P::defs();
    const bool full[4] = { scenes[0].filled, scenes[1].filled, scenes[2].filled, scenes[3].filled };
    for (size_t i = 0; i < (size_t)P::kNum; ++i)
    {
        if (! morphable[i])
            continue;
        if (defs[i].discrete)
        {
            if (amt > 0.5f && full[nearest])
                target[i] = scenes[nearest].v[i].load (std::memory_order_relaxed);
            continue;
        }
        const auto& d = defs[i];
        const float live = target[i];
        float x = 0;
        for (int k = 0; k < 4; ++k)
            x += w[k] * (d.skew == 1.0f ? (full[k] ? scenes[k].v[i].load (std::memory_order_relaxed) : live)
                                        : d.norm (full[k] ? scenes[k].v[i].load (std::memory_order_relaxed) : live));
        if (d.skew != 1.0f)
            x = d.real (x);
        target[i] = lerp (live, x, amt);
    }
    for (int i = 0; i < Arr::kSize; ++i)
    {
        const float live = work[(size_t)i];
        if (i >= Arr::seqSteps)
        {
            if (amt > 0.5f && full[nearest])
                work[(size_t)i] = scenes[nearest].a.get (i);
            continue;
        }
        float x = 0;
        for (int k = 0; k < 4; ++k)
            x += w[k] * (full[k] ? scenes[k].a.get (i) : live);
        work[(size_t)i] = lerp (live, x, amt);
    }
}
void EwsProcessor::playNote (int id, int note, float vel, int chan, bool slide, bool gen)
{
    mod.noteStart (voices.heldCount() == 0);
    voices.noteOn (id, note, vel, chan, slide);
    if (gen && midiOutOn)
        midiOut.addEvent (juce::MidiMessage::noteOn (juce::jlimit (1, 16, chan), note, vel), samplePos);
}
void EwsProcessor::stopNote (int id, int note, int chan, bool gen)
{
    voices.noteOff (id);
    if (gen && midiOutOn)
        midiOut.addEvent (juce::MidiMessage::noteOff (juce::jlimit (1, 16, chan), note), samplePos);
}

void EwsProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isMidiClock())
    {
        const auto now = sampleClock + samplePos;
        const double d = (double)(now - clockLast);
        if (clockLast >= 0 && d > sr * 0.002 && d < sr * 0.2)
            clockTick = clockTick > 0 ? clockTick + 0.12 * (d - clockTick) : d;
        else
            clockTick = 0;
        clockLast = now;
        return;
    }
    const int ch = m.getChannel();
    auto& s = voices.shared;
    const bool member = s.mpe && ch > 1;
    if (m.isNoteOn())
    {
        notes.noteOn (m.getNoteNumber(), m.getFloatVelocity(), ch);
    }
    else if (m.isNoteOff())
        notes.noteOff (m.getNoteNumber(), ch);
    else if (m.isPitchWheel())
    {
        const float b = (float)(m.getPitchWheelValue() - 8192) / 8192.0f;
        if (member)
            s.chanBend[ch] = b;
        else
            bend = b;
    }
    else if (m.isChannelPressure())
    {
        const float v = (float)m.getChannelPressureValue() / 127.0f;
        s.chanPress[ch] = v;
        if (! member)
            pressure = v;
    }
    else if (m.isAftertouch())
        s.polyAT[m.getNoteNumber()] = (float)m.getAfterTouchValue() / 127.0f;
    else if (m.isController())
    {
        const int cc = m.getControllerNumber();
        const float v = (float)m.getControllerValue() / 127.0f;
        if (cc == 64)
        {
            notes.setSustain (v >= 0.5f);
            return;
        }
        if (cc == 120 || cc == 123)
        {
            notes.allOff();
            voices.releaseAll();
            return;
        }
        if (cc == 1)
            wheel = v;
        if (cc == 74)
            s.chanSlide[ch] = v;
        if (cc == 74 && member)
            return;
        if (const int l = learnParam.exchange (-1); l >= 0)
        {
            for (auto& c : ccMap)
                if (c == l)
                    c = -1;
            ccMap[(size_t)cc] = l;
        }
        if (const int p = ccMap[(size_t)cc]; p >= 0)
        {
            const auto w = ccFifo.write (1);
            if (w.blockSize1 > 0)
                ccQueue[(size_t)w.startIndex1] = { p, v };
        }
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        notes.allOff();
        voices.releaseAll();
    }
}
void EwsProcessor::renderTick (float* L, float* R, int n)
{
    const auto& defs = P::defs();
    const float dt = (float)n / (float)sr, k = firstBlock ? 1.0f : 1 - std::exp (-dt / 0.012f);
    for (size_t i = 0; i < (size_t)P::kNum; ++i)
        smooth[i] = defs[i].discrete ? target[i] : smooth[i] + k * (target[i] - smooth[i]);
    mod.bpm = (float)bpm;
    mod.tick (gp.data(), work, n, sr, notes.beat, playing, src);
    src[sAT] = pressure;
    src[sBend] = bend;
    src[sWheel] = wheel;
    src[sSeq] = notes.seqMod;
    src[sArp] = notes.arpMod;
    if (voices.newest != nullptr)
    {
        const auto& ls = voices.newest->lastSrc;
        for (int i : { (int)sVel, (int)sPolyAT, (int)sMpeP, (int)sMpeS, (int)sKey })
            src[i] = ls[i];
        for (int i = sAmp1; i < kNumSrc; ++i)
            src[i] = voices.newest->active ? ls[i] : 0;
    }
    numActive = 0;
    const auto& dst = P::modDestParams();
    for (int m = 0; m < 32; ++m)
    {
        const float* q = smooth.data() + P::mat (m, 0);
        const int s = (int)q[P::MxSrc], d = (int)q[P::MxDst];
        if (q[P::MxOn] > 0.5f && s > 0 && d > 0 && std::fabs (q[P::MxAmt]) > 1e-4f)
            active[numActive++] = { s, dst[(size_t)d], (int)q[P::MxCurve], q[P::MxAmt] };
    }
    gp = smooth; // equal size: copies without allocating. The per-voice range of gp is only used for display; voices apply their
                 // own modulation.
    for (int m = 0; m < numActive; ++m)
    {
        const auto& a = active[m];
        const auto& d = defs[(size_t)a.dst];
        auto& x = gp[(size_t)a.dst];
        x = d.real (d.norm (x) + a.amt * ModEngine::curve (a.curve, src[a.src]));
    }

    auto& s = voices.shared;
    s.base = smooth.data();
    s.gp = gp.data();
    s.src = src;
    s.mods = active;
    s.numMods = numActive;
    s.globalBend = bend * gp[P::Bend];
    s.seqGate = notes.seqGate;
    s.glideCoef = gp[P::Glide] < 0.0005f ? 1.0f : 1 - std::exp (-dt * 4 / gp[P::Glide]);
    s.slideCoef = 1 - std::exp (-dt * 4 / 0.09f);
    s.seqPitch += (notes.seqPitch - s.seqPitch) * (notes.seqSlide > 0.5f ? s.slideCoef : 1.0f);
    voices.glide = gp[P::Glide];
    float busL[4][kTick] = {}, busR[4][kTick] = {};
    float* bl[4] = { busL[0], busL[1], busL[2], busL[3] };
    float* br[4] = { busR[0], busR[1], busR[2], busR[3] };
    voices.render (bl, br, n);

    const FxShared fs { sr, (float)bpm, (int)gp[P::Quality] };
    std::fill (L, L + n, 0.0f);
    std::fill (R, R + n, 0.0f);
    const bool anySpectral = gp[P::esx (0, P::EMode)] > 0.5f || gp[P::esx (1, P::EMode)] > 0.5f || gp[P::esx (2, P::EMode)] > 0.5f || gp[P::esx (3, P::EMode)] > 0.5f;
    for (int e = 0; e < 4; ++e)
    {
        for (int q = 0; q < 3; ++q)
            efx[e * 3 + q].process (fs, gp.data() + P::efx (e, q, 0), nullptr, bl[e], br[e], n);
        // While any engine runs its own spectral process, the other buses are delayed by the same amount to stay aligned.
        const int sm = (int)gp[(size_t)P::esx (e, P::EMode)];
        engineSpectral[e].process (anySpectral ? sm : 0, gp[(size_t)P::esx (e, P::EAmt)], gp[(size_t)P::esx (e, P::EParam)], gp[(size_t)P::esx (e, P::EMix)], sr, bl[e], br[e], n);
        if (anySpectral && sm == 0)
            for (int c = 0; c < 2; ++c)
            {
                float* x = c == 0 ? bl[e] : br[e];
                auto& d = busDelay[e][(size_t)c];
                for (int i = 0, w = busDelayW; i < n; ++i, w = (w + 1) & (SpectralFx::latency - 1))
                    std::swap (x[i], d[(size_t)w]);
            }
        float pk = 0;
        for (int i = 0; i < n; ++i)
        {
            L[i] += bl[e][i];
            R[i] += br[e][i];
            pk = std::max (pk, std::fabs (bl[e][i]));
        }
        auto& lv = tele.engineLevel[(size_t)e];
        const float o = lv.load (std::memory_order_relaxed);
        lv.store (std::max (pk, o * (1 - dt * 6)), std::memory_order_relaxed);
    }
    busDelayW = (busDelayW + n) & (SpectralFx::latency - 1);
    globalFilter.process ((int)gp[P::GType], gp[P::GCut], gp[P::GRes], 0, (float)sr, L, R, n);
    spectral.process ((int)gp[P::SxMode], gp[P::SxAmt], gp[P::SxParam], gp[P::SxMix], sr, L, R, n);
    if (gp[P::FxPar] < 0.5f)
        for (int q = 0; q < 8; ++q)
            gfx[q].process (fs, gp.data() + P::gfx (q, 0), irs[(size_t)q]->get(), L, R, n);
    else
    {
        float iL[kTick], iR[kTick], sL[kTick] = {}, sR[kTick] = {};
        std::copy (L, L + n, iL);
        std::copy (R, R + n, iR);
        int used = 0;
        for (int q = 0; q < 8; ++q)
        {
            if (gp[(size_t)P::gfx (q, P::FxType)] < 0.5f || gp[(size_t)P::gfx (q, P::FxOn)] < 0.5f)
            {
                float tl[kTick] = {}, tr[kTick] = {};
                gfx[q].process (fs, gp.data() + P::gfx (q, 0), irs[(size_t)q]->get(), tl, tr, n);
                for (int i = 0; i < n; ++i)
                {
                    sL[i] += tl[i];
                    sR[i] += tr[i];
                }
                continue;
            }
            float tl[kTick], tr[kTick];
            std::copy (iL, iL + n, tl);
            std::copy (iR, iR + n, tr);
            gfx[q].process (fs, gp.data() + P::gfx (q, 0), irs[(size_t)q]->get(), tl, tr, n);
            for (int i = 0; i < n; ++i)
            {
                sL[i] += tl[i];
                sR[i] += tr[i];
            }
            ++used;
        }
        if (used > 0)
        {
            const float g = 1 / std::sqrt ((float)used);
            for (int i = 0; i < n; ++i)
            {
                L[i] = sL[i] * g;
                R[i] = sR[i] * g;
            }
        }
    }
    master.process (gp.data(), L, R, n);
    const float ds = 1 / (0.012f * (float)sr);
    for (int i = 0; i < n; ++i)
    {
        if (duck != duckTarget)
            duck = duckTarget > duck ? std::min (duckTarget, duck + ds) : std::max (duckTarget, duck - ds);
        L[i] *= duck;
        R[i] *= duck;
        if (! std::isfinite (L[i]) || ! std::isfinite (R[i]))
        {
            L[i] = R[i] = 0;
            panic = true;
        }
    }
    firstBlock = false;
}
void EwsProcessor::processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    const int N = buf.getNumSamples();
    if (N == 0)
        return;
    juce::AudioProcessLoadMeasurer::ScopedTimer timer (load, N);
    ++epoch.n;
    bool hostPlay = false, hostTempo = false;
    double ppq = 0;
    if (auto* ph = getPlayHead())
        if (const auto pos = ph->getPosition())
        {
            if (const auto b = pos->getBpm(); b && *b > 0)
            {
                bpm = clampv (*b, 20.0, 999.0);
                hostTempo = true;
            }
            hostPlay = pos->getIsPlaying();
            if (const auto q = pos->getPpqPosition())
                ppq = *q;
            else
                hostPlay = false;
        }
    // Tempo priority: host, then incoming MIDI clock (24 ticks per beat), then the internal tempo control.
    if (! hostTempo)
        bpm = clockTick > 0 && sampleClock - clockLast < (juce::int64) (sr * 0.5)
                  ? clampv (sr * 60 / (24 * clockTick), 20.0, 999.0)
                  : (double)value (P::Tempo);
    playing = hostPlay;
    keyboard.processNextMidiBuffer (midi, 0, N, true);
    midiOut.clear();
    samplePos = 0;
    if (panic.exchange (false))
    {
        voices.releaseAll();
        notes.reset();
    }
    computeTargets (N);
    midiOutOn = target[P::MidiOut] > 0.5f;
    auto& s = voices.shared;
    s.mpe = target[P::MpeOn] > 0.5f;
    auto& c = s.ctx;
    c.sr = sr;
    c.quality = (int)target[P::Quality];
    c.bpm = (float)bpm;
    c.arr = &work;
    c.grainView = &tele.grains;
    for (size_t i = 0; i < 18; ++i)
        c.tables[i] = tables[i]->get();
    for (size_t i = 0; i < 10; ++i)
        c.samples[i] = samples[i]->get();
    if (firstBlock)
        smooth = gp = target;
    s.base = smooth.data();
    s.src = src;
    static const int lim[] = { 8, 12, 16, 24 };
    voices.setMode ((int)target[P::VMode]);
    voices.priority = (int)target[P::Priority];
    voices.limit = lim[clampv ((int)target[P::Polyphony], 0, 3)];
    notes.configure (target.data(), work, sr, bpm);
    notes.syncHost (hostPlay, ppq);
    float* L = buf.getWritePointer (0);
    const bool mono = buf.getNumChannels() < 2;
    auto it = midi.begin();
    float tr[kTick], pl = 0, pr = 0, sq = 0;
    for (int pos = 0; pos < N;)
    {
        samplePos = pos;
        while (it != midi.end() && (*it).samplePosition <= pos)
        {
            handleMidi ((*it).getMessage());
            ++it;
        }
        const int next = notes.fire();
        int n = std::min ({ kTick, N - pos, next });
        if (it != midi.end())
            n = std::min (n, (*it).samplePosition - pos);
        n = std::max (1, n);
        float* R = mono ? tr : buf.getWritePointer (1) + pos;
        renderTick (L + pos, R, n);
        for (int i = 0; i < n; ++i)
        {
            pl = std::max (pl, std::fabs (L[pos + i]));
            pr = std::max (pr, std::fabs (R[i]));
            sq += L[pos + i] * L[pos + i] + R[i] * R[i];
        }
        if (mono)
            for (int i = 0; i < n; ++i)
                L[pos + i] = 0.5f * (L[pos + i] + tr[i]);
        notes.advance (n);
        pos += n;
    }
    for (int ch = 2; ch < buf.getNumChannels(); ++ch)
        buf.clear (ch, 0, N);
    midi.clear();
    if (midiOutOn)
        midi.addEvents (midiOut, 0, N, 0);
    const float fall = std::exp (-(float)N / (float)(sr * 0.35));
    rmsZ = rmsZ * fall + (1 - fall) * sq / (float)(2 * N);
    tele.peakL = std::max (pl, tele.peakL.load() * fall);
    tele.peakR = std::max (pr, tele.peakR.load() * fall);
    tele.rms = std::sqrt (rmsZ);
    tele.gr = master.reduction();
    tele.voices = voices.activeCount();
    tele.seqStep = notes.seqStep;
    tele.arpStep = notes.arpStep;
    for (int i = 0; i < kNumSrc; ++i)
        tele.src[(size_t)i].store (src[i], std::memory_order_relaxed);
    for (int i = 0; i < 4; ++i)
    {
        tele.lfoPhase[(size_t)i] = mod.phase[i];
        tele.motionPhase[(size_t)i] = mod.motionPhase[i];
    }
    for (int i = 0; i < P::matStart; ++i)
        tele.live[(size_t)i].store (gp[(size_t)i], std::memory_order_relaxed);
    wantLatency = latencyFor ([this] (int i) { return target[(size_t)i]; });
    sampleClock += N;
    ++epoch.n;
}
void EwsProcessor::timerCallback()
{
    tele.cpu = (float)load.getLoadAsProportion();
    if (getLatencySamples() != wantLatency)
        setLatencySamples (wantLatency);
    const auto r = ccFifo.read (ccFifo.getNumReady());
    for (int i = 0; i < r.blockSize1 + r.blockSize2; ++i)
    {
        const auto e = ccQueue[(size_t)(i < r.blockSize1 ? r.startIndex1 + i : r.startIndex2 + i - r.blockSize1)];
        param (e.param)->setValueNotifyingHost (e.v);
    }
}
bool EwsProcessor::renderAudio (EwsProcessor& p, int note, double hold, double tail, juce::AudioBuffer<float>& out, double rate)
{
    p.setNonRealtime (true);
    p.prepareToPlay (rate, 512);
    const int total = (int)((hold + tail) * rate), off = (int)(hold * rate);
    out.setSize (2, total);
    out.clear();
    juce::AudioBuffer<float> b (2, 512);
    for (int pos = 0; pos < total; pos += 512)
    {
        juce::MidiBuffer m;
        if (pos == 0)
            m.addEvent (juce::MidiMessage::noteOn (1, note, 0.8f), 0);
        if (off >= pos && off < pos + 512)
            m.addEvent (juce::MidiMessage::noteOff (1, note), off - pos);
        p.processBlock (b, m);
        const int n = std::min (512, total - pos);
        for (int c = 0; c < 2; ++c)
            out.copyFrom (c, pos, b, c, 0, n);
    }
    return true;
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new EwsProcessor();
}
