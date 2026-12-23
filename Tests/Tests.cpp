// Console test program. Covers the acceptance list in the specification that can be verified without a DAW.
#include "../Source/Core/Processor.h"
#include "../Source/Presets/PresetManager.h"
#include "../Source/Generative/Generator.h"
#include "../Source/GUI/Controls.h"
#include <iostream>
#include <chrono>

// ---- allocation guard: any malloc/free on the audio thread inside processBlock is counted ----
static thread_local bool gGuard = false;
static std::atomic<int> gAllocs { 0 };
#if defined(__GLIBC__) && ! defined(__SANITIZE_ADDRESS__)
#define EWS_ALLOC_GUARD 1
extern "C"
{
    void* __libc_malloc (size_t);
    void __libc_free (void*);
    void* __libc_realloc (void*, size_t);
    void* __libc_calloc (size_t, size_t);
    void* malloc (size_t n)
    {
        if (gGuard)
            ++gAllocs;
        return __libc_malloc (n);
    }
    void free (void* p)
    {
        if (gGuard && p != nullptr)
            ++gAllocs;
        __libc_free (p);
    }
    void* realloc (void* p, size_t n)
    {
        if (gGuard)
            ++gAllocs;
        return __libc_realloc (p, n);
    }
    void* calloc (size_t a, size_t b)
    {
        if (gGuard)
            ++gAllocs;
        return __libc_calloc (a, b);
    }
}
#endif

using juce::String;
using Buf = juce::AudioBuffer<float>;
using Msg = juce::MidiMessage;
static int passed = 0, failed = 0;
static void check (bool ok, const String& what, const String& detail = {})
{
    (ok ? passed : failed)++;
    std::cout << (ok ? "  ok    " : "  FAIL  ") << what << (detail.isNotEmpty() ? "  [" + detail + "]" : String()) << std::endl;
}

struct Host : juce::AudioPlayHead
{
    double bpm = 120, ppq = 0;
    bool playing = false;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i;
        i.setBpm (bpm);
        i.setPpqPosition (ppq);
        i.setIsPlaying (playing);
        return i;
    }
};
struct Rig
{
    std::unique_ptr<EwsProcessor> own { new EwsProcessor() };
    EwsProcessor& p { *own };
    Host host;
    double sr;
    int block;
    juce::int64 now = 0;
    std::vector<std::pair<juce::int64, Msg>> script;
    std::vector<std::pair<juce::int64, Msg>> out;
    int nonFinite = 0;
    float peak = 0;
    explicit Rig (double s = 48000, int b = 256) : sr (s), block (b)
    {
        p.setPlayHead (&host);
        prep();
    }
    void prep()
    {
        p.setRateAndBufferSizeDetails (sr, block);
        p.prepareToPlay (sr, block);
    }
    void set (const char* id, float v)
    {
        const int i = P::find (id);
        jassert (i >= 0);
        if (i < 0)
        {
            std::cout << "unknown id " << id << std::endl;
            std::exit (2);
        }
        p.setValue (i, v);
    }
    void at (double t, Msg m) { script.push_back ({ now + (juce::int64) (t * sr), m }); }
    void on (double t, int n, float v = 0.8f, int ch = 1) { at (t, Msg::noteOn (ch, n, v)); }
    void off (double t, int n, int ch = 1) { at (t, Msg::noteOff (ch, n)); }
    Buf run (double secs)
    {
        const int total = (int)(secs * sr);
        Buf o (2, total), b (2, block);
        int pos = 0;
        juce::MidiBuffer m;
        m.ensureSize (32768);
        while (pos < total)
        {
            const int n = std::min (block, total - pos);
            Buf view (b.getArrayOfWritePointers(), 2, n);
            m.clear();
            for (auto& e : script)
                if (e.first >= now && e.first < now + n)
                    m.addEvent (e.second, (int)(e.first - now));
            gGuard = true;
            p.processBlock (view, m);
            gGuard = false;
            for (const auto x : m)
                out.push_back ({ now + x.samplePosition, x.getMessage() });
            for (int c = 0; c < 2; ++c)
            {
                o.copyFrom (c, pos, view, c, 0, n);
                for (int i = 0; i < n; ++i)
                {
                    const float v = view.getSample (c, i);
                    if (! std::isfinite (v))
                        ++nonFinite;
                    peak = std::max (peak, std::fabs (v));
                }
            }
            if (host.playing)
                host.ppq += n * host.bpm / 60 / sr;
            now += n;
            pos += n;
        }
        return o;
    }
    std::vector<double> onsets (int note = -1) const
    {
        std::vector<double> r;
        for (auto& e : out)
            if (e.second.isNoteOn() && (note < 0 || e.second.getNoteNumber() == note))
                r.push_back ((double)e.first / sr);
        return r;
    }
    std::vector<int> notes() const
    {
        std::vector<int> r;
        for (auto& e : out)
            if (e.second.isNoteOn())
                r.push_back (e.second.getNoteNumber());
        return r;
    }
    bool balanced() const
    {
        std::map<int, int> c;
        for (auto& e : out)
        {
            if (e.second.isNoteOn())
            {
                if (++c[e.second.getNoteNumber()] > 1)
                    return false;
            }
            else if (e.second.isNoteOff())
                --c[e.second.getNoteNumber()];
        }
        for (auto& x : c)
            if (x.second != 0)
                return false;
        return true;
    }
};
static float rms (const Buf& b, double from, double to, double sr)
{
    const int a = (int)(from * sr), n = std::min (b.getNumSamples(), (int)(to * sr)) - a;
    return n > 0 ? 0.5f * (b.getRMSLevel (0, a, n) + b.getRMSLevel (1, a, n)) : 0;
}
static double pitchOf (const Buf& b, double from, double sr)
{
    return WaveImport::detectPitch (b.getReadPointer (0) + (int)(from * sr), 8192, sr);
}
static std::vector<float> spectrum (const float* x, int order)
{
    const int n = 1 << order;
    juce::dsp::FFT f (order);
    std::vector<float> d ((size_t)n * 2, 0.0f);
    for (int i = 0; i < n; ++i)
    {
        const double w = 0.35875 - 0.48829 * std::cos (juce::MathConstants<double>::twoPi * i / n) +
                         0.14128 * std::cos (2 * juce::MathConstants<double>::twoPi * i / n) -
                         0.01168 * std::cos (3 * juce::MathConstants<double>::twoPi * i / n);
        d[(size_t)i] = x[i] * (float)w;
    }
    f.performFrequencyOnlyForwardTransform (d.data());
    d.resize ((size_t)n / 2);
    return d;
}
static void only (Rig& r, int e)
{
    for (int k = 0; k < 4; ++k)
        r.p.setValue (P::e (k, P::On), k == e);
    r.p.ensureResources();
}

