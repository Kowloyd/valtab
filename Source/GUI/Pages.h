#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Controls.h"
#include "../Presets/PresetManager.h"
#include "../Generative/Generator.h"

namespace Ui
{
/** Base for all pages: a cached backdrop with panels plus owned controls. Coordinates are in the 1156 x 690 page space. */
struct Page : juce::Component, Ticking
{
    Page (EwsProcessor&, int photo);
    void tick() override
    {
        for (auto* t : tickers)
            if (auto* c = dynamic_cast<juce::Component*> (t); c == nullptr || c->isShowing())
                t->tick();
    }
    void resized() override { back.setBounds (getLocalBounds()); }
    struct Panel
    {
        juce::Rectangle<int> r;
        juce::String title;
        int photo;
        float dim, crop;
        juce::Colour accent;
    };
    void panel (const juce::String& title, int x, int y, int w, int h, int photo = -1, float dim = 0, float crop = 0.5f);
    Knob& knob (int param, const juce::String& label, int x, int y, int size = 50, int style = 0,
                juce::Component* parent = nullptr);
    Menu& menu (int param, const juce::String& label, int x, int y, int w, juce::Component* parent = nullptr);
    Toggle& toggle (int param, const juce::String& label, int x, int y, int w, juce::Component* parent = nullptr);
    Action& action (const juce::String& text, int x, int y, int w, std::function<void()> f, juce::Component* parent = nullptr);
    template <class T, class... A> T& own (juce::Rectangle<int> r, juce::Component* parent, A&&... a)
    {
        auto* c = new T (std::forward<A> (a)...);
        owned.add (c);
        (parent != nullptr ? parent : this)->addAndMakeVisible (c);
        c->setBounds (r);
        if (auto* t = dynamic_cast<Ticking*> (c))
            tickers.push_back (t);
        return *c;
    }
    juce::Label& text (const juce::String&, int x, int y, int w, int h = 18, float size = 13, juce::Colour = cream);
    void chooseFile (const juce::String& title, const juce::String& pattern, bool save, std::function<void (juce::File)> f,
                     const juce::String& suggested = {});
    EwsProcessor& p;
    const int photoId;
    juce::Colour accent;
    std::unique_ptr<juce::FileChooser> chooser;

private:
    struct Back : juce::Component
    {
        Page& q;
        explicit Back (Page& o) : q (o)
        {
            setInterceptsMouseClicks (false, false);
            setBufferedToImage (true);
        }
        void paint (juce::Graphics&) override;
    } back;
    friend struct Back;
    std::vector<Panel> panels;
    juce::OwnedArray<juce::Component> owned;
    std::vector<Ticking*> tickers;
};
std::unique_ptr<Page> makePage (EwsProcessor&, int index); // same order as pageNames
extern const juce::StringArray pageNames;
extern const int pagePhotos[10];
} // namespace Ui
