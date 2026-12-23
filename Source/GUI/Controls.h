#pragma once
#include "../Core/Processor.h"
#include "Look.h"

namespace Ui
{
struct Ticking
{
    virtual ~Ticking() = default;
    virtual void tick() = 0;
};

/** Right-click menu shared by every parameter control: modulation, MIDI learn, reset. */
void showParamMenu (EwsProcessor&, int param, juce::Component*);

struct Knob : juce::Component, Ticking
{
    Knob (EwsProcessor&, int param, juce::String label, juce::Colour accent, int style);
    void resized() override;
    void paint (juce::Graphics&) override;
    void tick() override;
    void mouseEnter (const juce::MouseEvent&) override
    {
        over = true;
        repaint();
    }
    void mouseExit (const juce::MouseEvent&) override
    {
        over = false;
        repaint();
    }
    juce::String label;
    const int param;

private:
    struct S : juce::Slider
    {
        Knob& k;
        explicit S (Knob& o) : k (o) {}
        void mouseDown (const juce::MouseEvent&) override;
    } slider;
    EwsProcessor& p;
    std::unique_ptr<juce::SliderParameterAttachment> att;
    bool over = false;
    float lastLive = -1;
};
struct Menu : juce::Component, juce::SettableTooltipClient
{
    Menu (EwsProcessor&, int param, juce::String label, juce::Colour accent);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override { repaint(); }
    void focusLost (FocusChangeType) override { repaint(); }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    std::function<juce::String (int)> nameFor;
    std::function<void()> onChange;
    int value() const { return current; }

private:
    void open();
    juce::PopupMenu build() const;
    juce::String nameOf (int i) const { return nameFor ? nameFor (i) : P::defs()[(size_t)param].choices[i]; }
    EwsProcessor& p;
    const int param;
    juce::String label;
    juce::Colour accent;
    int current = 0;
    juce::ParameterAttachment att;
    float wheel = 0;
};
struct Toggle : juce::Button
{
    Toggle (EwsProcessor&, int param, juce::String label, juce::Colour accent, bool big = false);
    void paintButton (juce::Graphics&, bool, bool) override;
    void clicked() override;
    void mouseDown (const juce::MouseEvent&) override;
    std::function<float()> glow;

private:
    EwsProcessor& p;
    const int param;
    juce::Colour accent;
    bool big;
    juce::ParameterAttachment att;
};
struct Action : juce::TextButton
{
    Action (const juce::String& t, std::function<void()> f, juce::Colour accent = cream) : juce::TextButton (t)
    {
        onClick = std::move (f);
        setColour (juce::TextButton::buttonOnColourId, accent);
    }
};

/** Drawable strip bound to a range of the shared array table. */
struct Lane : juce::Component, Ticking
{
    enum Kind
    {
        bars,
        curve,
        cells,
        numbers
    };
    Lane (EwsProcessor&, std::function<int()> base, int count, Kind, juce::Colour);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void tick() override;
    std::function<int()> playhead;
    std::function<float()> playPhase;
    std::function<int()> length;
    std::function<void()> onEdit;
    int snap = 0;
    bool showBack = true;
    int hot = -1;

private:
    void edit (const juce::MouseEvent&, bool first);
    EwsProcessor& p;
    std::function<int()> base;
    int count;
    Kind kind;
    juce::Colour col;
    int lastIdx = -1;
    float lastVal = 0;
    bool cellTo = true;
    float hash = -1;
};
/** ADSR shape with draggable corners; writes the four envelope parameters. */
struct EnvView : juce::Component, Ticking
{
    EnvView (EwsProcessor&, int a, juce::Colour);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void tick() override;

private:
    void points (juce::Point<float>*) const;
    EwsProcessor& p;
    int first;
    juce::Colour col;
    int grab = -1;
    float hash = -1, start[4] = {};
};
/** One display class per engine; the same view is used small on MAIN and large on the engine page. */
struct EngineView : juce::Component, Ticking
{
    EngineView (EwsProcessor&, int engine, bool large);
    void paint (juce::Graphics&) override;
    void tick() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool editFrame = false;
    int editSlot = 0, editSpread = 0; // frames on each side that a drawn stroke also reaches, with a cosine falloff

private:
    void paintWave (juce::Graphics&);
    void paintSpectrum (juce::Graphics&);
    void paintSample (juce::Graphics&);
    void paintMutation (juce::Graphics&);
    void drawInto (const juce::MouseEvent&, bool first);
    EwsProcessor& p;
    int engine;
    bool large;
    float hash = -1;
    int drag = -1;
    juce::Point<float> last;
    std::vector<float> stroke;
};
struct RoutingView : juce::Component, Ticking
{
    explicit RoutingView (EwsProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void tick() override { repaint(); }

private:
    juce::Point<float> node (int) const;
    juce::Point<float> mid (int a, int b) const;
    int nodeAt (juce::Point<float>) const;
    bool edgeAt (juce::Point<float>, int& a, int& b) const;
    EwsProcessor& p;
    int from = -1, ea = -1, eb = -1;
    float v0 = 0;
    juce::Point<float> pos;
};
struct Meter : juce::Component, Ticking
{
    explicit Meter (EwsProcessor& q) : p (q) {}
    void paint (juce::Graphics&) override;
    void tick() override { repaint(); }
    EwsProcessor& p;
};
struct XYPad : juce::Component, Ticking
{
    explicit XYPad (EwsProcessor& q) : p (q) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void tick() override { repaint(); }
    EwsProcessor& p;
};
} // namespace Ui
