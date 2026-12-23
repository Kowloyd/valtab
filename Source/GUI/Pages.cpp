#include "Pages.h"
using namespace juce;
namespace Ui
{
const StringArray pageNames { "MAIN",   "WAVETABLE", "SPECTRAL",    "GRANULAR", "MUTATION",
                              "MOTION", "SEQUENCER", "ARPEGGIATOR", "FX",       "SCENES" };
const int pagePhotos[10] = { fog, forest, signal, cashmere, ember, sea, stripes, avenue, petrol, arc };
static const int enginePhoto[4] = { forest, signal, cashmere, ember };

Page::Page (EwsProcessor& q, int ph) : p (q), photoId (ph), accent (skin (ph).accent), back (*this)
{
    addAndMakeVisible (back);
}
void Page::Back::paint (Graphics& g)
{
    for (auto& a : q.panels)
    {
        const auto r = a.r.toFloat();
        if (a.photo >= 0)
            glass (g, r, a.photo, a.dim, a.crop);
        else
            plate (g, r);
        if (a.title.isNotEmpty())
        {
            g.setFont (font (13.5f, 1));
            g.setColour (a.accent);
            g.fillRect (r.getX() + 12, r.getY() + 11, 3.0f, 11.0f);
            g.setColour (cream);
            g.drawText (a.title, r.reduced (21, 7).removeFromTop (19), Justification::centredLeft, false);
        }
    }
}
void Page::panel (const String& t, int x, int y, int w, int h, int ph, float dim, float crop)
{
    panels.push_back ({ { x, y, w, h }, t, ph, dim, crop, accent });
}
Knob& Page::knob (int pr, const String& l, int x, int y, int s, int st, Component* par)
{
    return own<Knob> ({ x, y, s + 10, s + 15 }, par, p, pr, l, accent, st);
}
Menu& Page::menu (int pr, const String& l, int x, int y, int w, Component* par)
{
    return own<Menu> ({ x, y, w, l.isEmpty() ? 23 : 38 }, par, p, pr, l, accent);
}
Toggle& Page::toggle (int pr, const String& l, int x, int y, int w, Component* par)
{
    return own<Toggle> ({ x, y, w, 22 }, par, p, pr, l, accent);
}
Action& Page::action (const String& t, int x, int y, int w, std::function<void()> f, Component* par)
{
    return own<Action> ({ x, y, w, 25 }, par, t, std::move (f), accent);
}
Label& Page::text (const String& t, int x, int y, int w, int h, float size, Colour c)
{
    auto& l = own<Label> ({ x, y, w, h }, nullptr, String(), t);
    l.setFont (font (size));
    l.setColour (Label::textColourId, c);
    l.setBorderSize ({});
    l.setMinimumHorizontalScale (h > 24 ? 1.0f : 0.85f);
    l.setInterceptsMouseClicks (false, false);
    return l;
}
void Page::chooseFile (const String& title, const String& pattern, bool save, std::function<void (File)> f,
                       const String& suggested)
{
    chooser = std::make_unique<FileChooser> (
        title, File::getSpecialLocation (File::userDocumentsDirectory).getChildFile (suggested), pattern);
    chooser->launchAsync (save ? FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles |
                                     FileBrowserComponent::warnAboutOverwriting
                               : FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                          [f] (const FileChooser& c)
                          {
                              if (const auto r = c.getResult(); r != File())
                                  f (r);
                          });
}

// ================================================================== MAIN
struct MainPage : Page
{
    explicit MainPage (EwsProcessor& q) : Page (q, fog)
    {
        const std::pair<int, const char*> mac[4][3] = {
            { { P::Pos1, "Position" }, { P::Det, "Detune" }, { P::Sub, "Sub" } },
            { { P::SpStretch, "Stretch" }, { P::SpMorph, "Morph" }, { P::SpFormA, "Formant" } },
            { { P::TxPos, "Position" }, { P::TxSize, "Size" }, { P::TxDens, "Density" } },
            { { P::MuInt, "Intensity" }, { P::MuFold, "Fold" }, { P::MuChaos, "Chaos" } }
        };
        for (int e = 0; e < 4; ++e)
        {
            const int x = e * 292, w = 280;
            accent = skin (enginePhoto[e]).accent;
            panel ({}, x, 0, w, 412, enginePhoto[e], 0, e == 3 ? 0.1f : e == 1 ? 0.62f : 0.5f);
            auto& t = own<Toggle> ({ x + 8, 7, 170, 28 }, nullptr, p, P::e (e, P::On), P::engineNames[e], accent, true);
            t.glow = [this, e]
            {
                return p.tele.engineLevel[(size_t)e].load();
            };
            lamps.push_back (&t);
            own<EngineView> ({ x + 6, 36, w - 12, 104 }, nullptr, p, e, false);
            knob (P::e (e, P::Level), "Level", x + 8, 146, 70, 2);
            for (int k = 0; k < 3; ++k)
                knob (mac[e][k].first == P::Det ? P::e (0, P::Det) : mac[e][k].first, mac[e][k].second, x + 92 + k * 61, 159, 48,
                      e == 2 ? 1 : 0);
            const int src[] = { P::T1, P::SpCount, P::TxSample, P::MuAlgo };
            if (e == 1)
                knob (P::SpCount, "Partials", x + 14, 229, 40, 0);
            else
            {
                auto& m = menu (src[e], e == 0 ? "Wavetable" : e == 2 ? "Sample" : "Algorithm", x + 12, 240, 126);
                wireNames (m, src[e]);
            }
            if (e == 1)
                knob (P::SpTilt, "Tilt", x + 76, 229, 40, 0);
            menu (P::e (e, P::FType), "Filter", x + 146, 240, 122);
            const std::pair<int, const char*> f[] = {
                { P::Cut, "Cutoff" }, { P::Res, "Reso" }, { P::FEnv, "Env" }, { P::Pan, "Pan" }
            };
            for (int k = 0; k < 4; ++k)
                knob (P::e (e, f[k].first), f[k].second, x + 12 + k * 66, 290, 44, 0);
            own<EnvView> ({ x + 12, 356, w - 24, 46 }, nullptr, p, P::e (e, P::A), accent);
        }
        accent = skin (fog).accent;
        panel ("ROUTING", 0, 422, 280, 190, fog, 0.25f, 0.6f);
        toggle (P::RouteFb, "Feedback", 92, 430, 82).setTooltip ("Connections that close a loop pass through a 32-sample delay");
        menu (P::RouteMode, "", 176, 428, 96);
        own<RoutingView> ({ 6, 454, 268, 152 }, nullptr, p);
        panel ("MODULATION", 292, 422, 280, 190, sea, 0.15f, 0.75f);
        own<ModOverview> ({ 300, 450, 264, 156 }, nullptr, p);
        panel ("VOICE", 584, 422, 280, 190, avenue, 0.22f, 0.5f);
        menu (P::VMode, "Mode", 596, 448, 82);
        menu (P::Priority, "Priority", 684, 448, 72);
        menu (P::Polyphony, "Voices", 762, 448, 90);
        knob (P::Glide, "Glide", 594, 500, 46);
        knob (P::Bend, "Bend", 654, 500, 46);
        knob (P::Tempo, "Tempo", 714, 500, 46, 1);
        toggle (P::MpeOn, "MPE", 778, 500, 64);
        toggle (P::MidiOut, "MIDI out", 778, 526, 84);
        toggle (P::ArpOn, "Arpeggiator", 594, 580, 110);
        toggle (P::SeqOn, "Sequencer", 722, 580, 110);
        panel ("MASTER", 876, 422, 280, 190, arc, 0, 0.3f);
        own<Meter> ({ 1084, 432, 62, 172 }, nullptr, p);
        knob (P::Master, "Volume", 882, 446, 70, 2);
        knob (P::Width, "Width", 966, 456, 46, 1);
        knob (P::MSat, "Saturate", 1024, 456, 46, 1);
        knob (P::MLow, "Low", 884, 540, 40);
        knob (P::MMid, "Mid", 932, 540, 40);
        knob (P::MHigh, "High", 980, 540, 40);
        knob (P::MComp, "Comp", 1028, 540, 40);
        toggle (P::Limiter, "Limiter", 966, 520, 80);
        auto& k =
            own<MidiKeyboardComponent> ({ 0, 620, 1156, 68 }, nullptr, p.keyboard, MidiKeyboardComponent::horizontalKeyboard);
        k.setAvailableRange (24, 108);
        k.setKeyWidth (1156.0f / 50.0f);
        k.setScrollButtonsVisible (false);
        k.setColour (MidiKeyboardComponent::whiteNoteColourId, Colour (0xffe9e1d2));
        k.setColour (MidiKeyboardComponent::blackNoteColourId, Colour (0xff1a1c1e));
        k.setColour (MidiKeyboardComponent::keySeparatorLineColourId, Colour (0xff6c6558));
        k.setColour (MidiKeyboardComponent::keyDownOverlayColourId, skin (ember).accent.withAlpha (0.75f));
        k.setColour (MidiKeyboardComponent::mouseOverKeyOverlayColourId, skin (ember).accent.withAlpha (0.25f));
        k.setColour (MidiKeyboardComponent::textLabelColourId, Colour (0xff4c463b));
        k.setColour (MidiKeyboardComponent::shadowColourId, Colours::black.withAlpha (0.4f));
    }
    void wireNames (Menu& m, int pr)
    {
        m.nameFor = [this, pr] (int i)
        {
            return assetName (p, pr, i);
        };
    }
    static String assetName (EwsProcessor& p, int pr, int i)
    {
        if (pr == P::T1 || pr == P::T2)
            return i >= 14 && p.userTable[i - 14].name.isNotEmpty() ? "U" + String (i - 13) + " " + p.userTable[i - 14].name
                                                                    : P::tableNames[i];
        if (pr == P::TxSample)
            return i >= 6 && p.userSample[i - 6].name.isNotEmpty() ? "U" + String (i - 5) + " " + p.userSample[i - 6].name
                                                                   : P::sampleNames[i];
        return P::defs()[(size_t)pr].choices[i];
    }
    void tick() override
    {
        Page::tick();
        for (auto* l : lamps)
            if (l->getToggleState())
                l->repaint();
    }
    struct ModOverview : Component, Ticking
    {
        explicit ModOverview (EwsProcessor& q) : p (q) {}
        EwsProcessor& p;
        void tick() override { repaint(); }
        void paint (Graphics& g) override
        {
            int row = 0;
            const int h = 22;
            for (int m = 0; m < 32 && row < 7; ++m)
            {
                const int s = (int)p.value (P::mat (m, P::MxSrc)), d = (int)p.value (P::mat (m, P::MxDst));
                if (s == 0 || d == 0 || p.value (P::mat (m, P::MxOn)) < 0.5f)
                    continue;
                const float y = (float)(row++ * h),
                            v = ModEngine::curve ((int)p.value (P::mat (m, P::MxCurve)), p.tele.src[(size_t)s]) *
                                p.value (P::mat (m, P::MxAmt));
                g.setFont (font (13));
                g.setColour (skin (sea).accent.interpolatedWith (Colours::white, 0.35f));
                g.drawText (P::sourceNames[s], Rectangle<float> (4, y, 84, (float)h).toNearestInt(), Justification::centredLeft,
                            true);
                g.setColour (cream);
                g.drawText (P::modDestNames()[d], Rectangle<float> (92, y, 112, (float)h).toNearestInt(),
                            Justification::centredLeft, true);
                const Rectangle<float> b (208, y + 8, 50, 5);
                g.setColour (ink);
                g.fillRect (b);
                g.setColour (skin (sea).accent);
                const float x = jlimit (-1.0f, 1.0f, v * 1.5f) * 25;
                g.fillRect (Rectangle<float> (b.getCentreX() + jmin (0.0f, x), b.getY(), jmax (1.0f, std::fabs (x)), 5));
            }
            if (row == 0)
            {
                g.setColour (cream.withAlpha (0.85f));
                g.setFont (font (13.5f));
                g.drawFittedText ("Right-click any knob and choose \"Modulate with\"", getLocalBounds().reduced (24),
                                  Justification::centred, 2);
            }
        }
    };
    std::vector<Toggle*> lamps;
};

// ================================================================== engine pages
struct EnginePage : Page, FileDragAndDropTarget
{
    const int eng;
    EngineView* view = nullptr;
    int slot = 0;
    std::vector<TextButton*> slots;
    EnginePage (EwsProcessor& q, int e) : Page (q, enginePhoto[e]), eng (e)
    {
        if (e == 0)
            wavetable();
        if (e == 1)
            spectral();
        if (e == 2)
            granular();
        if (e == 3)
            mutation();
        common();
    }
    void common()
    {
        const int y = 500, e = eng;
        auto E = [e] (int k)
        {
            return P::e (e, k);
        };
        panel ("FILTER", 0, y, 318, 190);
        menu (E (P::FType), "", 92, y + 6, 150);
        const std::pair<int, const char*> f[] = {
            { P::Cut, "Cutoff" }, { P::Res, "Resonance" }, { P::Drive, "Drive" }, { P::KTrk, "Key track" }, { P::FEnv, "Env amt" }
        };
        knob (E (P::Cut), "Cutoff", 8, y + 46, 84, 1);
        for (int k = 1; k < 5; ++k)
            knob (E (f[k].first), f[k].second, 116 + ((k - 1) % 2) * 92, y + 38 + ((k - 1) / 2) * 72, 50);
        auto env = [&] (const String& t, int x, int first)
        {
            panel (t, x, y, 280, 190);
            own<EnvView> ({ x + 12, y + 32, 256, 76 }, nullptr, p, E (first), accent);
            const char* n[] = { "Attack", "Decay", "Sustain", "Release" };
            for (int k = 0; k < 4; ++k)
                knob (E (first + k), n[k], x + 13 + k * 66, y + 118, 46);
        };
        env ("AMP ENVELOPE", 326, P::A);
        env ("FILTER ENVELOPE", 614, P::FA);
        panel ("UNISON AND OUTPUT", 902, y, 254, 190);
        const std::pair<int, const char*> u[] = { { P::Uni, "Voices" },   { P::Det, "Detune" }, { P::Spr, "Spread" },
                                                  { P::Vel, "Velocity" }, { P::Pan, "Pan" },    { P::Level, "Level" } };
        for (int k = 0; k < 6; ++k)
            knob (E (u[k].first), u[k].second, 916 + (k % 3) * 78, y + 34 + (k / 3) * 74, 52, k == 5 ? 2 : 0);
    }
    void header (int w)
    {
        panel ({}, 0, 0, 1156, 304, photoId, eng == 2 ? 0.0f : -0.02f, eng == 3 ? 0.12f : eng == 1 ? 0.75f : 0.6f);
        view = &own<EngineView> ({ 0, 0, w, 304 }, nullptr, p, eng, true);
    }
    void slotButtons (int x, int y, int w, const std::function<void (int)>& changed)
    {
        for (int i = 0; i < 4; ++i)
        {
            auto& b = action ("U" + String (i + 1), x + i * (w / 4), y, w / 4 - 4,
                              [this, i, changed]
                              {
                                  slot = i;
                                  for (int k = 0; k < 4; ++k)
                                      slots[(size_t)k]->setToggleState (k == slot, dontSendNotification);
                                  if (changed)
                                      changed (i);
                              });
            b.setTitle ("Target user slot " + String (i + 1));
            slots.push_back (&b);
        }
        slots[0]->setToggleState (true, dontSendNotification);
    }
    bool isInterestedInFileDrag (const StringArray& f) override
    {
        return (eng == 0 || eng == 2) && f.size() > 0 && File (f[0]).hasFileExtension ("wav;aif;aiff");
    }
    void filesDropped (const StringArray& f, int, int) override { importFile (File (f[0]), WaveImport::Method::cycles); }
    void importFile (const File& f, WaveImport::Method m)
    {
        auto& q = p;
        const int s = slot, e = eng;
        q.setStatus ("Analysing " + f.getFileName());
        q.enqueue (
            [&q, s, f, m, e]
            {
                if (e == 2)
                    q.importSample (s, f);
                else
                    q.importTable (s, f, m);
            });
        p.setValue (e == 2 ? (int)P::TxSample : (int)P::T1, (float)(e == 2 ? 6 + s : 14 + s));
    }
    void wavetable()
    {
        header (906);
        const int x = 918;
        text ("Target slot", x, 14, 200);
        slotButtons (x, 34, 228, [this] (int i) { view->editSlot = i; });
        text ("Import WAV / AIFF as", x, 70, 220);
        const char* n[] = { "Cycles", "Windows", "Spectral" };
        for (int i = 0; i < 3; ++i)
            action (n[i], x, 90 + 0, 73,
                    [this, i]
                    {
                        chooseFile ("Import audio as wavetable", "*.wav;*.aif;*.aiff", false,
                                    [this, i] (File f) { importFile (f, (WaveImport::Method)i); });
                    })
                .setTopLeftPosition (x + i * 77, 90);
        action ("Export", x, 128, 74,
                [this]
                {
                    const auto* t = p.table ((int)p.value (P::T1));
                    if (t == nullptr)
                        return;
                    auto nm = File::createLegalFileName (t->name) + ".wav";
                    chooseFile (
                        "Export wavetable", "*.wav", true,
                        [this] (File f)
                        {
                            if (const auto* w = p.table ((int)p.value (P::T1)))
                                p.setStatus (WaveImport::saveWav (*w, f.withFileExtension ("wav")) ? "Exported " + f.getFileName()
                                                                                                   : "Export failed");
                        },
                        nm);
                });
        action ("Draw", x + 77, 128, 74,
                [this]
                {
                    view->editFrame = ! view->editFrame;
                    drawB->setToggleState (view->editFrame, dontSendNotification);
                    view->repaint();
                });
        drawB = dynamic_cast<TextButton*> (getChildComponent (getNumChildComponents() - 1));
        auto& sp = action ("Spread 0", x + 154, 128, 72, {});
        sp.setTooltip ("How many neighbouring frames a drawn stroke also changes");
        sp.onClick = [this, &sp]
        {
            static const int steps[] = { 0, 4, 16, 64 };
            int k = 0;
            while (k < 3 && steps[k] != view->editSpread)
                ++k;
            view->editSpread = steps[(k + 1) % 4];
            sp.setButtonText ("Spread " + String (view->editSpread));
        };
        action ("Mutate into slot", x, 160, 226, [this] { mutate(); });
        action ("Send frame to Spectral A", x, 192, 226,
                [this]
                {
                    auto& q = p;
                    const int t = (int)p.value (P::T1);
                    q.enqueue ([&q, t] { q.tableToPartials (t, false); });
                });
        action ("Missing file: relink", x, 224, 226,
                [this]
                {
                    chooseFile ("Locate wavetable", "*.wav;*.aif;*.aiff", false,
                                [this] (File f) { importFile (f, WaveImport::Method::windows); });
                });
        text ("Edits and imports are stored as WAV files in your user library.", x, 256, 226, 34, 12.5f, cream.withAlpha (0.8f));
        for (int o = 0; o < 2; ++o)
        {
            const int px = o * 400, b = o == 0 ? P::T1 : P::T2;
            panel ("OSCILLATOR " + String (o + 1), px, 312, 392, 180);
            auto& m = menu (b, "", px + 130, 318, 180);
            m.nameFor = [this, b] (int i)
            {
                return MainPage::assetName (p, b, i);
            };
            knob (b + 1, "Position", px + 10, 354, 84, 1);
            const char* l[] = { "Semitones", "Fine", "Level", "Phase" };
            for (int k = 0; k < 4; ++k)
                knob (b + 2 + k, l[k], px + 112 + k * 69, 374, 54, k == 2 ? 2 : 0);
        }
        panel ("INTERACTION", 800, 312, 356, 180);
        menu (P::FmMode, "Osc 2 into 1", 814, 342, 132);
        knob (P::FmAmt, "Amount", 958, 338, 56);
        toggle (P::Sync, "Hard sync", 1040, 352, 100);
        knob (P::Sub, "Sub", 814, 412, 50);
        knob (P::Noise, "Noise", 884, 412, 50);
        knob (P::e (0, P::Coarse), "Semitones", 958, 412, 50);
        knob (P::e (0, P::Fine), "Fine", 1030, 412, 50);
    }
    TextButton* drawB = nullptr;
    uint32_t mutSeed = 1;
    void mutate()
    {
        auto& q = p;
        const int s = slot, t = (int)p.value (P::T1);
        const uint32_t seed = ++mutSeed;
        const auto snap = p.capture();
        q.setStatus ("Generating...");
        const auto* w = q.table (t);
        if (w == nullptr)
            return;
        auto f = std::make_shared<Wavetable::Frames> (w->source);
        q.enqueue (
            [&q, s, seed, snap, f]
            {
                Generator::Settings g;
                g.module = Generator::waveMutation;
                g.seed = seed;
                g.tableSlot = s;
                auto v = Generator::generate (snap, f.get(), g, 1);
                q.setUserTable (s, *v[0].table, v[0].name, true);
                q.setStatus ("New table in User " + String (s + 1));
            });
        p.setValue (P::T1, (float)(14 + s));
    }
    int lane = 0;
    std::vector<TextButton*> tabs;
    void spectral()
    {
        panel ({}, 0, 0, 1156, 304, photoId, -0.02f, 0.72f);
        view = &own<EngineView> ({ 10, 34, 1136, 118 }, nullptr, p, eng, true);
        const char* n[] = { "Amplitude A", "Amplitude B", "Tuning", "Phase" };
        for (int i = 0; i < 4; ++i)
        {
            auto& b = action (n[i], 10 + i * 112, 6, 108,
                              [this, i]
                              {
                                  lane = i;
                                  for (int k = 0; k < 4; ++k)
                                      tabs[(size_t)k]->setToggleState (k == i, dontSendNotification);
                              });
            tabs.push_back (&b);
        }
        tabs[0]->setToggleState (true, dontSendNotification);
        auto& l =
            own<Lane> ({ 10, 160, 1136, 134 }, nullptr, p, [this] { return Arr::partialA + lane * 64; }, 64, Lane::bars, accent);
        l.setTitle ("Partial editor");
        auto fill = [this] (std::function<float (int)> f)
        {
            for (int k = 0; k < 64; ++k)
                p.arrays.set (Arr::partialA + lane * 64 + k, f (k));
        };
        const int x = 520;
        action ("Flat", x, 6, 58, [fill, this] { fill ([this] (int) { return lane < 2 ? 1.0f : 0.0f; }); });
        action ("Odd", x + 62, 6, 54, [fill] { fill ([] (int k) { return (k & 1) ? 0.0f : 1.0f; }); });
        action ("Random", x + 120, 6, 76,
                [fill, this]
                {
                    auto r = std::make_shared<Random>();
                    fill ([r, this] (int k)
                          { return lane == 2 ? (k == 0 ? 0.0f : r->nextFloat() * 0.6f - 0.3f) : r->nextFloat(); });
                });
        action ("From sample", x + 200, 6, 102,
                [this]
                {
                    auto& q = p;
                    const int s = (int)p.value (P::TxSample);
                    const bool b = lane == 1;
                    q.enqueue ([&q, s, b] { q.sampleToPartials (s, b); });
                });
        action ("From wavetable", x + 306, 6, 118,
                [this]
                {
                    auto& q = p;
                    const int t = (int)p.value (P::T1);
                    const bool b = lane == 1;
                    q.enqueue ([&q, t, b] { q.tableToPartials (t, b); });
                });
        action ("New spectrum", x + 428, 6, 108,
                [this]
                {
                    Generator::Settings g;
                    g.module = Generator::spectral;
                    g.seed = ++mutSeed;
                    g.variation = 0.6f;
                    auto v = Generator::generate (p.capture(), nullptr, g, 1);
                    for (int k = 0; k < 256; ++k)
                        p.arrays.set (k, v[0].snap.a[(size_t)k]);
                });
        action ("Clear", x + 540, 6, 86, [fill] { fill ([] (int k) { return k == 0 ? 1.0f : 0.0f; }); });
        panel ("PARTIALS", 0, 312, 380, 180);
        knob (P::SpCount, "Count", 12, 350, 76, 1);
        const std::pair<int, const char*> a[] = {
            { P::SpTilt, "Tilt" }, { P::SpOdd, "Odd / even" }, { P::SpMorph, "Morph A > B" }, { P::SpPhase, "Phase rand" }
        };
        for (int k = 0; k < 4; ++k)
            knob (a[k].first, a[k].second, 106 + k * 67, 366, 52, k == 2 ? 2 : 0);
        panel ("FREQUENCY", 388, 312, 330, 180);
        knob (P::SpStretch, "Stretch", 402, 352, 72, 1);
        knob (P::SpShift, "Shift", 494, 366, 54);
        knob (P::e (1, P::Coarse), "Semitones", 566, 366, 54);
        knob (P::e (1, P::Fine), "Fine", 638, 366, 54);
        panel ("SPECTRAL ENVELOPE AND ANIMATION", 726, 312, 430, 180);
        const std::pair<int, const char*> b[] = { { P::SpFormF, "Formant" },
                                                  { P::SpFormA, "Amount" },
                                                  { P::SpAnimR, "Anim rate" },
                                                  { P::SpAnimA, "Anim depth" },
                                                  { P::SpDist, "Distort" } };
        for (int k = 0; k < 5; ++k)
            knob (b[k].first, b[k].second, 740 + k * 82, 362, 58, k == 4 ? 1 : 0);
    }
    void granular()
    {
        header (906);
        const int x = 918;
        text ("Target slot", x, 14, 200);
        slotButtons (x, 34, 228,
                     [this] (int i)
                     {
                         if (p.sample (6 + i) != nullptr || p.userSample[i].error.isNotEmpty())
                             p.setValue (P::TxSample, (float)(6 + i));
                     });
        action ("Import WAV / AIFF", x, 72, 226,
                [this] {
                    chooseFile ("Import sample", "*.wav;*.aif;*.aiff", false,
                                [this] (File f) { importFile (f, WaveImport::Method::cycles); });
                });
        action ("Relink missing file", x, 104, 226,
                [this]
                {
                    const int i = (int)p.value (P::TxSample) - 6;
                    if (i >= 0)
                    {
                        slot = i;
                        for (int k = 0; k < 4; ++k)
                            slots[(size_t)k]->setToggleState (k == slot, dontSendNotification);
                    }
                    chooseFile ("Locate sample", "*.wav;*.aif;*.aiff", false,
                                [this] (File f) { importFile (f, WaveImport::Method::cycles); });
                });
        text ("Convert sample to", x, 140, 220);
        const char* n[] = { "Wavetable", "Spectral WT" };
        for (int i = 0; i < 2; ++i)
            action (n[i], x + i * 115, 160, 111,
                    [this, i]
                    {
                        auto& q = p;
                        const int s = (int)p.value (P::TxSample), t = slot;
                        q.setStatus ("Converting...");
                        q.enqueue (
                            [&q, s, t, i]
                            { q.sampleToTable (s, t, i == 0 ? WaveImport::Method::cycles : WaveImport::Method::spectral); });
                    });
        action ("Partials A", x, 192, 111,
                [this]
                {
                    auto& q = p;
                    const int s = (int)p.value (P::TxSample);
                    q.enqueue ([&q, s] { q.sampleToPartials (s, false); });
                });
        action ("Partials B", x + 115, 192, 111,
                [this]
                {
                    auto& q = p;
                    const int s = (int)p.value (P::TxSample);
                    q.enqueue ([&q, s] { q.sampleToPartials (s, true); });
                });
        action ("New texture settings", x, 224, 226,
                [this]
                {
                    Generator::Settings g;
                    g.module = Generator::texture;
                    g.seed = ++mutSeed;
                    auto v = Generator::generate (p.capture(), nullptr, g, 1);
                    for (int i = P::txStart; i < P::muStart; ++i)
                        if (i != P::TxStart && i != P::TxEnd)
                            p.setValue (i, v[0].snap[i]);
                });
        text ("Drag the cream line for position, the orange lines for start and end.", x, 256, 226, 34, 12.5f,
              cream.withAlpha (0.85f));
        panel ("SOURCE", 0, 312, 380, 180);
        auto& m = menu (P::TxSample, "Sample", 14, 340, 170);
        m.nameFor = [this] (int i)
        {
            return MainPage::assetName (p, P::TxSample, i);
        };
        menu (P::TxMode, "Playback", 196, 340, 170);
        const std::pair<int, const char*> a[] = {
            { P::TxPos, "Position" }, { P::TxScan, "Scan" }, { P::TxStart, "Start" }, { P::TxEnd, "End" }
        };
        for (int k = 0; k < 4; ++k)
            knob (a[k].first, a[k].second, 14 + k * 62, 400, 50, k == 0 ? 1 : 0);
        toggle (P::TxFreeze, "Freeze", 274, 406, 92);
        toggle (P::TxKey, "Key track", 274, 436, 96);
        panel ("GRAINS", 388, 312, 500, 180);
        const std::pair<int, const char*> b[] = { { P::TxSize, "Size" },      { P::TxDens, "Density" },
                                                  { P::TxPosR, "Pos rand" },  { P::TxShape, "Envelope" },
                                                  { P::TxPan, "Pan spread" }, { P::TxRev, "Reverse" } };
        for (int k = 0; k < 6; ++k)
            knob (b[k].first, b[k].second, 400 + k * 80, 356, k < 2 ? 66 : 54, k < 2 ? 1 : 0);
        panel ("PITCH", 896, 312, 260, 180);
        const std::pair<int, const char*> c[] = { { P::TxPitch, "Grain pitch" },
                                                  { P::TxPitR, "Pitch rand" },
                                                  { P::e (2, P::Coarse), "Semitones" },
                                                  { P::e (2, P::Fine), "Fine" } };
        for (int k = 0; k < 4; ++k)
            knob (c[k].first, c[k].second, 930 + (k % 2) * 104, 340 + (k / 2) * 74, 52);
    }
    void mutation()
    {
        header (906);
        const int x = 918;
        menu (P::MuAlgo, "Algorithm", x, 14, 226);
        text ("Print to wavetable slot", x, 66, 220);
        slotButtons (x, 86, 228, {});
        action ("Print waveform to slot", x, 118, 226,
                [this]
                {
                    auto& q = p;
                    const int s = slot;
                    q.enqueue ([&q, s] { q.printMutation (s); });
                });
        action ("Mutate shape", x, 150, 226,
                [this]
                {
                    Random r;
                    p.setValue (P::MuSeed, r.nextFloat() * 100);
                    for (int i : { P::MuInt, P::MuPD, P::MuWarp, P::MuFold })
                        p.setValue (i, jlimit (0.0f, 1.0f, p.value (i) + (r.nextFloat() - 0.5f) * 0.3f));
                });
        text ("A printed table sweeps intensity over 256 frames and can be played by Organic.", x, 184, 226, 34, 12.5f,
              cream.withAlpha (0.85f));
        panel ("MUTATION", 0, 312, 330, 180);
        knob (P::MuInt, "Intensity", 12, 344, 92, 2);
        knob (P::MuSeed, "Seed", 122, 362, 60, 1);
        knob (P::MuChaos, "Chaos", 190, 362, 60);
        knob (P::e (3, P::Coarse), "Semis", 258, 364, 52);
        panel ("DEFORM", 338, 312, 290, 180);
        knob (P::MuWarp, "Freq warp", 352, 358, 72);
        knob (P::MuPD, "Phase dist", 444, 358, 72);
        knob (P::MuFold, "Wavefold", 536, 358, 72);
        panel ("RING AND AMPLITUDE", 636, 312, 270, 180);
        knob (P::MuRing, "Ring", 650, 362, 62);
        knob (P::MuRatio, "Ratio", 734, 362, 62, 1);
        knob (P::MuAM, "AM", 818, 362, 62);
        panel ("DEGRADE", 914, 312, 242, 180);
        knob (P::MuBits, "Bits", 934, 358, 72);
        knob (P::MuSRR, "Sample rate", 1040, 358, 72);
    }
};

// ================================================================== MOTION
struct MotionPage : Page
{
    int li = 0, mi = 0;
    std::vector<TextButton*> lt, mt;
    OwnedArray<Component> lp, mp;
    explicit MotionPage (EwsProcessor& q) : Page (q, sea)
    {
        panel ("LFO", 0, 0, 572, 226, sea, 0.1f, 0.35f);
        for (int i = 0; i < 4; ++i)
        {
            lt.push_back (&action (String (i + 1), 60 + i * 42, 6, 38,
                                   [this, i]
                                   {
                                       li = i;
                                       sync();
                                   }));
            auto* c = new Component();
            lp.add (c);
            addChildComponent (c);
            c->setBounds (0, 0, 572, 226);
            auto pr = [i] (int k)
            {
                return P::lfo (i, k);
            };
            menu (pr (P::LShape), "Shape", 12, 38, 118, c);
            menu (pr (P::LMode), "Mode", 12, 80, 118, c);
            toggle (pr (P::LSync), "Tempo sync", 12, 128, 118, c);
            menu (pr (P::LDiv), "Division", 12, 154, 118, c);
            knob (pr (P::LRate), "Rate", 142, 38, 62, 1, c);
            knob (pr (P::LDepth), "Depth", 142, 130, 50, 0, c);
            knob (pr (P::LPhase), "Phase", 206, 130, 50, 0, c);
            auto& l =
                own<Lane> ({ 272, 38, 288, 176 }, c, p, [i] { return Arr::lfo (i, 0); }, 64, Lane::curve, skin (sea).accent);
            l.playPhase = [this, i]
            {
                return p.tele.lfoPhase[(size_t)i].load();
            };
            l.setTitle ("Drawn LFO shape");
            l.onEdit = [this, i]
            {
                p.setValue (P::lfo (i, P::LShape), 7);
            };
        }
        text ("Draw here to switch the shape to Drawn", 272, 10, 280, 18, 13, cream.withAlpha (0.85f));
        panel ("MOTION LANE", 0, 234, 572, 226, sea, 0.1f, 0.85f);
        for (int i = 0; i < 4; ++i)
        {
            mt.push_back (&action (String (i + 1), 126 + i * 42, 240, 38,
                                   [this, i]
                                   {
                                       mi = i;
                                       sync();
                                   }));
            auto* c = new Component();
            mp.add (c);
            addChildComponent (c);
            c->setBounds (0, 234, 572, 226);
            auto pr = [i] (int k)
            {
                return P::motion (i, k);
            };
            menu (pr (P::MDiv), "Length", 12, 38, 118, c);
            menu (pr (P::MMode), "Mode", 12, 80, 118, c);
            knob (pr (P::MSmooth), "Smooth", 12, 140, 50, 0, c);
            knob (pr (P::MPhase), "Phase", 74, 140, 50, 0, c);
            auto& l =
                own<Lane> ({ 146, 38, 414, 176 }, c, p, [i] { return Arr::motion (i, 0); }, 64, Lane::curve, skin (sea).accent);
            l.playPhase = [this, i]
            {
                return p.tele.motionPhase[(size_t)i].load();
            };
            motion[i] = &l;
        }
        action ("Grid 16", 480, 240, 80,
                [this]
                {
                    grid = ! grid;
                    for (auto* l : motion)
                        l->snap = grid ? 16 : 0;
                    gridB->setToggleState (grid, dontSendNotification);
                });
        gridB = dynamic_cast<TextButton*> (getChildComponent (getNumChildComponents() - 1));
        panel ("RANDOM, STEP AND CHAOS", 0, 468, 572, 222);
        for (int i = 0; i < 2; ++i)
        {
            knob (P::rnd (i, P::RRate), "Rnd " + String (i + 1) + " rate", 14 + i * 126, 502, 50);
            knob (P::rnd (i, P::RSmooth), "Smooth", 76 + i * 126, 502, 50);
        }
        knob (P::ChaosRate, "Chaos rate", 272, 502, 50, 1);
        own<Scope> ({ 350, 500, 210, 70 }, nullptr, p);
        for (int i = 0; i < 2; ++i)
        {
            const int x = 12 + i * 280;
            menu (P::step (i, P::SDiv), "", x + 66, 578, 74);
            knob (P::step (i, P::SGlide), "Glide", x + 220, 616, 44);
            text ("Step " + String (i + 1), x, 580, 60);
            own<Lane> (
                { x, 606, 214, 76 }, nullptr, p, [i] { return Arr::stp (i, 0); }, 16, Lane::bars, accent)
                .setTitle ("Step modulator " + String (i + 1));
        }
        panel ("MODULATION MATRIX", 580, 0, 576, 690);
        auto& v = own<Viewport> ({ 586, 48, 566, 636 }, nullptr);
        auto* rows = new Component();
        rows->setSize (552, 32 * 30);
        v.setViewedComponent (rows, true);
        v.setScrollBarsShown (true, false);
        const char* hd[] = { "Source", "Destination", "Amount", "Curve" };
        const int hx[] = { 630, 750, 942, 1032 };
        for (int i = 0; i < 4; ++i)
            text (hd[i], hx[i], 28, 110, 18, 13, cream.withAlpha (0.8f));
        for (int m = 0; m < 32; ++m)
        {
            const int y = m * 30;
            toggle (P::mat (m, P::MxOn), String (m + 1), 2, y + 2, 40, rows);
            menu (P::mat (m, P::MxSrc), "", 44, y + 2, 114, rows);
            menu (P::mat (m, P::MxDst), "", 164, y + 2, 184, rows);
            own<Amount> ({ 356, y + 2, 82, 23 }, rows, p, m);
            menu (P::mat (m, P::MxCurve), "", 446, y + 2, 102, rows);
        }
        sync();
    }
    void sync()
    {
        for (int i = 0; i < 4; ++i)
        {
            lp[i]->setVisible (i == li);
            mp[i]->setVisible (i == mi);
            lt[(size_t)i]->setToggleState (i == li, dontSendNotification);
            mt[(size_t)i]->setToggleState (i == mi, dontSendNotification);
        }
    }
    bool grid = false;
    TextButton* gridB = nullptr;
    Lane* motion[4] = {};
    /** Bipolar amount bar; the thin line shows the live contribution of the row. */
    struct Amount : Component, Ticking
    {
        EwsProcessor& p;
        int row;
        ParameterAttachment att;
        float v = 0, last = -9;
        Amount (EwsProcessor& q, int r)
            : p (q), row (r), att (*q.param (P::mat (r, P::MxAmt)),
                                   [this] (float x)
                                   {
                                       v = x;
                                       repaint();
                                   })
        {
            att.sendInitialUpdate();
            setTitle ("Modulation amount " + String (r + 1));
        }
        float live() const
        {
            const int s = (int)p.value (P::mat (row, P::MxSrc));
            return s == 0 || p.value (P::mat (row, P::MxDst)) < 0.5f || p.value (P::mat (row, P::MxOn)) < 0.5f
                       ? 0
                       : v * ModEngine::curve ((int)p.value (P::mat (row, P::MxCurve)), p.tele.src[(size_t)s]);
        }
        void tick() override
        {
            if (const float l = live(); std::fabs (l - last) > 0.004f)
            {
                last = l;
                repaint();
            }
        }
        void paint (Graphics& g) override
        {
            const auto r = getLocalBounds().toFloat().reduced (0.5f);
            g.setColour (ink);
            g.fillRoundedRectangle (r, 3);
            const float c = r.getCentreX(), h = r.getWidth() * 0.5f - 2;
            g.setColour (skin (sea).accent.withAlpha (0.5f));
            g.fillRect (
                Rectangle<float> (c + jmin (0.0f, v * h), r.getY() + 2, jmax (1.0f, std::fabs (v * h)), r.getHeight() - 4));
            g.setColour (skin (ember).accent);
            g.fillRect (c + jlimit (-1.0f, 1.0f, live()) * h - 1, r.getY() + 2, 2.0f, r.getHeight() - 4);
            g.setColour (cream);
            g.setFont (font (13, 1));
            g.drawText (String (roundToInt (v * 100)) + " %", getLocalBounds(), Justification::centred, false);
            g.setColour (Colours::white.withAlpha (0.13f));
            g.drawRoundedRectangle (r, 3, 1);
        }
        float v0 = 0;
        void mouseDown (const MouseEvent& e) override
        {
            if (e.mods.isPopupMenu())
            {
                showParamMenu (p, P::mat (row, P::MxAmt), this);
                return;
            }
            v0 = v;
            att.beginGesture();
        }
        void mouseDrag (const MouseEvent& e) override
        {
            if (! e.mods.isPopupMenu())
                att.setValueAsPartOfGesture (
                    jlimit (-1.0f, 1.0f, v0 + (float)(e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) / 90));
        }
        void mouseUp (const MouseEvent& e) override
        {
            if (! e.mods.isPopupMenu())
                att.endGesture();
        }
        void mouseDoubleClick (const MouseEvent&) override { att.setValueAsCompleteGesture (0); }
    };
    struct Scope : Component, Ticking
    {
        EwsProcessor& p;
        std::array<std::array<float, 100>, 3> h {};
        int w = 0;
        explicit Scope (EwsProcessor& q) : p (q) {}
        void tick() override
        {
            w = (w + 1) % 100;
            h[0][(size_t)w] = p.tele.src[sRnd1];
            h[1][(size_t)w] = p.tele.src[sRnd1 + 1];
            h[2][(size_t)w] = p.tele.src[sChaos];
            repaint();
        }
        void paint (Graphics& g) override
        {
            const auto r = getLocalBounds().toFloat();
            g.setColour (ink.withAlpha (0.6f));
            g.fillRoundedRectangle (r, 3);
            const Colour c[] = { skin (sea).accent, muted, skin (ember).accent };
            for (int k = 0; k < 3; ++k)
            {
                Path q;
                for (int i = 0; i < 100; ++i)
                {
                    const float x = r.getWidth() * (float)i / 99,
                                y = r.getCentreY() - h[(size_t)k][(size_t)((w + 1 + i) % 100)] * r.getHeight() * 0.42f;
                    if (i == 0)
                        q.startNewSubPath (x, y);
                    else
                        q.lineTo (x, y);
                }
                g.setColour (c[k]);
                g.strokePath (q, PathStrokeType (1.4f));
            }
        }
    };
};

// ================================================================== step pages
struct StepPage : Page
{
    static constexpr int gx = 92, gw = 1052;
    struct L
    {
        const char* name;
        int lane;
        Lane::Kind kind;
        int h;
    };
    template <size_t N>
    int lanes (const L (&d)[N], int y, std::function<int (int)> base, std::function<int()> head, std::function<int()> len,
               Colour alt)
    {
        for (size_t i = 0; i < N; ++i)
        {
            text (d[i].name, 14, y + d[i].h / 2 - 9, 78, 18, 13);
            const int ln = d[i].lane;
            auto& l = own<Lane> (
                { gx, y, gw, d[i].h }, nullptr, p, [base, ln] { return base (ln); }, 16, d[i].kind, i % 2 == 0 ? accent : alt);
            l.playhead = head;
            l.length = len;
            l.setTitle (d[i].name);
            y += d[i].h + 5;
        }
        return y;
    }
    using Page::Page;
};
struct SeqPage : StepPage
{
    std::array<float, Arr::kSeqLanes * 16> clip {};
    bool hasClip = false;
    explicit SeqPage (EwsProcessor& q) : StepPage (q, stripes)
    {
        panel ("16-STEP SEQUENCER", 0, 0, 1156, 522, stripes, 0, 0.5f);
        const L d[] = { { "Step", Arr::SOn, Lane::cells, 32 },           { "Pitch", Arr::SPitch, Lane::bars, 84 },
                        { "Octave", Arr::SOct, Lane::numbers, 28 },      { "Velocity", Arr::SVel, Lane::bars, 60 },
                        { "Gate", Arr::SGate, Lane::bars, 44 },          { "Chance", Arr::SProb, Lane::bars, 40 },
                        { "Ratchet", Arr::SRatchet, Lane::numbers, 24 }, { "Length", Arr::SLen, Lane::numbers, 24 },
                        { "Accent", Arr::SAccent, Lane::cells, 18 },     { "Tie", Arr::STie, Lane::cells, 18 },
                        { "Slide", Arr::SSlide, Lane::cells, 18 } };
        auto base = [this] (int l)
        {
            return Arr::seq ((int)p.value (P::SeqPat), l, 0);
        };
        auto head = [this]
        {
            return p.tele.seqStep.load();
        };
        auto len = [this]
        {
            return (int)p.value (P::SeqLen);
        };
        int y = lanes (d, 30, base, head, len, skin (stripes).second);
        const L m[] = { { "Mod", Arr::SMod, Lane::bars, 50 } };
        lanes (m, y, base, head, len, skin (stripes).second);
        panel ({}, 0, 530, 1156, 160);
        own<Toggle> ({ 8, 538, 160, 28 }, nullptr, p, P::SeqOn, "SEQUENCER", accent, true);
        menu (P::SeqMode, "Mode", 14, 572, 126);
        menu (P::SeqPoly, "Held notes", 14, 618, 126);
        menu (P::SeqTrig, "Start", 152, 572, 158);
        menu (P::SeqPat, "Pattern", 152, 618, 72);
        menu (P::SeqDir, "Direction", 232, 618, 78);
        toggle (P::SeqLatch, "Latch", 178, 541, 70);
        toggle (P::SeqSync, "Tempo sync", 324, 541, 110);
        menu (P::SeqDiv, "Division", 324, 572, 86);
        const std::pair<int, const char*> k[] = {
            { P::SeqRate, "Free rate" }, { P::SeqLen, "Steps" }, { P::SeqSwing, "Swing" }, { P::SeqHuman, "Humanize" }
        };
        for (int i = 0; i < 4; ++i)
            knob (k[i].first, k[i].second, 430 + i * 74, 574, 56, i == 1 ? 1 : 0);
        text ("With the arpeggiator also on, it picks the note and the sequencer sets the rhythm: one arp note per step.", 324,
              654, 410, 32, 12.5f, muted);
        const int x = 760;
        auto pat = [this]
        {
            return (int)p.value (P::SeqPat);
        };
        auto cell = [this] (int q2, int i)
        {
            return Arr::seq (q2, 0, 0) + i;
        };
        action ("Copy", x, 542, 90,
                [=, this]
                {
                    for (int i = 0; i < (int)clip.size(); ++i)
                        clip[(size_t)i] = p.arrays.get (cell (pat(), i));
                    hasClip = true;
                    p.setStatus ("Pattern copied");
                });
        action ("Paste", x + 96, 542, 90,
                [=, this]
                {
                    if (hasClip)
                        for (int i = 0; i < (int)clip.size(); ++i)
                            p.arrays.set (cell (pat(), i), clip[(size_t)i]);
                });
        action ("Duplicate to next", x + 192, 542, 188,
                [=, this]
                {
                    const int a = pat(), b = (a + 1) % 4;
                    for (int i = 0; i < (int)clip.size(); ++i)
                        p.arrays.set (cell (b, i), p.arrays.get (cell (a, i)));
                    p.setValue (P::SeqPat, (float)b);
                });
        action ("Randomize pitch", x, 576, 138,
                [=, this]
                {
                    static const int s[] = { 0, 0, 3, 5, 7, 10, 12, -5, 15 };
                    Random r;
                    for (int i = 0; i < 16; ++i)
                        p.arrays.set (Arr::seq (pat(), Arr::SPitch, i), (float)s[r.nextInt (9)]);
                });
        action ("Randomize rhythm", x + 144, 576, 138,
                [=, this]
                {
                    Random r;
                    for (int i = 0; i < 16; ++i)
                    {
                        p.arrays.set (Arr::seq (pat(), Arr::SOn, i), i == 0 || r.nextFloat() < 0.65f ? 1.0f : 0.0f);
                        p.arrays.set (Arr::seq (pat(), Arr::SVel, i), 0.35f + 0.65f * r.nextFloat());
                        p.arrays.set (Arr::seq (pat(), Arr::SGate, i), 0.2f + 0.7f * r.nextFloat());
                        p.arrays.set (Arr::seq (pat(), Arr::SRatchet, i),
                                      r.nextFloat() < 0.12f ? 2.0f + (float)r.nextInt (3) : 1.0f);
                    }
                });
        action ("Randomize mod", x + 288, 576, 92,
                [=, this]
                {
                    Random r;
                    for (int i = 0; i < 16; ++i)
                        p.arrays.set (Arr::seq (pat(), Arr::SMod, i), r.nextFloat() * 2 - 1);
                })
            .setButtonText ("Random mod");
        action ("Clear", x, 610, 90,
                [=, this]
                {
                    for (int i = 0; i < (int)clip.size(); ++i)
                        p.arrays.set (cell (pat(), i), Arr::defaultCell (cell (pat(), i)));
                });
        action ("Save pattern", x + 96, 610, 138,
                [=, this]
                {
                    chooseFile (
                        "Save pattern", "*.ewspattern", true,
                        [=, this] (File f)
                        {
                            p.setStatus (p.presets->savePattern (pat(), f.withFileExtension ("ewspattern"))
                                             ? "Pattern saved"
                                             : "Could not save pattern");
                        },
                        "Pattern.ewspattern");
                });
        action ("Load pattern", x + 240, 610, 140,
                [=, this]
                {
                    chooseFile ("Load pattern", "*.ewspattern", false,
                                [=, this] (File f)
                                {
                                    if (! p.presets->loadPattern (pat(), f))
                                        p.setStatus ("Not an EWS-4 pattern file");
                                });
                });
        text ("Drag to draw. Double-click a cell to reset it. Use source \"Sequencer\" in the matrix for the Mod lane.", x, 644,
              384, 34, 12.5f, muted);
    }
};
struct ArpPage : StepPage
{
    explicit ArpPage (EwsProcessor& q) : StepPage (q, avenue)
    {
        panel ("ARPEGGIATOR PATTERN", 0, 0, 1156, 450, avenue, -0.02f, 0.5f);
        const L d[] = { { "Step", Arr::AOn, Lane::cells, 34 },       { "Velocity", Arr::AVel, Lane::bars, 74 },
                        { "Gate", Arr::AGate, Lane::bars, 60 },      { "Octave", Arr::AOct, Lane::numbers, 34 },
                        { "Chance", Arr::AProb, Lane::bars, 50 },    { "Ratchet", Arr::ARatchet, Lane::numbers, 28 },
                        { "Accent", Arr::AAccent, Lane::cells, 22 }, { "Tie", Arr::ATie, Lane::cells, 22 },
                        { "Order", Arr::AIndex, Lane::numbers, 32 } };
        lanes (
            d, 32, [] (int l) { return Arr::arp (l, 0); }, [this] { return p.tele.arpStep.load(); },
            [this] { return (int)p.value (P::ArpLen); }, skin (avenue).second);
        panel ({}, 0, 458, 1156, 232);
        own<Toggle> ({ 8, 468, 170, 28 }, nullptr, p, P::ArpOn, "ARPEGGIATOR", accent, true);
        menu (P::ArpMode, "Mode", 14, 506, 150);
        menu (P::ArpDir, "Pattern direction", 14, 554, 150);
        toggle (P::ArpLatch, "Latch", 14, 604, 76);
        toggle (P::ArpRetrig, "Retrigger", 94, 604, 90);
        toggle (P::ArpSync, "Tempo sync", 194, 471, 110);
        menu (P::ArpDiv, "Division", 190, 506, 110);
        knob (P::ArpRate, "Free rate", 214, 556, 54);
        const std::pair<int, const char*> k[] = { { P::ArpOct, "Octaves" },    { P::ArpGate, "Gate" },   { P::ArpSwing, "Swing" },
                                                  { P::ArpHuman, "Humanize" }, { P::ArpVel, "Vel var" }, { P::ArpProb, "Chance" },
                                                  { P::ArpRnd, "Randomize" },  { P::ArpLen, "Steps" } };
        for (int i = 0; i < 8; ++i)
            knob (k[i].first, k[i].second, 336 + (i % 4) * 96, 478 + (i / 4) * 98, 66, i == 1 || i == 0 ? 1 : 0);
        text ("\"Order\" lane is used by the Custom mode: 0 is the lowest held key, 1 the next, and so on.", 740, 474, 400, 34,
              13, muted);
        action ("Randomize pattern", 740, 520, 180,
                [this]
                {
                    Random r;
                    for (int i = 0; i < 16; ++i)
                    {
                        p.arrays.set (Arr::arp (Arr::AOn, i), i == 0 || r.nextFloat() < 0.75f ? 1.0f : 0.0f);
                        p.arrays.set (Arr::arp (Arr::AVel, i), 0.35f + 0.65f * r.nextFloat());
                        p.arrays.set (Arr::arp (Arr::AGate, i), 0.3f + 0.7f * r.nextFloat());
                        p.arrays.set (Arr::arp (Arr::AOct, i), r.nextFloat() < 0.2f ? (float)(r.nextInt (3) - 1) : 0.0f);
                        p.arrays.set (Arr::arp (Arr::AIndex, i), (float)r.nextInt (6));
                        p.arrays.set (Arr::arp (Arr::ARatchet, i), r.nextFloat() < 0.1f ? 2.0f : 1.0f);
                    }
                });
        action ("Reset pattern", 930, 520, 140,
                [this]
                {
                    for (int i = Arr::arpSteps; i < Arr::kSize; ++i)
                        p.arrays.set (i, Arr::defaultCell (i));
                });
        toggle (P::MidiOut, "Send generated notes to MIDI out", 740, 560, 300);
        text ("Order: arpeggiator first, then sequencer. In Note and Hybrid sequencer modes the sequencer becomes the clock and "
              "this pattern is bypassed; mode and octaves still apply.",
              740, 596, 400, 52, 13, muted);
    }
};

// ================================================================== FX
struct FxPage : Page
{
    struct SlotUi
    {
        int type;
        Knob* k[3];
        Knob* mix;
    };
    std::vector<SlotUi> s;
    void relabel (size_t i)
    {
        const auto l = P::fxLabels ((int)p.value (s[i].type));
        for (int q = 0; q < 3; ++q)
        {
            s[i].k[q]->label = l[q];
            s[i].k[q]->setVisible (l[q].isNotEmpty());
            s[i].k[q]->repaint();
        }
        s[i].mix->setVisible (l[0].isNotEmpty());
    }
    void slot (int x, int y, int first, int ks, int kx, int ky, int step, const String& n)
    {
        auto& t = toggle (first + P::FxOn, n, x + 8, y + 8, 46);
        t.setTitle ("Bypass " + n);
        auto& m = menu (first + P::FxType, "", x + 56, y + 7, 186);
        auto& more = own<Action> ({ x + 246, y + 7, 26, 23 }, nullptr, "...", std::function<void()>(), accent);
        more.setTitle ("Effect presets for slot " + n);
        more.onClick = [this, first, &more] { presetMenu (first, more); };
        SlotUi u { first + P::FxType, {}, &knob (first + P::FxMix, "Mix", x + kx, y + ky, ks, 2) };
        for (int q = 0; q < 3; ++q)
            u.k[q] = &knob (first + P::Fx1 + q, "", x + kx + (q + 1) * step, y + ky, ks);
        const size_t i = s.size();
        s.push_back (u);
        relabel (i);
        m.onChange = [this, i]
        {
            if (i < s.size())
                relabel (i);
        };
    }
    OwnedArray<Component> spec;
    std::vector<TextButton*> specTabs;
    Label* irName = nullptr;
    int lastAsset = -1;
    void showSpec (int t)
    {
        for (int k = 0; k < 5; ++k)
        {
            spec[k]->setVisible (k == t);
            specTabs[(size_t)k]->setToggleState (k == t, dontSendNotification);
        }
    }
    void tick() override
    {
        Page::tick();
        if (p.assetStamp != lastAsset)
        {
            lastAsset = p.assetStamp;
            const ScopedLock l (p.assetLockRef());
            irName->setText (p.userIR.error.isNotEmpty() ? "Missing: " + p.userIR.name : p.userIR.name.isEmpty() ? "No file" : p.userIR.name,
                             dontSendNotification);
        }
        for (size_t i = 0; i < s.size(); ++i)
            if (const auto l = P::fxLabels ((int)p.value (s[i].type)); s[i].k[0]->label != l[0])
                relabel (i);
    }
    /** Starting points for a slot, plus copy, paste and user files (".ewsfx": type and four values). */
    void presetMenu (int first, Component& target)
    {
        static float clip[5] = { -1 };
        const int type = (int)p.value (first + P::FxType);
        const bool engineSlot = first < P::gfxStart;
        const auto dir = EwsProcessor::userDir().getChildFile ("FxPresets");
        auto apply = [this, first, engineSlot] (const float* v)
        {
            if (engineSlot && v[0] >= 18)
            {
                p.setStatus (P::fxNames[(int)v[0]] + " is available only in the global rack");
                return;
            }
            p.setValue (first + P::FxType, v[0]);
            for (int k = 0; k < 4; ++k)
                p.setValue (first + P::FxMix + k, v[k + 1]);
            p.setValue (first + P::FxOn, 1);
        };
        PopupMenu m;
        m.addSectionHeader (type > 0 ? P::fxNames[type] : "Empty slot");
        const std::pair<const char*, std::array<float, 4>> starts[] = { { "Subtle", { 0.2f, 0.25f, 0.3f, 0.4f } }, { "Medium", { 0.4f, 0.5f, 0.5f, 0.5f } }, { "Extreme", { 0.8f, 0.92f, 0.8f, 0.75f } } };
        for (auto& st : starts)
            m.addItem (st.first, type > 0, false, [apply, type, st] { const float v[5] = { (float)type, st.second[0], st.second[1], st.second[2], st.second[3] }; apply (v); });
        m.addSeparator();
        m.addItem ("Copy settings", type > 0, false, [this, first, type]
                   {
                       clip[0] = (float)type;
                       for (int k = 0; k < 4; ++k)
                           clip[k + 1] = p.value (first + P::FxMix + k);
                   });
        m.addItem ("Paste settings", clip[0] > 0, false, [apply] { apply (clip); });
        PopupMenu user;
        for (auto& f : dir.findChildFiles (File::findFiles, false, "*.ewsfx"))
        {
            const auto t = StringArray::fromTokens (f.loadFileAsString(), " \n", "");
            if (t.size() < 8 || t[0] != "EWS-4" || t[1] != "fx")
                continue;
            float v[5];
            for (int k = 0; k < 5; ++k)
                v[k] = jlimit (0.0f, k == 0 ? (float)(P::fxNames.size() - 1) : 1.0f, t[k + 2].getFloatValue());
            const std::array<float, 5> a { v[0], v[1], v[2], v[3], v[4] };
            user.addItem (f.getFileNameWithoutExtension(), [apply, a] { apply (a.data()); });
        }
        m.addSubMenu ("User presets", user, user.getNumItems() > 0);
        m.addItem ("Save as user preset...", type > 0, false, [this, first, type, dir]
                   {
                       dir.createDirectory();
                       chooser = std::make_unique<FileChooser> ("Save effect preset", dir.getChildFile (P::fxNames[type] + ".ewsfx"), "*.ewsfx");
                       chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting,
                                             [this, first, type] (const FileChooser& c)
                                             {
                                                 const auto f = c.getResult();
                                                 if (f == File())
                                                     return;
                                                 String t = "EWS-4 fx " + String (type);
                                                 for (int k = 0; k < 4; ++k)
                                                     t << " " << String (p.value (first + P::FxMix + k), 4);
                                                 p.setStatus (f.withFileExtension ("ewsfx").replaceWithText (t) ? "Effect preset saved" : "Could not save the preset");
                                             });
                   });
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (target));
    }
    explicit FxPage (EwsProcessor& q) : Page (q, petrol)
    {
        for (int i = 0; i < 8; ++i)
        {
            const int x = (i % 4) * 292, y = (i / 4) * 132;
            panel ({}, x, y, 280, 124, petrol, (i % 3) * 0.04f, (float)i / 7);
            slot (x, y, P::gfx (i, 0), 58, 6, 42, 67, String (i + 1));
        }
        panel ("SPECTRAL", 0, 264, 572, 108, sea, 0.1f, 0.8f);
        const char* tabNames[] = { "Output", "Org", "Spec", "Tex", "Mut" };
        for (int t = 0; t < 5; ++t)
        {
            auto* c = new Component();
            spec.add (c);
            addChildComponent (c);
            c->setBounds (0, 264, 572, 108);
            const int md = t == 0 ? (int)P::SxMode : P::esx (t - 1, P::EMode);
            menu (md, t == 0 ? "Process on the mix" : P::engineNames[t - 1].substring (0, 1) + P::engineNames[t - 1].substring (1).toLowerCase() + " bus", 14, 34, 150, c);
            knob (md + 1, "Amount", 200, 28, 58, 1, c);
            knob (md + 2, "Character", 286, 28, 58, 0, c);
            knob (md + 3, "Mix", 372, 28, 58, 2, c);
            specTabs.push_back (&action (tabNames[t], t == 0 ? 236 : 240 + 54 * t, 268, t == 0 ? 56 : 50, [this, t] { showSpec (t); }));
        }
        text ("Each active process adds 2048 samples of latency; the host compensates.", 446, 300, 116, 60, 12.5f, cream.withAlpha (0.85f));
        showSpec (0);
        panel ("GLOBAL FILTER", 584, 264, 326, 108);
        menu (P::GType, "Type", 598, 300, 130);
        knob (P::GCut, "Cutoff", 746, 292, 58, 1);
        knob (P::GRes, "Resonance", 824, 292, 58);
        panel ("RACK AND IMPULSE", 922, 264, 234, 108);
        menu (P::FxPar, "Slots 1-8", 934, 290, 100);
        menu (P::IrUser, "Convolution", 1042, 290, 104);
        action ("Load impulse", 934, 336, 100,
                [this]
                {
                    chooseFile ("Load impulse response", "*.wav;*.aif;*.aiff", false,
                                [this] (File f)
                                {
                                    auto& q = p;
                                    q.enqueue ([&q, f] { q.importIR (f); });
                                    p.setValue (P::IrUser, 1);
                                });
                });
        irName = &text ("No file", 1042, 340, 104, 18, 12.5f, cream.withAlpha (0.85f));
        for (int e = 0; e < 4; ++e)
        {
            accent = skin (enginePhoto[e]).accent;
            const int x = e * 292;
            panel (P::engineNames[e] + " INSERTS", x, 380, 280, 310, enginePhoto[e], 0.12f, e == 3 ? 0.35f : 0.8f);
            for (int k = 0; k < 3; ++k)
                slot (x, 404 + k * 94, P::efx (e, k, 0), 42, 10, 34, 65, String (k + 1));
        }
    }
};

