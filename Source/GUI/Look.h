#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

/** Visual identity. Ten photographs drive the interface: each page and each engine is a pane of backlit glass showing its
    photo, set into anthracite metal between dark wood cheeks. Accents are picked from the photographs. */
namespace Ui
{
enum Photo
{
    fog,
    forest,
    signal,
    sea,
    cashmere,
    ember,
    stripes,
    avenue,
    petrol,
    arc,
    kPhotos
};
struct Skin
{
    juce::Colour accent, second;
    float dim;
}; // dim = how much the glass is darkened so controls stay readable
const Skin& skin (int photo);
const juce::Image& photo (int index);
juce::Font font (float size, int weight = 0); // 0 regular, 1 medium, 2 light
inline const juce::Colour cream { 0xffece4d6 }, muted { 0xffaaa69c }, metal { 0xff1b1d1f }, metalHi { 0xff303336 },
    ink { 0xff0b0c0d }, navy { 0xff131c2b };
/** Glass pane: photo cropped to fill, darkened, with bevel. crop 0..1 picks the visible part of the longer side. */
void glass (juce::Graphics&, juce::Rectangle<float>, int photo, float extraDim = 0, float crop = 0.5f, float radius = 5);
void plate (juce::Graphics&, juce::Rectangle<float>, float radius = 5);
void wood (juce::Graphics&, juce::Rectangle<float>, int seed);
void metalSheet (juce::Graphics&, juce::Rectangle<float>);

struct Look : juce::LookAndFeel_V4
{
    Look();
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    juce::Font getPopupMenuFont() override { return font (14); }
    juce::Font getLabelFont (juce::Label&) override { return font (14); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return font (13, 1); }
    void drawPopupMenuBackground (juce::Graphics& g, int w, int h) override
    {
        g.fillAll (juce::Colour (0xff202326));
        g.setColour (juce::Colour (0xff43474a));
        g.drawRect (0, 0, w, h);
    }
    void drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vert, int pos, int size, bool,
                        bool) override
    {
        g.setColour (cream.withAlpha (0.25f));
        g.fillRoundedRectangle (vert ? juce::Rectangle<float> ((float)x + 2, (float)pos, (float)w - 4, (float)size)
                                     : juce::Rectangle<float> ((float)pos, (float)y + 2, (float)size, (float)h - 4),
                                2);
    }
    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
};
} // namespace Ui