static void testEngines()
{
    std::cout << "Engines" << std::endl;
    for (int e = 0; e < 4; ++e)
    {
        Rig r;
        only (r, e);
        r.on (0.1, 57);
        r.off (1.1, 57);
        auto b = r.run (3.5);
        const float s = rms (b, 0.3, 1, r.sr), q = rms (b, 0, 0.09, r.sr), t = rms (b, 3, 3.5, r.sr);
        check (s > 0.01f && q < 1e-6f && t < 1e-4f && r.nonFinite == 0, P::engineNames[e] + " plays, starts silent, ends silent",
               "rms " + String (s, 3));
        if (e != 2)
        {
            const double f = pitchOf (b, 0.5, r.sr);
            check (std::fabs (f / 220 - 1) < 0.006, P::engineNames[e] + " is in tune (A3)", String (f, 2) + " Hz");
        }
    }
    {
        Rig r;
        only (r, 0);
        r.set ("e2_on", 1);
        r.set ("e3_on", 1);
        r.set ("e4_on", 1);
        r.p.ensureResources();
        r.on (0, 60);
        auto b = r.run (1);
        check (rms (b, 0.3, 1, r.sr) > 0.02f && r.nonFinite == 0, "All four engines run in one voice");
    }
    {
        Rig r;
        only (r, 3);
        bool ok = true;
        String bad;
        for (int a = 0; a < 10; ++a)
        {
            r.set ("mu_algo", (float)a);
            r.set ("mu_int", 0.6f);
            r.on (0.02, 50);
            r.off (0.4, 50);
            auto b = r.run (0.9);
            if (rms (b, 0.1, 0.4, r.sr) < 0.01f)
            {
                ok = false;
                bad << P::mutationNames[a] << " ";
            }
        }
        check (ok && r.nonFinite == 0, "All 10 mutation algorithms produce sound", bad);
    }
    {
        Rig r;
        only (r, 2);
        bool ok = true;
        for (int s = 0; s < 6; ++s)
            for (int m = 0; m < 4; ++m)
            {
                r.set ("tx_sample", (float)s);
                r.set ("tx_mode", (float)m);
                r.p.ensureResources();
                r.on (0.02, 60);
                r.off (0.5, 60);
                auto b = r.run (0.9);
                ok = ok && rms (b, 0.1, 0.5, r.sr) > 0.004f;
            }
        check (ok && r.nonFinite == 0, "All built-in samples in all 4 playback modes");
    }
    {
        bool ok = true;
        String bad;
        Rig r;
        only (r, 0);
        r.set ("osc1_table", 0);
        r.set ("osc1_pos", 0.67f);
        for (int f = 0; f < 9; ++f)
            for (float cut : { 25.0f, 800.0f, 19000.0f })
                for (float q : { 0.0f, 1.0f })
                {
                    r.set ("e1_ftype", (float)f);
                    r.set ("e1_cut", cut);
                    r.set ("e1_res", q);
                    r.set ("e1_drive", q);
                    r.on (0.01, 45, 1);
                    r.off (0.2, 45);
                    r.peak = 0;
                    r.run (0.35);
                    if (r.peak > 1.01f || r.nonFinite)
                    {
                        ok = false;
                        bad << P::filterNames[f] << " " << r.peak << " ";
                    }
                }
        check (ok, "9 filter modes stay stable at extreme cutoff, resonance and drive", bad);
    }
    { // hard sync, FM, unison
        Rig r;
        only (r, 0);
        r.set ("osc2_level", 0.7f);
        r.set ("sync", 1);
        r.set ("osc2_coarse", 7);
        r.set ("fm_amt", 0.4f);
        r.set ("e1_uni", 8);
        r.set ("e1_det", 30);
        r.on (0, 60);
        auto b = r.run (1);
        float diff = 0;
        for (int i = 24000; i < 48000; ++i)
            diff += std::fabs (b.getSample (0, i) - b.getSample (1, i));
        check (rms (b, 0.2, 1, r.sr) > 0.02f && diff / 24000 > 0.005f && r.nonFinite == 0,
               "Sync + FM + 8x unison: stable and stereo");
    }
}
static void testWavetable()
{
    std::cout << "Wavetable core" << std::endl;
    auto saw = Wavetable::build (Wavetable::factory (0), "x");
    check (saw->numFrames == 256, "Factory table has 256 frames x 2048 samples");
    float dc = 0, pk = 0;
    for (auto& f : saw->source)
    {
        float s = 0;
        for (float x : f)
        {
            s += x;
            pk = std::max (pk, std::fabs (x));
        }
        dc = std::max (dc, std::fabs (s / 2048));
    }
    check (dc < 1e-4f && pk <= 1.0001f, "DC removed, normalised");
    { // aliasing: play a bright saw at C8 and compare energy off the harmonic grid with energy on it
        Rig r;
        only (r, 0);
        r.set ("osc1_pos", 0.6667f);
        r.set ("e1_ftype", 0);
        r.set ("limiter", 0);
        r.set ("e1_level", 0.4f);
        double worst = -200;
        for (int n : { 84, 96, 103, 108 })
        {
            r.on (0.05, n);
            r.off (1.4, n);
            auto b = r.run (2.0);
            auto s = spectrum (b.getReadPointer (0) + 20000, 14);
            const double f0 = 440 * std::pow (2.0, (n - 69) / 12.0), bin = 48000.0 / 16384;
            double top = 0, bad = 0;
            for (int k = 20; k < 8192; ++k)
            {
                const double h = k * bin / f0, d = std::fabs (h - std::round (h)) * f0 / bin;
                top = std::max (top, (double)s[(size_t)k]);
                if (d > 6 || h < 0.5)
                    bad = std::max (bad, (double)s[(size_t)k]);
            }
            worst = std::max (worst, 20 * std::log10 (bad / top));
        }
        check (worst < -60, "Aliasing products of a saw, C6 to C8", String (worst, 1) + " dB worst");
    }
    {
        // A click is a sample step larger than the waveform itself makes when the position is not moving.
        Rig r;
        only (r, 0);
        r.set ("osc1_table", 0);
        r.set ("osc1_pos", 0);
        r.on (0, 48);
        r.run (0.6);
        auto steepest = [] (const Buf& b)
        {
            float j = 0;
            for (int k = 1; k < b.getNumSamples(); ++k)
                j = std::max (j, std::fabs (b.getSample (0, k) - b.getSample (0, k - 1)));
            return j;
        };
        float still = steepest (r.run (0.2)), moving = 0;
        for (int i = 0; i < 40; ++i)
        {
            r.set ("osc1_pos", (float)i / 39 * 0.3f);
            moving = std::max (moving, steepest (r.run (0.02)));
        }
        still = std::max (still, steepest (r.run (0.2)));
        check (moving < still * 1.15f, "Scanning the sine to triangle region is click free",
               "steepest step " + String (moving, 4) + " moving, " + String (still, 4) + " still");
    }
    { // import: write a pitched file, convert, export, read back
        const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ews_test");
        dir.createDirectory();
        auto in = dir.getChildFile ("tone.wav");
        in.deleteFile();
        Buf b (1, 44100);
        for (int i = 0; i < 44100; ++i)
        {
            double t = i / 44100.0, x = 0;
            for (int h = 1; h < 12; ++h)
                x += std::sin (2 * juce::MathConstants<double>::pi * 196 * h * t) / h * std::exp (-t * h * 0.4);
            b.setSample (0, i, (float)(x * 0.4));
        }
        {
            std::unique_ptr<juce::OutputStream> o (in.createOutputStream().release());
            juce::WavAudioFormat w;
            auto wr = w.createWriterFor (
                o, juce::AudioFormatWriterOptions {}.withSampleRate (44100).withNumChannels (1).withBitsPerSample (24));
            wr->writeFromAudioSampleBuffer (b, 0, 44100);
        }
        check (std::fabs (WaveImport::detectPitch (b.getReadPointer (0) + 1000, 8192, 44100) - 196) < 0.6,
               "Cycle detection finds 196 Hz");
        Rig r;
        r.p.importTable (0, in, WaveImport::Method::cycles);
        auto* t = r.p.table (14);
        check (t != nullptr && t->numFrames > 100, "WAV to wavetable", String (t->numFrames) + " frames");
        auto ex = dir.getChildFile ("export.wav");
        check (WaveImport::saveWav (*t, ex) && WaveImport::isTableFile (ex), "Wavetable export");
        const auto keep = t->source[50];
        r.p.importTable (1, ex, WaveImport::Method::cycles);
        float d = 0;
        for (size_t i = 0; i < 2048; ++i)
            d = std::max (d, std::fabs (r.p.table (15)->source[50][i] - keep[i]));
        check (r.p.table (15)->numFrames == t->numFrames && d < 0.02f, "Re-import is identical", "max diff " + String (d, 5));
        r.p.importTable (2, in, WaveImport::Method::spectral);
        check (r.p.table (16)->numFrames > 20, "Spectral-to-wavetable");
        only (r, 0);
        r.set ("osc1_table", 14);
        r.on (0, 55);
        auto a = r.run (0.6);
        check (std::fabs (pitchOf (a, 0.2, r.sr) / 196 - 1) < 0.01, "Imported table plays in tune");
        r.p.importSample (0, in);
        check (std::fabs (r.p.sample (6)->rootHz - 196) < 1.0f, "Sample import detects root pitch");
        r.p.sampleToPartials (6, false);
        check (r.p.arrays.get (Arr::partialA) > 0.9f && r.p.arrays.get (Arr::partialA + 20) < 0.3f,
               "Sample-to-spectral analysis");
        only (r, 2);
        r.set ("tx_sample", 6);
        r.set ("tx_mode", 2);
        r.off (0, 55);
        r.on (0.01, 57);
        a = r.run (1.5);
        check (std::fabs (pitchOf (a, 0.5, r.sr) / 220 - 1) < 0.01, "Imported sample tracks the keyboard",
               String (pitchOf (a, 0.5, r.sr), 1) + " Hz");
        const auto st = r.p.saveState();
        Rig q;
        q.p.loadState (st);
        check (q.p.sample (6) != nullptr && q.p.sample (6)->length == 44100 &&
                   q.p.table (14)->numFrames == r.p.table (14)->numFrames,
               "External files restored with the state");
        auto away = dir.getChildFile ("moved.wav");
        away.deleteFile();
        in.moveFileTo (away);
        Rig z;
        z.p.loadState (st);
        check (z.p.userSample[0].error.isNotEmpty(), "Missing file is reported, not fatal");
        z.p.importSample (0, away);
        check (z.p.userSample[0].error.isEmpty() && z.p.sample (6) != nullptr, "Relink restores the sample");
        r.set ("mu_int", 0.5f);
        r.p.printMutation (3);
        check (r.p.table (17)->numFrames == 256 && r.p.table (17)->source[200] != r.p.table (17)->source[10],
               "Print mutation to wavetable");
        for (auto& ut : r.p.userTable)
            if (ut.path.startsWith (EwsProcessor::userDir().getFullPathName()))
                juce::File (ut.path).deleteFile();
        dir.deleteRecursively();
    }
}
static void testVoices()
{
    std::cout << "Voices" << std::endl;
    {
        Rig r;
        r.set ("poly", 3);
        for (int i = 0; i < 24; ++i)
            r.on (0.001 * i, 36 + i * 2);
        r.run (0.5);
        check (r.p.tele.voices == 24, "24-voice polyphony", String (r.p.tele.voices.load()) + " active");
        for (int i = 0; i < 10; ++i)
            r.on (0.01 * i, 37 + i * 2);
        r.run (0.3);
        check (r.p.tele.voices == 24 && r.nonFinite == 0, "Stealing keeps the limit");
        r.at (0, Msg::allNotesOff (1));
        r.run (2);
        check (r.p.tele.voices == 0, "All notes off clears every voice");
    }
    {
        Rig r;
        r.set ("poly", 0);
        r.set ("e1_level", 0.4f);
        for (int i = 0; i < 8; ++i)
            r.on (0, 40 + i * 3);
        r.run (0.5);
        const float base = [&]
        {
            auto b = r.run (0.2);
            float j = 0;
            for (int k = 1; k < b.getNumSamples(); ++k)
                j = std::max (j, std::fabs (b.getSample (0, k) - b.getSample (0, k - 1)));
            return j;
        }();
        r.on (0.1, 80);
        r.on (0.15, 82);
        auto b = r.run (0.3);
        float j = 0;
        for (int k = 1; k < b.getNumSamples(); ++k)
            j = std::max (j, std::fabs (b.getSample (0, k) - b.getSample (0, k - 1)));
        check (j < base * 2.0f + 0.02f, "Voice stealing without clicks", "step " + String (j, 4) + " vs " + String (base, 4));
    }
    {
        Rig r;
        r.set ("vmode", 1);
        r.on (0, 60);
        r.on (0.2, 67);
        r.off (0.4, 67);
        auto b = r.run (0.7);
        check (r.p.tele.voices == 1 && std::fabs (pitchOf (b, 0.22, r.sr) / 392 - 1) < 0.01 &&
                   std::fabs (pitchOf (b, 0.5, r.sr) / 261.6 - 1) < 0.01,
               "Mono, last-note priority with return to held note");
    }
    {
        Rig r;
        r.set ("vmode", 1);
        r.set ("prio", 1);
        r.on (0, 60);
        r.on (0.1, 67);
        auto b = r.run (0.5);
        check (std::fabs (pitchOf (b, 0.2, r.sr) / 261.6 - 1) < 0.01, "Low-note priority");
    }
    {
        Rig r;
        r.set ("vmode", 2);
        r.set ("glide", 0.4f);
        r.on (0, 48);
        r.on (0.3, 60);
        auto b = r.run (1.6);
        const double m = pitchOf (b, 0.33, r.sr), e = pitchOf (b, 1.3, r.sr);
        check (m > 132 && m < 255 && std::fabs (e / 261.6 - 1) < 0.01, "Legato glide passes through intermediate pitch",
               String (m, 0) + " then " + String (e, 0) + " Hz");
    }
    {
        Rig r;
        r.at (0, Msg::controllerEvent (1, 64, 127));
        r.on (0.01, 60);
        r.off (0.1, 60);
        auto b = r.run (1);
        check (rms (b, 0.8, 1, r.sr) > 0.01f, "Sustain pedal holds");
        r.at (0, Msg::controllerEvent (1, 64, 0));
        r.run (1.5);
        check (r.p.tele.voices == 0, "Sustain release");
    }
    {
        Rig r;
        r.set ("bend", 2);
        r.on (0, 57);
        r.at (0.2, Msg::pitchWheel (1, 16383));
        auto b = r.run (0.7);
        check (std::fabs (pitchOf (b, 0.4, r.sr) / 246.94 - 1) < 0.01, "Pitch bend +2 semitones");
    }
    {
        Rig r;
        r.set ("mpe", 1);
        r.on (0, 57, 0.8f, 3);
        r.at (0.1, Msg::pitchWheel (3, 8192 + 8192 * 12 / 48));
        r.at (0.1, Msg::pitchWheel (4, 0));
        r.at (0.1, Msg::channelPressureChange (3, 127));
        r.at (0.1, Msg::controllerEvent (3, 74, 127));
        auto b = r.run (0.7);
        check (std::fabs (pitchOf (b, 0.4, r.sr) / 440 - 1) < 0.01 && r.p.tele.src[sMpeP] > 0.99f && r.p.tele.src[sMpeS] > 0.99f,
               "MPE: per-note bend, pressure and slide");
    }
    {
        Rig r;
        r.at (0, Msg::controllerEvent (1, 20, 64));
        r.p.learnParam = P::e (0, P::Cut);
        r.run (0.05);
        check (r.p.ccMap[20] == P::e (0, P::Cut), "MIDI learn binds a controller");
    }
}
static void testArp()
{
    std::cout << "Arpeggiator" << std::endl;
    auto seq = [] (int mode, int oct, double secs, std::initializer_list<int> keys)
    {
        auto r = std::make_unique<Rig>();
        r->set ("midiout", 1);
        r->set ("arp_on", 1);
        r->set ("arp_mode", (float)mode);
        r->set ("arp_oct", (float)oct);
        for (int k : keys)
            r->on (0, k);
        r->run (secs);
        return r;
    };
    auto expect = [&] (int mode, int oct, std::initializer_list<int> keys, std::vector<int> want)
    {
        auto r = seq (mode, oct, 0.25 * (double)want.size() - 0.01, keys);
        const auto got = r->notes();
        String s;
        for (int n : got)
            s << n << " ";
        check (got == want, "Mode " + P::defs()[P::ArpMode].choices[mode], s);
    };
    expect (0, 1, { 64, 60, 67 }, { 60, 64, 67, 60, 64, 67 });
    expect (1, 1, { 64, 60, 67 }, { 67, 64, 60, 67 });
    expect (2, 1, { 64, 60, 67 }, { 60, 64, 67, 64, 60, 64 });
    expect (3, 1, { 64, 60, 67 }, { 67, 64, 60, 64, 67 });
    expect (4, 1, { 64, 60, 67 }, { 60, 64, 67, 67, 64, 60, 60 });
    expect (6, 1, { 64, 60, 67 }, { 64, 60, 67, 64 });
    expect (0, 2, { 60, 64 }, { 60, 64, 72, 76, 60 });
    expect (8, 2, { 64, 60 }, { 64, 76, 60, 72 });
    expect (9, 1, { 60, 64, 67, 71 }, { 60, 64, 67, 71, 60 });
    {
        auto r = seq (7, 1, 0.49, { 60, 64, 67 });
        check (r->notes().size() == 6, "Chord mode plays the full chord");
    }
    {
        auto r = seq (0, 1, 4, { 60 });
        double err = 0;
        const auto o = r->onsets();
        for (size_t i = 0; i < o.size(); ++i)
            err = std::max (err, std::fabs (o[i] - 0.25 * (double)i));
        check (o.size() == 16 && err < 2.1 / 48000, "1/8 at 120 BPM is sample accurate",
               "max error " + String (err * 48000, 1) + " samples");
    }
    {
        Rig r;
        r.set ("midiout", 1);
        r.set ("arp_on", 1);
        r.set ("arp_swing", 0.5f);
        r.on (0, 60);
        r.run (1);
        const auto o = r.onsets();
        check (o.size() >= 4 && std::fabs (o[1] - 0.3125) < 1e-3 && std::fabs (o[2] - 0.5) < 1e-3, "Swing delays off-beats only");
    }
    {
        Rig r;
        r.set ("midiout", 1);
        r.set ("arp_on", 1);
        r.set ("arp_gate", 0.5f);
        r.on (0, 60);
        r.run (0.24);
        double g = 0;
        for (auto& e : r.out)
            if (e.second.isNoteOff())
                g = (double)e.first / r.sr;
        check (std::fabs (g - 0.125) < 1e-3, "Gate length 50 %");
    }
    {
        Rig r;
        r.set ("midiout", 1);
        r.set ("arp_on", 1);
        r.set ("arp_latch", 1);
        r.on (0, 60);
        r.off (0.1, 60);
        r.run (2);
        const auto n = r.notes().size();
        r.on (0, 72);
        r.off (0.05, 72);
        r.out.clear();
        r.run (1);
        bool all = true;
        for (int x : r.notes())
            all = all && x == 72;
        check (n == 8 && all && r.notes().size() >= 4, "Latch holds and a new key replaces it");
        r.set ("arp_latch", 0);
        r.run (1);
        check (r.p.tele.voices == 0, "Latch off stops the notes");
    }
    {
        Rig r;
        r.set ("midiout", 1);
        r.set ("arp_on", 1);
        r.set ("arp_div", 16);
        r.set ("arp_gate", 1);
        r.set ("arp_human", 0.8f);
        r.set ("arp_rnd", 0.5f);
        r.set ("arp_prob", 0.7f);
        for (int i = 0; i < 16; ++i)
            r.p.arrays.set (Arr::arp (Arr::ARatchet, i), (float)(1 + i % 4));
        Rng q (4);
        for (int i = 0; i < 200; ++i)
        {
            const int n = 48 + q.below (24);
            const double t = q.uni() * 8;
            r.on (t, n);
            r.off (t + 0.05 + q.uni(), n);
        }
        r.run (12);
        check (r.balanced() && r.p.tele.voices == 0, "Random stress: no stuck and no doubled notes",
               String ((int)r.notes().size()) + " notes");
    }
}
static void testSeq()
{
    std::cout << "Sequencer" << std::endl;
    auto lane = [] (Rig& r, int l, std::initializer_list<float> v)
    {
        int i = 0;
        for (float x : v)
            r.p.arrays.set (Arr::seq (0, l, i++), x);
    };
    {
        Rig r;
        r.set ("midiout", 1);
        r.set ("seq_on", 1);
        r.set ("seq_len", 4);
        lane (r, Arr::SPitch, { 0, 3, 7, 12 });
        r.on (0, 48);
        r.off (0.9, 48);
        r.run (2);
        const auto o = r.onsets();
        double err = 0;
        for (size_t i = 0; i < o.size(); ++i)
            err = std::max (err, std::fabs (o[i] - 0.125 * (double)i));
        check (r.notes() == std::vector<int> ({ 48, 51, 55, 60, 48, 51, 55, 60 }) && err < 2.1 / 48000,
               "One long C produces the pattern, sample accurate");
        check (r.balanced() && r.p.tele.voices == 0, "Stops on release without hanging notes");
    }
    {
        Rig r;
        r.set ("midiout", 1);
        r.set ("seq_on", 1);
        lane (r, Arr::SOn, { 1, 0, 1, 0 });
        lane (r, Arr::SRatchet, { 1, 1, 4, 1 });
        r.on (0, 60);
        r.run (0.49);
        check (r.notes().size() == 5, "Rests and ratchets", String ((int)r.notes().size()) + " notes");
    }
    {
        Rig r;
        r.set ("midiout", 1);
        r.set ("seq_on", 1);
        lane (r, Arr::SProb, { 0, 0, 0, 0, 0, 0, 0, 0 });
        r.on (0, 60);
        r.run (0.99);
        check (r.notes().empty(), "Probability zero is silent");
    }
    {
        Rig r;
        r.set ("midiout", 1);
        r.set ("seq_on", 1);
        lane (r, Arr::STie, { 0, 1, 1, 0 });
        r.on (0, 60);
        r.run (0.49);
        double off = 0;
        for (auto& e : r.out)
            if (e.second.isNoteOff())
            {
                off = (double)e.first / r.sr;
                break;
            }
        check (r.notes().size() == 2 && off > 0.3 && off < 0.375, "Tie joins steps into one note", "ends at " + String (off, 3));
    }
    {
        Rig r;
        r.set ("seq_on", 1);
        r.set ("seq_mode", 1);
        lane (r, Arr::SPitch, { 0, 0, 0, 0, 12, 12, 12, 12 });
        r.on (0, 57);
        auto b = r.run (1);
        check (r.p.tele.voices == 1 && std::fabs (pitchOf (b, 0.2, r.sr) / 220 - 1) < 0.01 &&
                   std::fabs (pitchOf (b, 0.6, r.sr) / 440 - 1) < 0.01,
               "Pitch mode moves one held voice");
    }
    {
        Rig r;
        r.set ("seq_on", 1);
        r.set ("seq_mode", 2);
        lane (r, Arr::SOn, { 1, 0, 1, 0, 1, 0, 1, 0 });
        r.on (0, 57);
        auto b = r.run (1);
        check (r.p.tele.voices == 1 && rms (b, 0.27, 0.31, r.sr) > 0.01f && rms (b, 0.2, 0.24, r.sr) < 0.001f,
               "Rhythmic mode gates one held voice");
    }
    {
        Rig r;
        r.set ("seq_on", 1);
        r.set ("seq_mode", 3);
        lane (r, Arr::SMod, { 1, -1, 1, -1 });
        r.on (0, 57);
        r.run (0.05);
        const float a = r.p.tele.src[sSeq];
        r.run (0.125);
        check (a > 0.9f && r.p.tele.src[sSeq] < -0.9f, "Modulation mode sends control values without retriggering");
    }
    for (int in : { 1, 2, 3, 4 })
    {
        Rig r;
        r.set ("midiout", 1);
        r.set ("seq_on", 1);
        r.set ("seq_poly", (float)in);
        r.on (0, 64);
        r.on (0, 60);
        r.on (0, 67);
        r.run (0.1);
        const auto n = r.notes();
        const bool ok = in == 1 ? n.size() == 3 : n.size() == 1 && n[0] == (in == 2 ? 60 : 67);
        check (ok, "Polyphonic input: " + P::defs()[P::SeqPoly].choices[in]);
    }
    {
        Rig r;
        r.set ("midiout", 1);
        r.set ("seq_on", 1);
        r.set ("seq_poly", 0);
        lane (r, Arr::SPitch, { 0, 1, 2, 3, 4, 5, 6, 7 });
        r.on (0, 48);
        r.on (0.24, 72);
        r.run (0.62);
        std::vector<int> hi;
        for (int n : r.notes())
            if (n >= 72)
                hi.push_back (n);
        check (hi == std::vector<int> ({ 72, 73, 74 }), "Each-note input starts the pattern at step 1 for every key");
    }
    {
        Rig r;
        r.set ("midiout", 1);
        r.set ("seq_on", 1);
        r.set ("arp_on", 1);
        r.set ("seq_len", 4);
        lane (r, Arr::SOn, { 1, 1, 0, 1 });
        for (int k : { 60, 64, 67 })
            r.on (0, k);
        r.run (0.99);
        check (r.notes() == std::vector<int> ({ 60, 64, 67, 60, 64, 67 }) && r.onsets().size() == 6,
               "Arp + Seq: one note per active step, no duplicates");
    }
    { // host transport: locked position, tempo change, loop jump, stop
        Rig r;
        r.set ("midiout", 1);
        r.set ("seq_on", 1);
        r.set ("seq_trig", 2);
        lane (r, Arr::SPitch, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 });
        r.host.playing = true;
        r.host.ppq = 1.1;
        r.on (0, 36);
        r.run (0.4);
        const auto o = r.onsets();
        check (! o.empty() && std::fabs (o[0] - 0.075) < 1e-3 && r.notes()[0] == 41,
               "Host-locked start waits for the grid at the right step");
        r.host.bpm = 60;
        r.out.clear();
        r.run (1);
        const auto q = r.onsets();
        check (q.size() == 4 && std::fabs ((q[2] - q[1]) - 0.25) < 1e-3, "Follows a tempo change");
        r.host.ppq = 0;
        r.out.clear();
        r.run (0.2);
        check (! r.notes().empty() && r.notes()[0] == 36, "Follows a loop jump");
        r.host.playing = false;
        r.off (0.3, 36);
        r.run (2);
        check (r.balanced() || r.p.tele.voices == 0, "Transport stop leaves nothing hanging");
        check (r.p.tele.voices == 0, "Voices are free after stop");
    }
    {
        std::vector<double> ref;
        bool same = true;
        for (int bs : { 16, 64, 441, 2048 })
        {
            Rig r (48000, bs);
            r.set ("midiout", 1);
            r.set ("seq_on", 1);
            r.set ("seq_swing", 0.3f);
            r.on (0.01, 60);
            r.run (2);
            const auto o = r.onsets();
            if (ref.empty())
                ref = o;
            same = same && o.size() == ref.size();
            for (size_t i = 0; i < std::min (o.size(), ref.size()); ++i)
                same = same && std::fabs (o[i] - ref[i]) < 3.0 / 48000;
        }
        check (same, "Timing is independent of buffer size (16 to 2048)");
    }
    {
        Rig r;
        r.set ("midiout", 1);
        r.set ("seq_on", 1);
        r.set ("arp_on", 1);
        Rng q (9);
        for (int i = 0; i < 200; ++i)
        {
            const int n = 48 + q.below (24);
            const double t = q.uni() * 8;
            r.on (t, n);
            r.off (t + 0.05 + q.uni(), n);
        }
        for (int i = 0; i < 80; ++i)
        {
            r.set ("seq_mode", (float)q.below (5));
            r.set ("arp_on", (float)q.below (2));
            r.set ("seq_on", (float)q.below (2));
            r.set ("seq_len", (float)(1 + q.below (16)));
            r.set ("seq_pat", (float)q.below (4));
            r.run (0.1);
        }
        r.run (3);
        check (r.p.tele.voices == 0 && r.nonFinite == 0, "Switching modes while playing never leaves a voice on");
    }
}
static void testTempo()
{
    std::cout << "Tempo without a host" << std::endl;
    auto gap = [] (Rig& r)
    {
        const auto o = r.onsets();
        return o.size() > 2 ? o[o.size() - 1] - o[o.size() - 2] : 0.0;
    };
    {
        Rig r;
        r.p.setPlayHead (nullptr);
        r.set ("midiout", 1);
        r.set ("arp_on", 1);
        r.set ("tempo", 90);
        r.on (0, 60);
        r.run (2);
        check (std::fabs (gap (r) - 1.0 / 3) < 1e-3, "Internal tempo 90 BPM");
    }
    {
        Rig r;
        r.p.setPlayHead (nullptr);
        r.set ("midiout", 1);
        r.set ("arp_on", 1);
        for (int i = 0; i < 300; ++i)
            r.at (i * 60.0 / (150 * 24), Msg::midiClock());
        r.on (1, 60);
        r.run (3);
        check (std::fabs (gap (r) - 0.2) < 2e-3, "MIDI clock at 150 BPM", juce::String (gap (r), 4) + " s per 1/8");
    }
}
static void testRoutingFx()
{
    std::cout << "Routing, modulation, effects" << std::endl;
    {
        Snapshot s;
        for (int e = 0; e < 4; ++e)
            s.set (P::e (e, P::On), 1);
        s.set (P::RouteMode, 1);
        auto a = RoutingPlan::resolve (s.v.data(), 1, false);
        check (a.send[0][1] == 1 && a.send[2][3] == 1 && ! a.out[0] && a.out[3], "Serial chain 1 > 2 > 3 > 4");
        s.set (P::RouteMode, 2);
        s.set (P::send (0, 1), 0.9f);
        s.set (P::send (1, 2), 0.8f);
        s.set (P::send (2, 0), 0.5f);
        s.set (P::send (3, 1), 0.7f);
        a = RoutingPlan::resolve (s.v.data(), 2, false);
        int pos[4];
        for (int i = 0; i < 4; ++i)
            pos[a.order[i]] = i;
        check (a.rejected[2][0] && a.send[2][0] == 0 && pos[0] < pos[1] && pos[3] < pos[1] && pos[1] < pos[2],
               "Hybrid: loop is rejected, order is valid");
    }
    {
        Rig r;
        for (int e = 0; e < 4; ++e)
            r.p.setValue (P::e (e, P::On), 1);
        r.p.ensureResources();
        r.on (0, 48);
        bool ok = true;
        for (int m = 0; m < 3; ++m)
        {
            r.set ("route", (float)m);
            r.set ("send12", 1);
            r.set ("send23", 1);
            r.set ("send31", 1);
            auto b = r.run (0.5);
            ok = ok && rms (b, 0.2, 0.5, r.sr) > 0.003f;
        }
        check (ok && r.peak < 1.01f && r.nonFinite == 0, "All routing modes sound and stay bounded");
    }
    {
        Rig r;
        r.set ("lfo1_rate", 4);
        r.p.setValue (P::mat (0, P::MxSrc), sLfo1);
        r.p.setValue (P::mat (0, P::MxDst), (float)P::destForParam (P::e (0, P::Coarse)));
        r.p.setValue (P::mat (0, P::MxAmt), 0.1667f);
        r.on (0, 57);
        auto b = r.run (1);
        double lo = 1e9, hi = 0;
        for (double t = 0.1; t < 0.7; t += 0.03)
        {
            const double f = WaveImport::detectPitch (b.getReadPointer (0) + (int)(t * r.sr), 2400, r.sr);
            if (f > 0)
            {
                lo = std::min (lo, f);
                hi = std::max (hi, f);
            }
        }
        check (lo < 130 && hi > 350, "LFO to pitch through the matrix", String (lo, 0) + " to " + String (hi, 0) + " Hz");
        check (P::modDestNames().size() > 250, "Modulation destinations", String (P::modDestNames().size() - 1));
    }
    {
        bool ok = true;
        String bad;
        for (int t = 1; t < 20; ++t)
            for (float x : { 0.0f, 0.5f, 1.0f })
            {
                Rig r;
                r.set ("fx1_type", (float)t);
                r.set ("fx1_mix", 1);
                r.set ("fx1_p1", x);
                r.set ("fx1_p2", x);
                r.set ("fx1_p3", x);
                r.set ("limiter", 0);
                r.p.ensureResources();
                for (int i = 0; i < 4; ++i)
                    r.on (0.02 * i, 40 + 7 * i, 1);
                auto b = r.run (2.5);
                const float e = rms (b, 1, 2.5, r.sr);
                if (r.nonFinite || r.peak > 8 || (e < 1e-4f && ! (t == 7 || t == 5 || t == 15 || t == 14)))
                {
                    ok = false;
                    bad << P::fxNames[t] << "@" << x << " pk " << r.peak << " rms " << e << "; ";
                }
            }
        check (ok, "19 effects at min / mid / max settings: finite, bounded, audible", bad);
    }
    {
        bool ok = true;
        String bad;
        for (int m = 1; m < 9; ++m)
            for (float a : { 0.0f, 0.6f, 1.0f })
            {
                Rig r;
                r.set ("sx_mode", (float)m);
                r.set ("sx_amt", a);
                r.set ("sx_param", a);
                r.on (0, 57);
                auto b = r.run (1.5);
                const float e = rms (b, 0.5, 1.5, r.sr);
                if (r.nonFinite || r.peak > 1.01f || (e < 1e-4f && ! (m == 4 && a != 0.6f) && ! (m == 3 && a == 1.0f)))
                {
                    ok = false;
                    bad << P::spectralNames[m] << "@" << a << " " << e << "; ";
                }
            }
        check (ok, "8 spectral modes: stable FFT / IFFT", bad);
    }
    {
        Rig r;
        r.set ("sx_mode", 2);
        r.set ("sx_amt", 0);
        r.set ("sx_param", 0);
        r.set ("sx_mix", 0.5f);
        r.set ("limiter", 0);
        r.prep();
        check (r.p.getLatencySamples() == 2048, "Spectral latency is reported to the host");
        r.on (0, 69);
        auto b = r.run (1);
        Rig q;
        q.set ("limiter", 0);
        q.on (0, 69);
        auto c = q.run (1);
        float d = 0;
        for (int i = 15000; i < 40000; ++i)
            d = std::max (d, std::fabs (b.getSample (0, i) - c.getSample (0, i - 2048)));
        check (d < 0.01f, "STFT is transparent at zero effect and dry/wet are aligned", "error " + String (d, 5));
    }
    {
        Rig r;
        r.set ("sx_mode", 1);
        r.set ("sx_amt", 1);
        r.on (0, 57);
        r.off (0.6, 57);
        auto b = r.run (4);
        check (rms (b, 3, 4, r.sr) > 0.005f, "Spectral freeze sustains after the note ends");
        Rig s;
        s.set ("sx_mode", 1);
        s.set ("sx_amt", 1);
        s.set ("e1_a", 0.3f);
        s.on (0, 57);
        s.off (0.8, 57);
        auto c = s.run (3);
        check (rms (c, 2, 3, s.sr) > 0.01f, "Freeze at full amount holds a slow attack, not its silent start", String (rms (c, 2, 3, s.sr), 4));
    }
    {
        Rig r;
        r.set ("fx1_type", 16);
        r.set ("fx1_p2", 1);
        r.set ("fx1_mix", 1);
        r.on (0, 40, 1);
        r.off (1, 40);
        r.run (20);
        check (r.peak <= 1.0f && r.nonFinite == 0, "Feedback network cannot run away", "peak " + String (r.peak, 2));
    }
}
/** A reverb that is not frozen must always die away after the notes stop, whatever its settings. */
static void writeWav (const juce::File& f, const Buf& b, double sr)
{
    f.deleteFile();
    std::unique_ptr<juce::OutputStream> o (f.createOutputStream().release());
    juce::WavAudioFormat w;
    auto wr = w.createWriterFor (o, juce::AudioFormatWriterOptions {}.withSampleRate (sr).withNumChannels (b.getNumChannels()).withBitsPerSample (24));
    wr->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}
