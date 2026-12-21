#include "Look.h"
#include <BinaryData.h>
using namespace juce;
namespace Ui
{
const Skin& skin (int p)
{
    static const Skin s[] = {
        { Colour (0xffb9bbb0), Colour (0xff6d7f52), 0.10f }, { Colour (0xff93b87c), Colour (0xff5d8a72), 0.05f },
        { Colour (0xff7fc4c4), Colour (0xffc4566a), 0.22f }, { Colour (0xff5fb0c9), Colour (0xff8fa3ad), 0.12f },
        { Colour (0xffe3c9a4), Colour (0xffc56f4c), 0.52f }, { Colour (0xfff59a4a), Colour (0xffd64a24), 0.36f },
        { Colour (0xfff0584a), Colour (0xff6fb3c0), 0.42f }, { Colour (0xffe6b27a), Colour (0xffc08a3c), 0.46f },
        { Colour (0xff86b8b8), Colour (0xffc2504a), 0.12f }, { Colour (0xffe09a4c), Colour (0xffa33a30), 0.0f }
    };
    return s[jlimit (0, (int)kPhotos - 1, p)];
}
const Image& photo (int i)
{
    static const auto all = []
    {
        std::array<Image, kPhotos> r;
        const std::pair<const char*, int> d[] = { { BinaryData::photo_main_jpg, BinaryData::photo_main_jpgSize },
                                                  { BinaryData::photo_wavetable_jpg, BinaryData::photo_wavetable_jpgSize },
                                                  { BinaryData::photo_spectral_jpg, BinaryData::photo_spectral_jpgSize },
                                                  { BinaryData::photo_motion_jpg, BinaryData::photo_motion_jpgSize },
                                                  { BinaryData::photo_granular_jpg, BinaryData::photo_granular_jpgSize },
                                                  { BinaryData::photo_mutation_jpg, BinaryData::photo_mutation_jpgSize },
                                                  { BinaryData::photo_sequencer_jpg, BinaryData::photo_sequencer_jpgSize },
                                                  { BinaryData::photo_arp_jpg, BinaryData::photo_arp_jpgSize },
                                                  { BinaryData::photo_fx_jpg, BinaryData::photo_fx_jpgSize },
                                                  { BinaryData::photo_scenes_jpg, BinaryData::photo_scenes_jpgSize } };
        for (int k = 0; k < kPhotos; ++k)
            r[(size_t)k] = ImageFileFormat::loadFrom (d[k].first, (size_t)d[k].second);
        return r;
    }();
    return all[(size_t)jlimit (0, (int)kPhotos - 1, i)];
}
static Typeface::Ptr face (int w)
{
    static const Typeface::Ptr f[] = {
        Typeface::createSystemTypefaceFor (BinaryData::FiraSansRegular_ttf, BinaryData::FiraSansRegular_ttfSize),
        Typeface::createSystemTypefaceFor (BinaryData::FiraSansMedium_ttf, BinaryData::FiraSansMedium_ttfSize),
        Typeface::createSystemTypefaceFor (BinaryData::FiraSansLight_ttf, BinaryData::FiraSansLight_ttfSize)
    };
    return f[w];
}
Font font (float size, int w)
{
    return Font (FontOptions (face (w)).withHeight (size));
}

void glass (Graphics& g, Rectangle<float> r, int p, float extra, float crop, float rad)
{
    Graphics::ScopedSaveState s (g);
    Path c;
    c.addRoundedRectangle (r, rad);
    g.reduceClipRegion (c);
    const auto& im = photo (p);
    const float iw = (float)im.getWidth(), ih = (float)im.getHeight(), k = jmax (r.getWidth() / iw, r.getHeight() / ih),
                w = iw * k, h = ih * k;
    g.setImageResamplingQuality (Graphics::highResamplingQuality);
    g.drawImageTransformed (im,
                            AffineTransform::scale (k).translated (
                                r.getX() - (w - r.getWidth()) * (w > r.getWidth() + 1 && h <= r.getHeight() + 1 ? crop : 0.5f),
                                r.getY() - (h - r.getHeight()) * crop));
    // The photos are dark by nature; a soft light pool in the upper third reads as a lamp behind the glass.
    ColourGradient lamp (Colours::white.withAlpha (0.07f), r.getCentreX(), r.getY() + r.getHeight() * 0.25f,
                         Colours::transparentWhite, r.getCentreX() + r.getWidth() * 0.6f, r.getBottom(), true);
    g.setGradientFill (lamp);
    g.fillRect (r);
    g.setColour (Colours::black.withAlpha (jlimit (0.0f, 0.9f, skin (p).dim + extra)));
    g.fillRect (r);
    g.setGradientFill (
        ColourGradient (Colours::black.withAlpha (0.45f), 0, r.getY(), Colours::transparentBlack, 0, r.getY() + 14, false));
    g.fillRect (r.withHeight (14));
    g.setColour (Colours::black.withAlpha (0.8f));
    g.drawRoundedRectangle (r.reduced (0.5f), rad, 1.2f);
    g.setColour (Colours::white.withAlpha (0.09f));
    g.drawRoundedRectangle (r.reduced (1.7f), rad - 1, 0.8f);
}
void plate (Graphics& g, Rectangle<float> r, float rad)
{
    g.setGradientFill (ColourGradient (Colour (0xff25282b), 0, r.getY(), Colour (0xff17191b), 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, rad);
    g.setColour (Colours::black.withAlpha (0.7f));
    g.drawRoundedRectangle (r.reduced (0.5f), rad, 1);
    g.setColour (Colours::white.withAlpha (0.055f));
    g.drawLine (r.getX() + rad, r.getY() + 1.5f, r.getRight() - rad, r.getY() + 1.5f, 1);
}
void metalSheet (Graphics& g, Rectangle<float> r)
{
    g.setGradientFill (ColourGradient (Colour (0xff1f2224), 0, r.getY(), Colour (0xff121415), 0, r.getBottom(), false));
    g.fillRect (r);
    Random q (4);
    for (float y = r.getY(); y < r.getBottom(); y += 1.0f)
    {
        g.setColour ((q.nextBool() ? Colours::white : Colours::black).withAlpha (q.nextFloat() * 0.022f));
        g.drawHorizontalLine ((int)y, r.getX(), r.getRight());
    }
}
void wood (Graphics& g, Rectangle<float> r, int seed)
{
    g.setGradientFill (ColourGradient (Colour (0xff3a2519), r.getX(), 0, Colour (0xff1f130c), r.getRight(), 0, false));
    g.fillRect (r);
    Random q (seed);
    for (int i = 0; i < 26; ++i)
    {
        Path p;
        float x = r.getX() + q.nextFloat() * r.getWidth();
        const float ph = q.nextFloat() * 6, amp = 0.6f + q.nextFloat() * 1.6f;
        p.startNewSubPath (x, r.getY());
        for (float y = r.getY(); y <= r.getBottom(); y += 16)
            p.lineTo (x + amp * std::sin (y * 0.011f + ph) + 0.5f * std::sin (y * 0.043f + ph * 2), y);
        g.setColour (
            (q.nextFloat() < 0.65f ? Colour (0xff120a06) : Colour (0xff6b4329)).withAlpha (0.16f + 0.3f * q.nextFloat()));
        g.strokePath (p, PathStrokeType (0.5f + q.nextFloat() * 1.1f));
    }
    g.setColour (Colours::black.withAlpha (0.55f));
    g.drawRect (r, 1);
}

Look::Look()
{
    setColour (PopupMenu::backgroundColourId, Colour (0xff202326));
    setColour (PopupMenu::textColourId, cream);
    setColour (PopupMenu::highlightedBackgroundColourId, Colour (0xff2f5560));
    setColour (PopupMenu::highlightedTextColourId, Colours::white);
    setColour (PopupMenu::headerTextColourId, muted);
    setColour (TextEditor::backgroundColourId, ink);
    setColour (TextEditor::textColourId, cream);
    setColour (TextEditor::outlineColourId, metalHi);
    setColour (TextEditor::focusedOutlineColourId, Colour (0xff5fb0c9));
    setColour (TextEditor::highlightColourId, Colour (0xff2f5560));
    setColour (CaretComponent::caretColourId, cream);
    setColour (Label::textColourId, cream);
    setColour (ListBox::backgroundColourId, Colours::transparentBlack);
    setColour (AlertWindow::backgroundColourId, metal);
    setColour (AlertWindow::textColourId, cream);
    setColour (TextButton::textColourOffId, cream);
    setColour (TextButton::textColourOnId, Colours::white);
}
Typeface::Ptr Look::getTypefaceForFont (const Font& f)
{
    return f.getTypefaceName() == Font::getDefaultSansSerifFontName() ? face (f.isBold() ? 1 : 0)
                                                                      : LookAndFeel_V4::getTypefaceForFont (f);
}

void Look::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, Slider& s)
{
    const auto area = Rectangle<int> (x, y, w, h).toFloat();
    const float d = jmin (area.getWidth(), area.getHeight()), r = d * 0.5f - 1.5f;
    const auto c = area.getCentre();
    const Colour acc = s.findColour (Slider::rotarySliderFillColourId);
    const int style = s.getProperties()["style"];
    const float alpha = s.isEnabled() ? 1.0f : 0.35f;
    const float ang = a0 + pos * (a1 - a0), lw = jmax (1.8f, d * 0.045f);
    const bool bip = s.getMinimum() < 0 && s.getMaximum() > 0 && s.getProperties()["bipolar"];
    const float zero = bip ? a0 + (float)s.valueToProportionOfLength (0) * (a1 - a0) : a0;
    Path t;
    t.addCentredArc (c.x, c.y, r, r, 0, a0, a1, true);
    g.setColour (Colours::black.withAlpha (0.55f * alpha));
    g.strokePath (t, PathStrokeType (lw + 1.2f));
    g.setColour (Colours::white.withAlpha (0.10f * alpha));
    g.strokePath (t, PathStrokeType (lw * 0.7f));
    Path v;
    v.addCentredArc (c.x, c.y, r, r, 0, jmin (zero, ang), jmax (zero, ang), true);
    g.setColour (acc.withMultipliedAlpha (alpha));
    g.strokePath (v, PathStrokeType (lw));
    if (s.getProperties().contains ("live"))
    {
        const float l = s.getProperties()["live"], q = a0 + l * (a1 - a0);
        if (std::fabs (l - pos) > 0.004f)
        {
            const auto p = c.getPointOnCircumference (r, q);
            g.setColour (cream);
            g.fillEllipse (Rectangle<float> (lw * 1.9f, lw * 1.9f).withCentre (p));
        }
    }
    const float k = r - lw * 1.9f;
    const auto body = Rectangle<float> (k * 2, k * 2).withCentre (c);
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.55f), c.x, c.y + k * 0.3f, Colours::transparentBlack, c.x,
                                       c.y + k * 1.45f, true));
    g.fillEllipse (body.expanded (k * 0.16f).translated (0, k * 0.16f));
    const Colour hi[] = { Colour (0xff4b4f53), Colour (0xffa9abaa), Colour (0xfff7f1e6) },
                 lo[] = { Colour (0xff0f1011), Colour (0xff4d5052), Colour (0xffb9ad9a) };
    g.setGradientFill (ColourGradient (hi[style].withMultipliedAlpha (alpha), c.x - k * 0.5f, c.y - k,
                                       lo[style].withMultipliedAlpha (alpha), c.x + k * 0.4f, c.y + k, false));
    g.fillEllipse (body);
    const auto cap = body.reduced (k * 0.13f);
    const Colour ch[] = { Colour (0xff2b2e31), Colour (0xff85888a), Colour (0xffefe7d9) },
                 cl[] = { Colour (0xff1c1e20), Colour (0xff6a6d6f), Colour (0xffd6cab6) };
    g.setGradientFill (ColourGradient (ch[style].withMultipliedAlpha (alpha), c.x, cap.getY(),
                                       cl[style].withMultipliedAlpha (alpha), c.x, cap.getBottom(), false));
    g.fillEllipse (cap);
    if (style == 1)
        for (int i = 0; i < 10; ++i)
        {
            g.setColour (Colours::white.withAlpha (0.035f));
            g.drawEllipse (cap.reduced (k * 0.08f * (float)i), 0.6f);
        }
    const auto p1 = c.getPointOnCircumference (k * 0.36f, ang), p2 = c.getPointOnCircumference (k * 0.86f, ang);
    g.setColour ((style == 0 ? cream : Colour (0xff17191b)).withMultipliedAlpha (alpha));
    g.drawLine ({ p1, p2 }, jmax (1.6f, d * 0.04f));
}
void Look::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    const auto acc = b.findColour (TextButton::buttonOnColourId);
    g.setGradientFill (ColourGradient (Colour (down   ? 0xff1a1c1e
                                               : over ? 0xff3a3e41
                                                      : 0xff303336),
                                       0, r.getY(), Colour (0xff1e2022), 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, 3.5f);
    if (on)
    {
        g.setColour (acc.withAlpha (0.28f));
        g.fillRoundedRectangle (r, 3.5f);
    }
    g.setColour (on ? acc.withAlpha (0.85f) : Colours::black.withAlpha (0.75f));
    g.drawRoundedRectangle (r, 3.5f, 1);
    if (b.hasKeyboardFocus (false))
    {
        g.setColour (cream.withAlpha (0.7f));
        g.drawRoundedRectangle (r.reduced (1.5f), 2.5f, 1);
    }
}
void Look::drawButtonText (Graphics& g, TextButton& b, bool, bool)
{
    g.setColour (b.isEnabled() ? cream : muted.withAlpha (0.4f));
    g.setFont (font (13, 1));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (5, 0), Justification::centred, 1);
}
} // namespace Ui