// ================================================================== SCENES + GENERATOR
struct ScenesPage : Page
{
    Generator::Settings g;
    ListBox list;
    ComboBox module, category;
    TextEditor seed;
    Slider amt[7];
    int stamp = -1;
    struct Model : ListBoxModel
    {
        ScenesPage& o;
        explicit Model (ScenesPage& q) : o (q) {}
        int getNumRows() override { return (int)o.p.variations.size(); }
        void paintListBoxItem (int r, Graphics& gr, int w, int h, bool sel) override
        {
            if (r >= (int)o.p.variations.size())
                return;
            gr.setColour (sel ? skin (arc).accent.withAlpha (0.35f) : ink.withAlpha (r % 2 ? 0.25f : 0.45f));
            gr.fillRect (0, 0, w, h - 1);
            gr.setColour (cream);
            gr.setFont (font (14, sel ? 1 : 0));
            gr.drawText (o.p.variations[(size_t)r].name, 10, 0, w - 14, h, Justification::centredLeft);
        }
        void selectedRowsChanged (int r) override
        {
            if (r >= 0)
                o.audition (r);
        }
    } model { *this };
    explicit ScenesPage (EwsProcessor& q) : Page (q, arc)
    {
        panel ({}, 0, 0, 520, 690, arc, 0.0f, 0.5f);
        own<XYPad> ({ 14, 14, 492, 430 }, nullptr, p).setTitle ("Scene morph XY pad");
        toggle (P::MorphOn, "Morph", 14, 456, 80);
        const std::pair<int, const char*> k[] = {
            { P::MorphX, "X" }, { P::MorphY, "Y" }, { P::MorphAmt, "Amount" }, { P::MorphSmooth, "Smoothing" }
        };
        for (int i = 0; i < 4; ++i)
            knob (k[i].first, k[i].second, 126 + i * 96, 452, 64, i == 2 ? 2 : 0);
        for (int i = 0; i < 4; ++i)
        {
            const int x = 14 + i * 124;
            const String n = String::charToString ((juce_wchar)('A' + i));
            text ("Scene " + n, x, 552, 110, 20, 15);
            action ("Store", x, 576, 56, [this, i] { p.storeScene (i); });
            action ("Recall", x + 60, 576, 60, [this, i] { p.recallScene (i); });
            action ("Clear", x, 606, 120, [this, i] { p.scenes[i].filled = false; });
        }
        text ("Store the current sound into two or more scenes, then drag on the pad. Tables, algorithms and routing switch "
              "during a short dip.",
              14, 642, 492, 38, 13, cream.withAlpha (0.8f));
        panel ("GENERATE", 532, 0, 624, 690);
        auto combo = [this] (ComboBox& c, const StringArray& i, int x, int w, const String& l, int& target)
        {
            text (l, x, 32, w);
            addAndMakeVisible (c);
            c.setBounds (x, 50, w, 26);
            c.addItemList (i, 1);
            c.setSelectedItemIndex (target, dontSendNotification);
            c.setTitle (l);
            c.onChange = [&c, &target, this]
            {
                target = c.getSelectedItemIndex();
                enable();
            };
        };
        combo (module, Generator::moduleNames, 546, 170, "Module", g.module);
        combo (category, Generator::cinematicNames, 728, 170, "Cinematic category", g.category);
        text ("Seed", 910, 32, 80);
        addAndMakeVisible (seed);
        seed.setBounds (910, 50, 90, 26);
        seed.setInputRestrictions (8, "0123456789");
        seed.setText ("1", dontSendNotification);
        seed.setFont (font (15));
        seed.setTitle ("Random seed");
        action ("New seed", 1010, 50, 132,
                [this] { seed.setText (String (Random::getSystemRandom().nextInt (99999999)), dontSendNotification); });
        struct K
        {
            const char* n;
            float* v;
        };
        const K ks[] = { { "Variation", &g.variation },
                         { "Mutation", &g.intensity },
                         { "Complexity", &g.complexity },
                         { "Evolution", &g.evolution },
                         { "Spectral dens.", &g.spectralDensity },
                         { "Texture dens.", &g.textureDensity },
                         { "Cinematic", &g.cinematic } };
        for (int i = 0; i < 7; ++i)
        {
            auto& s = amt[i];
            addAndMakeVisible (s);
            s.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle (Slider::NoTextBox, true, 0, 0);
            s.setRange (0, 1);
            s.setValue (*ks[i].v, dontSendNotification);
            s.setBounds (552 + i * 85, 92, 62, 62);
            s.setColour (Slider::rotarySliderFillColourId, accent);
            s.getProperties().set ("style", i == 0 ? 2 : 0);
            s.setTitle (ks[i].n);
            auto* v = ks[i].v;
            s.onValueChange = [&s, v]
            {
                *v = (float)s.getValue();
            };
            text (ks[i].n, 540 + i * 85, 154, 86, 16, 12.5f).setJustificationType (Justification::centred);
        }
        action ("Generate 8 variations", 546, 184, 220, [this] { generate(); });
        action ("Back to original", 776, 184, 150,
                [this]
                {
                    if (p.hasOriginal)
                    {
                        list.deselectAllRows();
                        p.applySnapshot (p.original, true);
                        p.setStatus ("Original sound restored");
                    }
                });
        text ("Click a result to hear it. Wave Mutation results use slot U4.", 936, 176, 206, 44, 12.5f,
              muted);
        list.setModel (&model);
        list.setRowHeight (36);
        list.setColour (ListBox::backgroundColourId, ink.withAlpha (0.5f));
        addAndMakeVisible (list);
        list.setBounds (546, 222, 596, 8 * 36 + 2);
        list.setTitle ("Variations");
        text ("Keep the sound you hear as", 546, 524, 240);
        const char* n[] = { "Scene A", "Scene B", "Scene C", "Scene D" };
        for (int i = 0; i < 4; ++i)
            action (n[i], 546 + i * 92, 546, 86, [this, i] { p.storeScene (i); });
        action ("User preset", 920, 546, 106,
                [this]
                {
                    String e;
                    const auto nm = p.presetName + " " + Time::getCurrentTime().formatted ("%H%M%S");
                    p.setStatus (p.presets->save (nm, "Experimental", "generated", e) ? "Saved as " + nm : e);
                });
        action ("Wavetable file", 1032, 546, 110,
                [this]
                {
                    const auto* t = p.table ((int)p.value (P::T1));
                    if (t != nullptr)
                        chooseFile (
                            "Export wavetable", "*.wav", true,
                            [this] (File f)
                            {
                                if (const auto* w = p.table ((int)p.value (P::T1)))
                                    p.setStatus (WaveImport::saveWav (*w, f.withFileExtension ("wav")) ? "Exported"
                                                                                                       : "Export failed");
                            },
                            File::createLegalFileName (t->name) + ".wav");
                });
        text ("Audio", 546, 586, 120);
        action ("Render C3, 6 s + tail to WAV", 546, 608, 270, [this] { render(); });
        enable();
    }
    ~ScenesPage() override { list.setModel (nullptr); }
    void enable()
    {
        category.setEnabled (g.module == Generator::cinematic);
        category.setAlpha (category.isEnabled() ? 1.0f : 0.45f);
    }
    void generate()
    {
        g.seed = (uint32_t)seed.getText().getLargeIntValue();
        p.original = p.capture();
        p.hasOriginal = true;
        auto s = g;
        s.tableSlot = 3;
        const auto* t = p.table ((int)p.value (P::T1));
        auto f = std::make_shared<Wavetable::Frames>();
        if (t != nullptr)
            *f = t->source;
        auto& q = p;
        const auto snap = p.original;
        q.setStatus ("Generating...");
        q.enqueue (
            [&q, s, f, snap]
            {
                auto v = std::make_shared<std::vector<Variation>> (Generator::generate (snap, f.get(), s));
                {
                    const ScopedLock l (q.variationLock);
                    q.pending = *v;
                }
                ++q.variationStamp;
                q.setStatus ("8 variations ready");
            });
    }
    void audition (int r)
    {
        if (r >= (int)p.variations.size())
            return;
        const auto v = p.variations[(size_t)r];
        if (v.table != nullptr)
        {
            auto& q = p;
            q.enqueue ([&q, v] { q.setUserTable (v.tableSlot, *v.table, v.name, false); });
        }
        p.applySnapshot (v.snap, true);
        p.setStatus ("Playing " + v.name);
    }
    void render()
    {
        chooseFile (
            "Render audio", "*.wav", true,
            [this] (File f)
            {
                f = f.withFileExtension ("wav");
                std::shared_ptr<EwsProcessor> r (new EwsProcessor(),
                                                 [] (EwsProcessor* d) { MessageManager::callAsync ([d] { delete d; }); });
                r->loadState (p.saveState());
                auto& q = p;
                q.setStatus ("Rendering...");
                q.enqueue (
                    [&q, r, f]
                    {
                        AudioBuffer<float> b;
                        EwsProcessor::renderAudio (*r, 48, 6, 4, b);
                        f.deleteFile();
                        std::unique_ptr<OutputStream> o (f.createOutputStream().release());
                        bool ok = false;
                        if (o != nullptr)
                        {
                            WavAudioFormat w;
                            if (auto wr = w.createWriterFor (
                                    o, AudioFormatWriterOptions {}.withSampleRate (48000).withNumChannels (2).withBitsPerSample (
                                           24)))
                                ok = wr->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
                        }
                        q.setStatus (ok ? "Rendered " + f.getFileName() : "Could not write " + f.getFullPathName());
                    });
            },
            File::createLegalFileName (p.presetName) + ".wav");
    }
    void tick() override
    {
        Page::tick();
        if (const int s = p.variationStamp; s != stamp)
        {
            stamp = s;
            {
                const ScopedLock l (p.variationLock);
                p.variations = p.pending;
            }
            list.updateContent();
            list.repaint();
        }
    }
};

std::unique_ptr<Page> makePage (EwsProcessor& p, int i)
{
    switch (i)
    {
    case 0:
        return std::make_unique<MainPage> (p);
    case 1:
    case 2:
    case 3:
    case 4:
        return std::make_unique<EnginePage> (p, i - 1);
    case 5:
        return std::make_unique<MotionPage> (p);
    case 6:
        return std::make_unique<SeqPage> (p);
    case 7:
        return std::make_unique<ArpPage> (p);
    case 8:
        return std::make_unique<FxPage> (p);
    default:
        return std::make_unique<ScenesPage> (p);
    }
}
} // namespace Ui