/** Features added for version 1.0. */
static void testVersion1()
{
    std::cout << "Version 1.0 features" << std::endl;
    {
        // Serial routing must reach the voice: with engine 2 at zero level, engine 1 is only heard in parallel mode.
        Rig r;
        only (r, 0);
        r.set ("e2_on", 1);
        r.set ("e2_level", 0);
        r.p.ensureResources();
        r.on (0, 57);
        auto a = r.run (0.6);
        r.set ("route", 1);
        auto b = r.run (0.6);
        const float par = rms (a, 0.2, 0.6, r.sr), ser = rms (b, 0.3, 0.6, r.sr);
        check (par > 0.01f && ser < par * 0.05f, "Serial routing is applied inside the voice", String (par, 4) + " parallel, " + String (ser, 5) + " serial");
    }
    {
        Snapshot s;
        for (int e = 0; e < 2; ++e)
            s.set (P::e (e, P::On), 1);
        s.set (P::send (0, 1), 0.9f);
        s.set (P::send (1, 0), 0.8f);
        const auto off = RoutingPlan::resolve (s.v.data(), 2, false), on = RoutingPlan::resolve (s.v.data(), 2, true);
        check (off.rejected[1][0] && off.fb[1][0] == 0 && on.fb[1][0] > 0.7f && on.send[0][1] > 0.8f, "Engine feedback keeps the loop edge as a delayed connection");
        Rig r;
        only (r, 0);
        r.set ("e2_on", 1);
        r.set ("route", 2);
        r.set ("route_fb", 1);
        r.set ("send12", 1);
        r.set ("send21", 1);
        r.set ("e2_res", 1);
        r.set ("e1_res", 1);
        r.set ("e2_drive", 1);
        r.p.ensureResources();
        for (int n : { 36, 48, 55 })
            r.on (0, n, 1);
        auto b = r.run (6);
        check (r.nonFinite == 0 && r.peak <= 1.0f && rms (b, 1, 6, r.sr) > 0.01f, "Feedback at full send and resonance stays bounded", "peak " + String (r.peak, 2));
        r.at (0, Msg::allNotesOff (1));
        r.run (3);
        check (r.p.tele.voices == 0, "Feedback voices still end after release");
    }
    {
        // LFO 1 in Note Loop mode as a square gate on the Organic level: each note starts silent for half a cycle.
        Rig r;
        r.set ("lfo1_shape", 4);
        r.set ("lfo1_mode", 1);
        r.set ("lfo1_rate", 1);
        r.set ("e1_a", 0.001f);
        r.p.setValue (P::mat (0, P::MxSrc), sLfo1);
        r.p.setValue (P::mat (0, P::MxDst), (float)P::destForParam (P::e (0, P::Level)));
        r.p.setValue (P::mat (0, P::MxAmt), -1);
        r.on (0, 57);
        r.on (0.5, 64);
        auto b = r.run (1);
        const float first = rms (b, 0.1, 0.4, r.sr), second = rms (b, 0.6, 0.9, r.sr);
        check (first < 0.002f && second > 0.01f, "Note Loop LFO runs per voice", String (first, 4) + " then " + String (second, 4));
    }
    {
        const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ews_ir");
        dir.createDirectory();
        Buf ir (2, 48000);
        Rng q (3);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 48000; ++i)
                ir.setSample (c, i, q.bi() * std::exp (-(float)i / 7000.0f));
        const auto f = dir.getChildFile ("room.wav");
        writeWav (f, ir, 48000);
        Rig r;
        r.p.importIR (f);
        r.set ("fx1_type", 19);
        r.set ("fx1_mix", 1);
        r.set ("fx1_p1", 1);
        r.set ("ir_user", 1);
        r.p.ensureResources();
        r.on (0, 60);
        r.off (0.2, 60);
        auto b = r.run (1.5);
        check (r.p.userIR.error.isEmpty() && r.nonFinite == 0 && rms (b, 0.5, 0.9, r.sr) > 1e-4f && rms (b, 1.3, 1.5, r.sr) < rms (b, 0.5, 0.9, r.sr),
               "User impulse response is loaded and convolves", String (rms (b, 0.5, 0.9, r.sr), 5));
        const auto st = r.p.saveState();
        Rig z;
        z.p.loadState (st);
        check (z.p.userIR.name == "room" && z.p.userIR.error.isEmpty(), "Impulse file restored with the state");
        dir.deleteRecursively();
    }
    {
        Rig r;
        r.set ("e1_sx_mode", 2);
        r.set ("e1_sx_amt", 0);
        r.set ("e1_sx_param", 0);
        r.set ("e4_on", 1);
        r.set ("limiter", 0);
        r.p.ensureResources();
        r.prep();
        const int one = r.p.getLatencySamples();
        r.set ("sx_mode", 2);
        r.prep();
        const int two = r.p.getLatencySamples();
        r.set ("sx_mode", 0);
        r.prep();
        check (one == 2048 && two == 4096, "Engine and global spectral latencies add up", String (one) + " / " + String (two));
        r.on (0, 57);
        auto b = r.run (1);
        Rig q;
        q.set ("e4_on", 1);
        q.set ("limiter", 0);
        q.p.ensureResources();
        q.on (0, 57);
        auto c = q.run (1);
        float d = 0;
        for (int i = 15000; i < 40000; ++i)
            d = std::max (d, std::fabs (b.getSample (0, i) - c.getSample (0, i - 2048)));
        check (d < 0.01f, "Engine spectral bus stays aligned with the other engines", "error " + String (d, 5));
    }
    {
        Rig r;
        r.p.setValue (P::mat (0, P::MxSrc), sLfo1);
        r.p.setValue (P::mat (0, P::MxDst), (float)P::destForParam (P::e (0, P::Cut)));
        auto st = r.p.saveState();
        st.getChildWithName ("Params").setProperty ("m1_dst", 3, nullptr); // as if saved by a version with other numbering
        Rig z;
        z.p.loadState (st);
        check ((int)z.p.value (P::mat (0, P::MxDst)) == P::destForParam (P::e (0, P::Cut)), "Modulation destinations survive renumbering");
    }
    {
        String bad;
        for (auto& f : PresetManager::factory())
        {
            juce::StringArray u;
            PresetManager::parse (f.body, &u);
            if (! u.isEmpty())
                bad << f.name << ": " << u.joinIntoString (" ") << "; ";
        }
        check (bad.isEmpty() && PresetManager::factory().size() >= 200, "Factory library: " + String ((int)PresetManager::factory().size()) + " presets, every token known", bad);
    }
}
static void testDecay()
{
    std::cout << "Reverb decay" << std::endl;
    for (float decay : { 0.5f, 0.8f, 1.0f })
        for (float shimmer : { 0.0f, 0.3f, 0.6f, 1.0f })
        {
            Rig r;
            r.set ("limiter", 0);
            r.set ("fx1_type", 14);
            r.set ("fx1_mix", 1);
            r.set ("fx1_p1", decay);
            r.set ("fx1_p2", shimmer);
            r.set ("fx1_p3", 0);
            for (int n : { 60, 64, 67 })
            {
                r.on (0, n);
                r.off (2, n);
            }
            auto b = r.run (32);
            const float a = rms (b, 2, 6, r.sr), z = rms (b, 26, 30, r.sr);
            check (z < a * 0.7f && r.nonFinite == 0, "Shimmer decay " + String (decay, 1) + ", amount " + String (shimmer, 1),
                   String (juce::Decibels::gainToDecibels (a), 1) + " dB, 24 s later " + String (juce::Decibels::gainToDecibels (z), 1) + " dB");
        }
}
static void testState()
{
    std::cout << "State, scenes, presets, generator" << std::endl;
    {
        Rig r;
        Rng q (3);
        for (int i = 0; i < P::kNum; ++i)
        {
            const auto& d = P::defs()[(size_t)i];
            r.p.setValue (i, d.real (q.uni()));
        }
        for (int i = 0; i < Arr::kSize; ++i)
            r.p.arrays.set (i, q.bi() * 3);
        r.p.storeScene (2);
        juce::MemoryBlock m;
        r.p.getStateInformation (m);
        const auto a = r.p.capture();
        Rig z;
        z.p.setStateInformation (m.getData(), (int)m.getSize());
        const auto b = z.p.capture();
        float d = 0;
        for (int i = 0; i < P::kNum; ++i)
            d = std::max (d, std::fabs (P::defs()[(size_t)i].norm (a[i]) - P::defs()[(size_t)i].norm (b[i])));
        check (d < 1e-4f && a.a == b.a && z.p.scenes[2].filled && ! z.p.scenes[1].filled,
               "State round trip: " + String ((int)P::kNum) + " parameters, patterns, scenes", "max diff " + String (d, 6));
        juce::MemoryBlock junk ("garbage", 7);
        z.p.setStateInformation (junk.getData(), 7);
        check (true, "Corrupt state is ignored");
        r.run (0.3);
        check (r.nonFinite == 0, "Fully randomised patch stays finite");
    }
    {
        Rig r;
        r.set ("e1_cut", 200);
        r.p.storeScene (0);
        r.set ("e1_cut", 15000);
        r.set ("osc1_table", 1);
        r.p.storeScene (1);
        r.p.ensureResources();
        r.set ("morph_on", 1);
        r.set ("morph_smooth", 0.02f);
        r.on (0, 45);
        r.set ("morph_x", 0);
        auto a = r.run (0.6);
        const float c0 = r.p.tele.live[P::e (0, P::Cut)];
        r.set ("morph_x", 0.4f);
        r.run (0.5);
        const float c1 = r.p.tele.live[P::e (0, P::Cut)];
        r.set ("morph_x", 1);
        r.run (0.5);
        const float c2 = r.p.tele.live[P::e (0, P::Cut)];
        check (std::fabs (c0 - 200) < 5 && c1 > 400 && c1 < 9000 && c2 > 14000 && r.p.tele.live[P::T1] > 0.5f,
               "XY morph interpolates and switches tables",
               String (c0, 0) + " / " + String (c1, 0) + " / " + String (c2, 0) + " Hz");
    }
    {
        String bad;
        int n = 0;
        for (int i = 0; i < (int)PresetManager::factory().size(); ++i)
        {
            Rig r;
            r.p.presets->load (r.p.presets->all()[(size_t)i]);
            r.p.ensureResources();
            r.run (0.05);
            for (int k : { 48, 55, 60 })
                r.on (0, k, 0.9f);
            auto b = r.run (3);
            const float e = rms (b, 0, 3, r.sr);
            ++n;
            if (e < 0.004f || r.peak > 1.0f || r.nonFinite)
                bad << PresetManager::factory()[(size_t)i].name << " rms " << e << "; ";
        }
        check (bad.isEmpty(), String (n) + " factory presets are audible and never clip", bad);
    }
    {
        Rig r;
        String err;
        const auto before = r.p.presets->all().size();
        r.set ("e1_cut", 777);
        check (r.p.presets->save ("EWS unit test", "Bass", "t", err), "Save user preset", err);
        check (r.p.presets->all().size() == before + 1, "User preset listed");
        r.set ("e1_cut", 5000);
        for (auto& i : r.p.presets->all())
            if (i.name == "EWS unit test")
            {
                auto c = i;
                r.p.presets->load (c);
                c.file.deleteFile();
                break;
            }
        check (std::fabs (r.p.value (P::e (0, P::Cut)) - 777) < 1, "User preset restored");
    }
    {
        Snapshot src = PresetManager::factorySnapshot (1);
        const auto tab = Wavetable::factory (0);
        bool ok = true, det = true, vary = true;
        for (int m = 0; m < 6; ++m)
        {
            Generator::Settings g;
            g.module = m;
            g.seed = 42;
            auto a = Generator::generate (src, &tab, g, 3), b = Generator::generate (src, &tab, g, 3);
            ok = ok && a.size() == 3;
            det = det && a[1].snap.v == b[1].snap.v && a[1].snap.a == b[1].snap.a &&
                  (a[1].table == nullptr || *a[1].table == *b[1].table);
            vary = vary && (a[0].snap.v != a[1].snap.v || a[0].snap.a != a[1].snap.a ||
                            (a[0].table != nullptr && *a[0].table != *a[1].table));
        }
        check (ok && det && vary, "Generator: same seed gives the same result, variations differ");
    }
    {
        String bad;
        for (int c = 0; c < 12; ++c)
        {
            Generator::Settings g;
            g.module = Generator::cinematic;
            g.category = c;
            g.seed = 5;
            auto v = Generator::generate (Snapshot(), nullptr, g, 1);
            Rig r;
            r.p.applySnapshot (v[0].snap);
            r.p.ensureResources();
            r.run (0.05);
            r.on (0, 48, 1);
            auto b = r.run (4);
            if (rms (b, 0, 4, r.sr) < 0.003f || r.peak > 1 || r.nonFinite)
                bad << Generator::cinematicNames[c] << " " << rms (b, 0, 4, r.sr) << "; ";
        }
        check (bad.isEmpty(), "12 cinematic categories render", bad);
    }
}
static void testRealtime()
{
    std::cout << "Real-time behaviour" << std::endl;
#if defined(EWS_ALLOC_GUARD)
    {
        Rig r;
        for (int e = 0; e < 4; ++e)
        {
            r.p.setValue (P::e (e, P::On), 1);
            r.p.setValue (P::efx (e, 0, P::FxType), (float)(1 + e * 4));
        }
        for (int i = 0; i < 8; ++i)
            r.p.setValue (P::gfx (i, P::FxType), (float)(12 + i));
        r.set ("sx_mode", 2);
        r.set ("arp_on", 1);
        r.set ("midiout", 0);
        r.p.ensureResources();
        gAllocs = 0;
        for (int i = 0; i < 12; ++i)
        {
            r.on (i * 0.1, 40 + i * 3);
            r.off (i * 0.1 + 0.6, 40 + i * 3);
        }
        r.run (0.5);
        for (int i = 0; i < 20; ++i)
        {
            r.set ("mu_algo", (float)(i % 10));
            r.set ("osc1_table", (float)(i % 3));
            r.set ("fx2_type", (float)i);
            r.set ("e1_ftype", (float)(i % 9));
            r.set ("morph_on", (float)(i & 1));
            r.p.ensureResources();
            r.run (0.05);
        }
        check (gAllocs == 0, "No heap allocation or free inside processBlock", String (gAllocs.load()) + " calls");
    }
#endif
    {
        bool ok = true;
        for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
        {
            Rig r (sr, 333);
            r.on (0, 57);
            auto b = r.run (0.6);
            ok = ok && std::fabs (pitchOf (b, 0.2, sr) / 220 - 1) < 0.01 && r.nonFinite == 0;
            r.sr = 48000;
            r.block = 64;
            r.prep();
            r.now = 0;
            r.script.clear();
            r.on (0, 57);
            b = r.run (0.6);
            ok = ok && std::fabs (pitchOf (b, 0.2, 48000) / 220 - 1) < 0.01;
        }
        check (ok, "Sample rates 44.1 to 192 kHz and live rate change");
    }
    for (int q = 0; q < 3; ++q)
    {
        Rig r (48000, 256);
        r.set ("quality", (float)q);
        r.set ("poly", 3);
        for (int e = 0; e < 4; ++e)
            r.p.setValue (P::e (e, P::On), 1);
        r.p.ensureResources();
        for (int i = 0; i < 24; ++i)
            r.on (0, 36 + i * 2);
        r.run (0.5);
        const auto t = std::chrono::steady_clock::now();
        r.run (4);
        const double s = std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count();
        check (r.p.tele.voices == 24, "CPU, 24 voices x 4 engines, " + P::defs()[P::Quality].choices[q],
               String (s / 4 * 100, 1) + " % of one core of this machine");
    }
    {
        Rig r (48000, 256);
        r.on (0, 60);
        r.on (0, 64);
        r.on (0, 67);
        r.on (0, 71);
        r.run (0.3);
        const auto t = std::chrono::steady_clock::now();
        r.run (4);
        const double s = std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count();
        check (true, "CPU, Init patch, 4 notes", String (s / 4 * 100, 1) + " %");
    }
}
static void testLong()
{
    std::cout << "Long run" << std::endl;
    Rig r (48000, 512);
    Rng q (77);
    const int n = (int)PresetManager::factory().size();
    for (int k = 0; k < 120; ++k)
    {
        r.p.presets->load (r.p.presets->all()[(size_t)(k % n)]);
        r.p.ensureResources();
        r.script.clear();
        for (int i = 0; i < 8; ++i)
        {
            const int nn = 36 + q.below (48);
            const double t = q.uni() * 3;
            r.on (t, nn, 0.3f + 0.7f * q.uni());
            r.off (t + q.uni() * 1.5, nn);
        }
        r.run (5);
    }
    r.p.presets->load (r.p.presets->all()[0]);
    r.script.clear();
    r.run (3);
    check (r.nonFinite == 0 && r.peak <= 1.0f && r.p.tele.voices == 0, "10 minutes of audio across all presets",
           "peak " + String (r.peak, 2));
}
static void testHosted (const String& path)
{
    std::cout << "Hosted VST3" << std::endl;
    juce::VST3PluginFormat f;
    juce::OwnedArray<juce::PluginDescription> d;
    f.findAllTypesForFile (d, path);
    check (d.size() == 1, "VST3 module loads and is listed", d.size() > 0 ? d[0]->name + " / " + d[0]->category : path);
    if (d.isEmpty())
        return;
    String err;
    auto i = f.createInstanceFromDescription (*d[0], 48000, 256, err);
    check (i != nullptr, "VST3 instance", err);
    if (i == nullptr)
        return;
    i->enableAllBuses();
    i->prepareToPlay (48000, 256);
    check (i->getParameters().size() > 500, "Parameters visible to host", String (i->getParameters().size()));
    Buf b (std::max (2, i->getTotalNumOutputChannels()), 256);
    juce::MidiBuffer m;
    m.addEvent (Msg::noteOn (1, 60, 0.8f), 0);
    float pk = 0;
    for (int k = 0; k < 200; ++k)
    {
        i->processBlock (b, m);
        m.clear();
        pk = std::max (pk, b.getMagnitude (0, 256));
    }
    check (pk > 0.02f && pk <= 1, "Hosted instance plays a note", "peak " + String (pk, 2));
    juce::MemoryBlock s;
    i->getStateInformation (s);
    check (s.getSize() > 100, "Hosted state saved");
    i->setStateInformation (s.getData(), (int)s.getSize());
    std::unique_ptr<juce::AudioProcessorEditor> ed (i->createEditorIfNeeded());
    check (ed != nullptr && ed->getWidth() > 500, "Hosted editor opens");
    ed.reset();
    i->releaseResources();
}
void ewsShowPage (juce::AudioProcessorEditor&, int page);
/** Plays a note, opens the real editor and saves a picture of every page. */
static void screenshots (const juce::File& dir, float scale)
{
    dir.createDirectory();
    Rig r (48000, 512);
    r.p.presets->load (r.p.presets->all()[2]);
    r.p.ensureResources();
    for (int e = 1; e < 4; ++e)
        r.p.setValue (P::e (e, P::On), 1);
    r.set ("sp_stretch", 0.12f);
    r.set ("mu_int", 0.55f);
    r.set ("tx_posr", 0.7f);
    r.set ("tx_dens", 60);
    r.set ("route", 2);
    r.set ("send12", 0.8f);
    r.set ("send34", 0.5f);
    r.set ("send14", 0.3f);
    r.p.ensureResources();
    r.p.storeScene (0);
    r.p.storeScene (1);
    r.p.storeScene (3);
    r.set ("morph_x", 0.62f);
    r.set ("morph_y", 0.4f);
    r.on (0, 48);
    r.run (0.62);
    std::unique_ptr<juce::AudioProcessorEditor> ed (r.p.createEditorAndMakeActive());
    ed->setSize ((int)(1200 * scale), (int)(800 * scale));
    {
        Generator::Settings g;
        r.p.pending = Generator::generate (r.p.capture(), nullptr, g);
        ++r.p.variationStamp;
    }
    for (int i = 0; i < 11; ++i)
    {
        ewsShowPage (*ed, i);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (60);
        ewsShowPage (*ed, i);
        const auto im = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::PNGImageFormat f;
        auto file = dir.getChildFile ("page" + String (i).paddedLeft ('0', 2) + ".png");
        file.deleteFile();
        if (auto o = file.createOutputStream())
            f.writeImageToStream (im, *o);
    }
    r.p.editorBeingDeleted (ed.get());
}
/** Operates every control on every page: buttons, toggles, knobs, lanes, envelopes, displays. Dialogs that need a file are
 * skipped. */
static void testGui()
{
    std::cout << "Interface" << std::endl;
    Rig r (48000, 512);
    r.set ("route", 2);
    r.p.ensureResources();
    std::unique_ptr<juce::AudioProcessorEditor> ed (r.p.createEditorAndMakeActive());
    int used = 0, moved = 0, dead = 0;
    juce::String deadNames;
    const juce::StringArray skip { "Cycles",
                                   "Windows",
                                   "Spectral",
                                   "Export WAV",
                                   "Missing file: relink",
                                   "Import WAV / AIFF",
                                   "Relink missing file",
                                   "Save pattern",
                                   "Load pattern",
                                   "Wavetable file",
                                   "Render C3, 6 s + tail to WAV", "Load impulse", "...",
                                   "Import",
                                   "Export",
                                   "User preset",
                                   "Save",
                                   "Close",
                                   "100 %" };
    Rng q (12);
    auto fingerprint = [&]
    {
        double h = 0;
        for (int i = 0; i < P::kNum; ++i)
            h += r.p.value (i) * (1 + i * 0.7131);
        for (int i = 0; i < Arr::kSize; ++i)
            h += r.p.arrays.get (i) * (1 + i * 0.317);
        return h;
    };
    std::function<void (juce::Component&)> walk = [&] (juce::Component& c)
    {
        for (auto* k : juce::Array<juce::Component*> (c.getChildren()))
            if (k->isVisible() && c.getChildren().contains (k))
                walk (*k);
        const int w = c.getWidth(), h = c.getHeight();
        if (w < 4 || h < 4 || dynamic_cast<juce::ScrollBar*> (&c) != nullptr)
            return;
        if (auto* b = dynamic_cast<juce::Button*> (&c))
        {
            if (skip.contains (b->getButtonText()))
                return;
            const auto before = fingerprint();
            const bool toggle = dynamic_cast<juce::TextButton*> (b) == nullptr && b->getRadioGroupId() == 0;
            b->triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (3);
            ++used;
            if (toggle && before == fingerprint())
            {
                ++dead;
                deadNames << b->getButtonText() << ", ";
            }
            return;
        }
        if (auto* s = dynamic_cast<juce::Slider*> (&c))
        {
            const auto before = fingerprint();
            const double v = s->getValue();
            s->setValue (v > (s->getMinimum() + s->getMaximum()) * 0.5 ? s->getMinimum() : s->getMaximum(),
                         juce::sendNotificationSync);
            ++used;
            if (before == fingerprint() && s->getProperties().contains ("bipolar"))
            {
                ++dead;
                deadNames << s->getTitle() << ", ";
            }
            s->setValue (v, juce::sendNotificationSync);
            return;
        }
        if (c.getTitle().isEmpty() || dynamic_cast<juce::TextEditor*> (&c) != nullptr ||
            dynamic_cast<juce::ComboBox*> (&c) != nullptr || dynamic_cast<juce::ListBox*> (&c) != nullptr ||
            dynamic_cast<Ui::Menu*> (&c) != nullptr)
            return;
        const auto src = juce::Desktop::getInstance().getMainMouseSource();
        const auto t = juce::Time::getCurrentTime();
        juce::Point<float> a (w * 0.2f, h * 0.3f);
        auto ev = [&] (juce::Point<float> x, bool drag)
        {
            return juce::MouseEvent (src, x, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, &c, &c, t, a, t, 1, drag);
        };
        const auto before = fingerprint();
        c.mouseDown (ev (a, false));
        for (int i = 1; i < 12; ++i)
            c.mouseDrag (ev ({ w * (0.2f + 0.055f * i), h * (0.1f + 0.8f * q.uni()) }, true));
        c.mouseUp (ev ({ w * 0.8f, h * 0.7f }, true));
        ++moved;
        if (before == fingerprint() && ! c.getTitle().contains ("display") && c.getTitle() != "Routing editor")
        {
            ++dead;
            deadNames << c.getTitle() << ", ";
        }
    };
    for (int i = 0; i < 10; ++i)
    {
        ewsShowPage (*ed, i);
        auto* root = ed->getChildComponent (0);
        for (auto* k : juce::Array<juce::Component*> (root->getChildren()))
            if (k->isVisible() && k->getHeight() == 690)
                walk (*k);
        r.on (0, 48 + i);
        r.off (0.1, 48 + i);
        r.run (0.2);
        juce::PopupMenu::dismissAllActiveMenus();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        ewsShowPage (*ed, i);
    }
    r.p.waitForJobs (30000);
    check (used > 250 && moved > 25 && r.nonFinite == 0, "All pages operated while audio runs",
           juce::String (used) + " buttons and knobs, " + juce::String (moved) + " drawing areas");
    check (dead == 0, "No dead controls", deadNames);
    r.p.editorBeingDeleted (ed.get());
    ed.reset();
    r.at (0, Msg::allNotesOff (1));
    r.set ("arp_latch", 0);
    r.set ("seq_latch", 0);
    r.run (0.1);
    {
        Rig z;
        bool ok = true;
        for (float s : { 0.5f, 1.0f, 1.5f })
        {
            std::unique_ptr<juce::AudioProcessorEditor> e2 (z.p.createEditorAndMakeActive());
            e2->setSize ((int)(1200 * s), (int)(800 * s));
            ok = ok && e2->createComponentSnapshot (e2->getLocalBounds()).isValid();
            z.p.editorBeingDeleted (e2.get());
        }
        check (ok, "Interface scales from 50 to 150 %");
    }
}
int renderDemo (int index, const juce::File& dir);
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc == 2 && juce::String (argv[1]) == "count")
    {
        std::cout << "parameters " << (int)P::kNum << ", array cells " << (int)Arr::kSize << ", destinations "
                  << P::modDestNames().size() - 1 << std::endl;
        return 0;
    }
    juce::StringArray a (argv + 1, argc - 1);
    auto want = [&] (const char* n)
    {
        return a.isEmpty() || a.contains (n);
    };
    EwsProcessor::userDirOverride = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ews_test_user");
    struct Clean
    {
        ~Clean() { EwsProcessor::userDirOverride.deleteRecursively(); }
    } clean;
    if (a.size() == 3 && a[0] == "demo")
        return renderDemo (a[1].getIntValue(), juce::File (a[2]));
    if (a.size() > 1 && a[0] == "render")
    {
        for (auto& f : PresetManager::factory())
        {
            static int i = 0;
            const int k = i++;
            if (! a.contains (String (k)))
                continue;
            auto own = std::make_unique<EwsProcessor>();
            auto& p = *own;
            p.presets->load (p.presets->all()[(size_t)k]);
            p.ensureResources();
            Buf b;
            EwsProcessor::renderAudio (p, 48, 6, 3, b);
            juce::File o (
                juce::File::getCurrentWorkingDirectory().getChildFile (juce::File::createLegalFileName (f.name) + ".wav"));
            o.deleteFile();
            std::unique_ptr<juce::OutputStream> s (o.createOutputStream().release());
            juce::WavAudioFormat w;
            if (auto wr = w.createWriterFor (
                    s, juce::AudioFormatWriterOptions {}.withSampleRate (48000).withNumChannels (2).withBitsPerSample (24)))
                wr->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
        return 0;
    }
    if (a.size() > 1 && a[0] == "shots")
    {
        screenshots (juce::File (a[1]), a.size() > 2 ? a[2].getFloatValue() : 1.0f);
        return 0;
    }
    if (a.size() == 2 && a[0] == "vst3")
    {
        testHosted (a[1]);
    }
    else
    {
        if (want ("engines"))
            testEngines();
        if (want ("wavetable"))
            testWavetable();
        if (want ("voices"))
            testVoices();
        if (want ("arp"))
            testArp();
        if (want ("seq"))
            testSeq();
        if (want ("tempo"))
            testTempo();
        if (want ("decay"))
            testDecay();
        if (want ("v1"))
            testVersion1();
        if (want ("fx"))
            testRoutingFx();
        if (want ("state"))
            testState();
        if (want ("gui"))
            testGui();
        if (want ("rt"))
            testRealtime();
        if (want ("long"))
            testLong();
    }
    std::cout << std::endl << passed << " passed, " << failed << " failed" << std::endl;
    return failed == 0 ? 0 : 1;
}
