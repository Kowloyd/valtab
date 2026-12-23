#include "Controls.h"
using namespace juce;
namespace Ui
{
void showParamMenu (EwsProcessor& p, int param, Component* c)
{
    PopupMenu m;
    const auto& d = P::defs()[(size_t)param];
    m.addSectionHeader (d.name + ": " + d.text (p.value (param)));
    const int dst = P::destForParam (param);
    if (dst > 0)
    {
        PopupMenu s;
        for (int i = 1; i < P::sourceNames.size(); ++i)
            s.addItem (P::sourceNames[i],
                       [&p, dst, i]
                       {
                           for (int r = 0; r < 32; ++r)
                               if (p.value (P::mat (r, P::MxSrc)) < 0.5f || p.value (P::mat (r, P::MxDst)) < 0.5f)
                               {
                                   p.setValue (P::mat (r, P::MxDst), (float)dst);
                                   p.setValue (P::mat (r, P::MxAmt), 0.25f);
                                   p.setValue (P::mat (r, P::MxOn), 1);
                                   p.setValue (P::mat (r, P::MxSrc), (float)i);
                                   p.setStatus (P::sourceNames[i] + " assigned in matrix row " + String (r + 1));
                                   return;
                               }
                           p.setStatus ("All 32 matrix rows are in use");
                       });
        m.addSubMenu ("Modulate with", s);
        bool any = false;
        for (int r = 0; r < 32; ++r)
            any = any || ((int)p.value (P::mat (r, P::MxDst)) == dst && p.value (P::mat (r, P::MxSrc)) > 0.5f);
        m.addItem ("Remove modulation", any, false,
                   [&p, dst]
                   {
                       for (int r = 0; r < 32; ++r)
                           if ((int)p.value (P::mat (r, P::MxDst)) == dst)
                           {
                               p.setValue (P::mat (r, P::MxSrc), 0);
                               p.setValue (P::mat (r, P::MxDst), 0);
                               p.setValue (P::mat (r, P::MxAmt), 0);
                           }
                   });
    }
    m.addSeparator();
    int cc = -1;
    for (int i = 0; i < 128; ++i)
        if (p.ccMap[(size_t)i] == param)
            cc = i;
    m.addItem ("MIDI Learn (move a controller)",
               [&p, param, d]
               {
                   p.learnParam = param;
                   p.setStatus ("Waiting for a MIDI controller for " + d.name);
               });
    if (cc >= 0)
        m.addItem ("Forget CC " + String (cc), [&p, cc] { p.ccMap[(size_t)cc] = -1; });
    m.addItem ("Reset to default", [&p, param, d] { p.setValue (param, d.def); });
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (c));
}
// ------------------------------------------------------------------ Knob
void Knob::S::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        showParamMenu (k.p, k.param, this);
    else
        juce::Slider::mouseDown (e);
}
Knob::Knob (EwsProcessor& q, int pr, String l, Colour acc, int style) : label (l), param (pr), slider (*this), p (q)
{
    const auto& d = P::defs()[(size_t)pr];
    slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (Slider::NoTextBox, true, 0, 0);
    slider.setColour (Slider::rotarySliderFillColourId, acc);
    slider.getProperties().set ("style", style);
    slider.getProperties().set ("bipolar", d.lo < 0 && d.hi > 0 && d.unit != "dB");
    slider.setMouseDragSensitivity (190);
    slider.setTitle (d.name);
    slider.setHelpText (d.name);
    addAndMakeVisible (slider);
    att = std::make_unique<SliderParameterAttachment> (*q.param (pr), slider);
    slider.setDoubleClickReturnValue (true, d.def);
    if (d.name.endsWith ("Coarse"))
        slider.setRange (d.lo, d.hi, 1);
    slider.addMouseListener (this, false);
    slider.onValueChange = [this]
    {
        repaint();
    };
}
void Knob::resized()
{
    auto r = getLocalBounds();
    r.removeFromBottom (14);
    const int s = jmin (r.getWidth(), r.getHeight());
    slider.setBounds (r.withSizeKeepingCentre (s, s));
}
void Knob::paint (Graphics& g)
{
    const bool show = over || slider.isMouseButtonDown();
    g.setColour (show ? Colours::white : cream.withAlpha (0.86f));
    g.setFont (font (12.5f, show ? 1 : 0));
    g.drawText (show ? P::defs()[(size_t)param].text ((float)slider.getValue()) : label,
                getLocalBounds().removeFromBottom (14).expanded (8, 0), Justification::centred, false);
}
void Knob::tick()
{
    if (param >= P::matStart)
        return;
    const float l = P::defs()[(size_t)param].norm (p.tele.live[(size_t)param].load (std::memory_order_relaxed));
    if (std::fabs (l - lastLive) > 0.002f)
    {
        lastLive = l;
        slider.getProperties().set ("live", l);
        slider.repaint();
    }
}
// ------------------------------------------------------------------ Menu
Menu::Menu (EwsProcessor& q, int pr, String l, Colour a)
    : p (q), param (pr), label (l), accent (a), att (*q.param (pr),
                                                     [this] (float v)
                                                     {
                                                         current = roundToInt (v);
                                                         repaint();
                                                         if (onChange)
                                                             onChange();
                                                     })
{
    att.sendInitialUpdate();
    setWantsKeyboardFocus (true);
    setTitle (P::defs()[(size_t)pr].name);
}
void Menu::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    if (label.isNotEmpty())
    {
        g.setColour (cream.withAlpha (0.8f));
        g.setFont (font (12.5f));
        g.drawText (label, r.removeFromTop (15), Justification::centredLeft, false);
    }
    r = r.reduced (0.5f);
    g.setColour (ink.withAlpha (0.82f));
    g.fillRoundedRectangle (r, 3);
    g.setColour (hasKeyboardFocus (false) ? cream.withAlpha (0.7f) : Colours::white.withAlpha (0.13f));
    g.drawRoundedRectangle (r, 3, 1);
    Path t;
    const float cx = r.getRight() - 9, cy = r.getCentreY();
    t.addTriangle (cx - 3.5f, cy - 2, cx + 3.5f, cy - 2, cx, cy + 3);
    g.setColour (accent);
    g.fillPath (t);
    g.setColour (cream);
    g.setFont (font (13.5f));
    g.drawFittedText (nameOf (current), r.reduced (7, 0).withTrimmedRight (11).toNearestInt(), Justification::centredLeft, 1,
                      0.8f);
}
PopupMenu Menu::build() const
{
    PopupMenu m;
    const auto& c = P::defs()[(size_t)param].choices;
    auto item = [this, &c] (PopupMenu& t, int i, const String& n)
    {
        ignoreUnused (c);
        t.addItem (i + 1, n, true, i == current);
    };
    if (c.size() < 60)
    {
        for (int i = 0; i < c.size(); ++i)
            item (m, i, nameOf (i));
        return m;
    }
    const std::pair<const char*, int> groups[] = { { "Organic", P::e (1, 0) },
                                                   { "Spectral", P::e (2, 0) },
                                                   { "Texture", P::e (3, 0) },
                                                   { "Mutation", P::orgStart },
                                                   { "Oscillators", P::spStart },
                                                   { "Additive", P::txStart },
                                                   { "Grains", P::muStart },
                                                   { "Mutation shape", P::sendStart },
                                                   { "Routing sends", P::kNumVoiceParams },
                                                   { "Master, morph, spectral", P::lfoStart },
                                                   { "Modulators", P::arpStart },
                                                   { "Arp and sequencer", P::efxStart },
                                                   { "Engine effects", P::gfxStart },
                                                   { "Global effects", P::matStart } };
    item (m, 0, "None");
    int g = 0;
    PopupMenu sub;
    const auto& dst = P::modDestParams();
    for (int i = 1; i < c.size(); ++i)
    {
        while (dst[(size_t)i] >= groups[g].second)
        {
            if (sub.getNumItems() > 0)
                m.addSubMenu (groups[g].first, sub);
            sub = {};
            ++g;
        }
        item (sub, i, c[i]);
    }
    if (sub.getNumItems() > 0)
        m.addSubMenu (groups[g].first, sub);
    return m;
}
void Menu::open()
{
    build().showMenuAsync (PopupMenu::Options().withTargetComponent (this).withMinimumWidth (getWidth()),
                           [safe = SafePointer<Menu> (this)] (int r)
                           {
                               if (safe != nullptr && r > 0)
                                   safe->att.setValueAsCompleteGesture ((float)(r - 1));
                           });
}
void Menu::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        showParamMenu (p, param, this);
    else
        open();
}
bool Menu::keyPressed (const KeyPress& k)
{
    const int n = P::defs()[(size_t)param].choices.size();
    if (k == KeyPress::returnKey || k == KeyPress::spaceKey)
    {
        open();
        return true;
    }
    const int d = k == KeyPress::downKey ? 1 : k == KeyPress::upKey ? -1 : 0;
    if (d == 0)
        return false;
    att.setValueAsCompleteGesture ((float)jlimit (0, n - 1, current + d));
    return true;
}
void Menu::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    if (P::defs()[(size_t)param].choices.size() > 60)
    {
        Component::mouseWheelMove (e, w);
        return;
    }
    wheel += w.deltaY * 5;
    if (std::fabs (wheel) >= 1)
    {
        att.setValueAsCompleteGesture (
            (float)jlimit (0, P::defs()[(size_t)param].choices.size() - 1, current - (wheel > 0 ? 1 : -1)));
        wheel = 0;
    }
}
std::unique_ptr<AccessibilityHandler> Menu::createAccessibilityHandler()
{
    return std::make_unique<AccessibilityHandler> (
        *this, AccessibilityRole::comboBox,
        AccessibilityActions().addAction (AccessibilityActionType::press, [this] { open(); }));
}
// ------------------------------------------------------------------ Toggle
Toggle::Toggle (EwsProcessor& q, int pr, String l, Colour a, bool b)
    : Button (l), p (q), param (pr), accent (a), big (b),
      att (*q.param (pr), [this] (float v) { setToggleState (v > 0.5f, dontSendNotification); })
{
    att.sendInitialUpdate();
    setTitle (P::defs()[(size_t)pr].name);
}
void Toggle::clicked()
{
    att.setValueAsCompleteGesture (getToggleState() ? 0.0f : 1.0f);
}
void Toggle::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu())
        showParamMenu (p, param, this);
    else
        Button::mouseDown (e);
}
void Toggle::paintButton (Graphics& g, bool over, bool)
{
    auto r = getLocalBounds().toFloat();
    const bool on = getToggleState();
    const float d = big ? 15.0f : 11.0f;
    const auto l = Rectangle<float> (d, d).withCentre ({ r.getX() + d * 0.5f + 3, r.getCentreY() });
    const float gl = on ? (glow ? jlimit (0.35f, 1.0f, 0.35f + glow() * 2.5f) : 0.7f) : 0;
    if (on)
    {
        g.setGradientFill (ColourGradient (accent.withAlpha (gl * 0.55f), l.getCentreX(), l.getCentreY(), accent.withAlpha (0.0f),
                                           l.getCentreX() + d * 1.1f, l.getCentreY(), true));
        g.fillEllipse (l.expanded (d * 0.6f));
    }
    g.setColour (Colour (0xff0d0e0f));
    g.fillEllipse (l.expanded (1.5f));
    g.setColour (on ? accent.interpolatedWith (Colours::white, gl * 0.35f) : Colour (0xff3a3e41));
    g.fillEllipse (l.reduced (1));
    g.setColour (Colours::white.withAlpha (on ? 0.5f : 0.12f));
    g.fillEllipse (l.reduced (d * 0.3f).translated (-d * 0.1f, -d * 0.13f));
    g.setColour (on ? Colours::white : cream.withAlpha (over ? 0.95f : 0.78f));
    g.setFont (font (big ? 17.0f : 13.0f, big ? 1 : 0));
    g.drawText (getButtonText(), r.withTrimmedLeft (d + 10), Justification::centredLeft, false);
    if (hasKeyboardFocus (false))
    {
        g.setColour (cream.withAlpha (0.6f));
        g.drawRoundedRectangle (r.reduced (0.5f), 3, 1);
    }
}
// ------------------------------------------------------------------ Lane
Lane::Lane (EwsProcessor& q, std::function<int()> b, int n, Kind k, Colour c)
    : p (q), base (std::move (b)), count (n), kind (k), col (c)
{
}
void Lane::tick()
{
    float h = playhead ? (float)playhead() * 0.37f : 0;
    if (playPhase)
        h += playPhase() * 3;
    if (length)
        h += (float)length() * 17;
    const int b = base();
    h += (float)b * 0.01f;
    for (int i = 0; i < count; ++i)
        h += p.arrays.get (b + i) * (1 + (float)i * 0.013f);
    if (h != hash)
    {
        hash = h;
        repaint();
    }
}
void Lane::paint (Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    const int b = base();
    float lo, hi;
    Arr::range (b, lo, hi);
    const int len = length ? length() : count, ph = playhead ? playhead() : -1;
    const float w = r.getWidth() / (float)count, gap = count > 20 ? 0.5f : 2.0f;
    if (kind == curve)
    {
        if (showBack)
        {
            g.setColour (ink.withAlpha (0.5f));
            g.fillRoundedRectangle (r, 3);
        }
        g.setColour (Colours::white.withAlpha (0.08f));
        for (int i = 1; i < 8; ++i)
            g.drawVerticalLine ((int)(r.getWidth() * (float)i / 8), r.getY(), r.getBottom());
        g.drawHorizontalLine ((int)r.getCentreY(), r.getX(), r.getRight());
        Path t;
        for (int i = 0; i < count; ++i)
        {
            const float x = ((float)i + 0.5f) * w,
                        y = r.getBottom() - 2 - (p.arrays.get (b + i) - lo) / (hi - lo) * (r.getHeight() - 4);
            if (i == 0)
                t.startNewSubPath (0, y);
            t.lineTo (x, y);
            if (i == count - 1)
                t.lineTo (r.getRight(), y);
        }
        Path f (t);
        f.lineTo (r.getRight(), r.getBottom());
        f.lineTo (0, r.getBottom());
        f.closeSubPath();
        g.setGradientFill (ColourGradient (col.withAlpha (0.30f), 0, 0, col.withAlpha (0.02f), 0, r.getBottom(), false));
        g.fillPath (f);
        g.setColour (col);
        g.strokePath (t, PathStrokeType (1.6f, PathStrokeType::curved));
        if (playPhase)
        {
            g.setColour (cream.withAlpha (0.8f));
            g.fillRect (playPhase() * r.getWidth() - 0.5f, 0.0f, 1.2f, r.getHeight());
        }
        return;
    }
    for (int i = 0; i < count; ++i)
    {
        const float v = p.arrays.get (b + i);
        auto c = Rectangle<float> ((float)i * w, 0, w, r.getHeight()).reduced (gap, 0);
        const bool active = i < len, now = i == ph;
        const float al = active ? 1.0f : 0.28f;
        if (kind == cells)
        {
            g.setColour (v > 0.5f ? (now ? Colours::white : col).withMultipliedAlpha (al) : ink.withAlpha (0.55f * al));
            g.fillRoundedRectangle (c, 3);
            if (v > 0.5f && c.getHeight() > 20)
            {
                g.setGradientFill (
                    ColourGradient (Colours::white.withAlpha (0.25f), 0, 0, Colours::transparentWhite, 0, c.getHeight(), false));
                g.fillRoundedRectangle (c, 3);
            }
            g.setColour (now ? cream : Colours::white.withAlpha (i % 4 == 0 ? 0.28f : 0.12f));
            g.drawRoundedRectangle (c.reduced (0.5f), 3, 1);
            continue;
        }
        g.setColour (ink.withAlpha ((now ? 0.3f : 0.55f) * al));
        g.fillRoundedRectangle (c, count > 20 ? 0.0f : 2.5f);
        const bool bip = lo < 0;
        const float n = (v - lo) / (hi - lo), z = bip ? -lo / (hi - lo) : 0;
        const float y0 = r.getBottom() - z * r.getHeight(), y1 = r.getBottom() - n * r.getHeight();
        const Colour cc = (now ? col.interpolatedWith (Colours::white, 0.55f) : col)
                              .withMultipliedAlpha (al * (kind == numbers ? 0.45f : 0.85f));
        const auto bar = c.withY (jmin (y0, y1)).withHeight (jmax (1.5f, std::fabs (y1 - y0)));
        g.setGradientFill (ColourGradient (cc.withMultipliedAlpha (0.72f), 0, y1, cc.withMultipliedAlpha (0.16f), 0,
                                           std::fabs (y0 - y1) < 2 ? y1 + 2 : y0, false));
        g.fillRect (bar);
        g.setColour (cc);
        g.fillRect (bar.withY (y1 < y0 ? bar.getY() : bar.getBottom() - 2).withHeight (2));
        if (kind == numbers || (count <= 20 && (i == hot || (bip && std::fabs (v) > 0.001f && hi > 2))))
        {
            g.setColour (cream.withMultipliedAlpha (al));
            g.setFont (font (12.5f, 1));
            const bool whole = hi > 1.5f;
            g.drawText (whole ? (bip && v > 0 ? "+" : "") + String (roundToInt (v)) : String (roundToInt (v * 100)),
                        c.toNearestInt(), Justification::centred, false);
        }
    }
}
void Lane::edit (const MouseEvent& e, bool first)
{
    const int b = base();
    float lo, hi;
    Arr::range (b, lo, hi);
    const int i = jlimit (0, count - 1, (int)(e.position.x / (float)getWidth() * (float)count));
    float v = jmap (jlimit (0.0f, 1.0f, 1 - (e.position.y - 2) / (float)jmax (1, getHeight() - 4)), lo, hi);
    if (kind == cells)
    {
        if (first)
            cellTo = p.arrays.get (b + i) < 0.5f;
        p.arrays.set (b + i, cellTo ? 1.0f : 0.0f);
        repaint();
        return;
    }
    if (hi > 1.5f)
        v = std::round (v);
    if (snap > 0)
        v = lo + std::round ((v - lo) / (hi - lo) * (float)snap) / (float)snap * (hi - lo);
    if (e.mods.isAltDown())
        v = Arr::defaultCell (b + i);
    hot = i;
    if (first || lastIdx < 0 || kind == numbers)
        p.arrays.set (b + i, v);
    else
    {
        const int s = i >= lastIdx ? 1 : -1;
        for (int k = lastIdx;; k += s)
        {
            const float t = i == lastIdx ? 1.0f : (float)(k - lastIdx) / (float)(i - lastIdx);
            p.arrays.set (b + k, snap > 0 ? v : lerp (lastVal, v, t));
            if (k == i)
                break;
        }
    }
    lastIdx = i;
    lastVal = v;
    repaint();
}
void Lane::mouseDown (const MouseEvent& e)
{
    if (onEdit)
        onEdit();
    lastIdx = -1;
    edit (e, true);
}
void Lane::mouseDrag (const MouseEvent& e)
{
    edit (e, false);
}
void Lane::mouseDoubleClick (const MouseEvent& e)
{
    if (kind == cells)
        return;
    const int i = jlimit (0, count - 1, (int)(e.position.x / (float)getWidth() * (float)count));
    p.arrays.set (base() + i, Arr::defaultCell (base() + i));
    repaint();
}
// ------------------------------------------------------------------ EnvView
EnvView::EnvView (EwsProcessor& q, int a, Colour c) : p (q), first (a), col (c) {}
void EnvView::points (Point<float>* o) const
{
    const auto& d = P::defs();
    const float w = (float)getWidth() - 8, h = (float)getHeight() - 8;
    auto n = [&] (int k)
    {
        return d[(size_t)(first + k)].norm (p.value (first + k));
    };
    const float s = p.value (first + 2);
    float x = 4;
    o[0] = { x, h + 4 };
    x += n (0) * w * 0.30f + 2;
    o[1] = { x, 4 };
    x += n (1) * w * 0.30f + 2;
    o[2] = { x, 4 + (1 - s) * h };
    x += w * 0.12f;
    o[3] = { x, o[2].y };
    x += n (3) * w * 0.26f + 2;
    o[4] = { x, h + 4 };
}
void EnvView::tick()
{
    float h = 0;
    for (int k = 0; k < 4; ++k)
        h = h * 3.1f + p.value (first + k);
    if (h != hash)
    {
        hash = h;
        repaint();
    }
}
void EnvView::paint (Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    g.setColour (ink.withAlpha (0.5f));
    g.fillRoundedRectangle (r, 3);
    Point<float> q[5];
    points (q);
    Path t;
    t.startNewSubPath (q[0]);
    t.quadraticTo (q[0].x + (q[1].x - q[0].x) * 0.35f, q[1].y + 4, q[1].x, q[1].y);
    t.quadraticTo (q[1].x + (q[2].x - q[1].x) * 0.25f, q[2].y, q[2].x, q[2].y);
    t.lineTo (q[3]);
    t.quadraticTo (q[3].x + (q[4].x - q[3].x) * 0.25f, q[4].y, q[4].x, q[4].y);
    Path f (t);
    f.closeSubPath();
    g.setGradientFill (ColourGradient (col.withAlpha (0.35f), 0, 0, col.withAlpha (0.03f), 0, r.getBottom(), false));
    g.fillPath (f);
    g.setColour (col);
    g.strokePath (t, PathStrokeType (1.7f));
    for (int i : { 1, 2, 4 })
    {
        g.setColour (grab == i ? Colours::white : cream);
        g.fillEllipse (Rectangle<float> (6, 6).withCentre (q[i]));
    }
    if (grab > 0)
    {
        const auto& d = P::defs();
        const int k = grab == 1 ? 0 : grab == 2 ? 1 : 3;
        String s = String ("ADSR").substring (k, k + 1) + " " + d[(size_t)(first + k)].text (p.value (first + k));
        if (k == 1)
            s << "  S " << d[(size_t)(first + 2)].text (p.value (first + 2));
        g.setColour (Colours::white);
        g.setFont (font (12.5f, 1));
        g.drawText (s, getLocalBounds().reduced (6, 3), Justification::topRight, false);
    }
}
void EnvView::mouseDown (const MouseEvent& e)
{
    Point<float> q[5];
    points (q);
    float best = 1e9f;
    for (int i : { 1, 2, 4 })
        if (const float d = q[i].getDistanceFrom (e.position); d < best)
        {
            best = d;
            grab = i;
        }
    for (int k = 0; k < 4; ++k)
    {
        start[k] = P::defs()[(size_t)(first + k)].norm (p.value (first + k));
        p.param (first + k)->beginChangeGesture();
    }
    repaint();
}
void EnvView::mouseDrag (const MouseEvent& e)
{
    const auto o = e.getOffsetFromDragStart().toFloat();
    const float w = (float)getWidth() * 0.29f;
    const int k = grab == 1 ? 0 : grab == 2 ? 1 : 3;
    p.param (first + k)->setValueNotifyingHost (jlimit (0.0f, 1.0f, start[k] + o.x / w));
    if (grab == 2)
        p.param (first + 2)->setValueNotifyingHost (jlimit (0.0f, 1.0f, start[2] - o.y / (float)(getHeight() - 8)));
    repaint();
}
void EnvView::mouseUp (const MouseEvent&)
{
    for (int k = 0; k < 4; ++k)
        p.param (first + k)->endChangeGesture();
    grab = -1;
    repaint();
}
// ------------------------------------------------------------------ EngineView
EngineView::EngineView (EwsProcessor& q, int e, bool l) : p (q), engine (e), large (l)
{
    setTitle (P::engineNames[e] + " display");
}
void EngineView::tick()
{
    float h = (float)p.assetStamp.load() * 7;
    const int a = engine == 0   ? P::orgStart
                  : engine == 1 ? P::spStart
                  : engine == 2 ? P::txStart
                                : P::muStart,
              b = engine == 0   ? P::spStart
                  : engine == 1 ? P::txStart
                  : engine == 2 ? P::muStart
                                : P::sendStart;
    for (int i = a; i < b; ++i)
        h += p.tele.live[(size_t)i].load() * (1.0f + (float)(i - a) * 0.17f);
    if (engine == 1)
    {
        for (int i = 0; i < 256; ++i)
            h += p.arrays.get (i) * (1 + (float)i * 0.011f);
        if (p.value (P::SpAnimA) > 0)
            h += (float)(Time::getMillisecondCounter() & 0xffff);
    }
    if (engine == 2)
        for (auto& x : p.tele.grains)
            h += x.load() * 3;
    if (h != hash)
    {
        hash = h;
        repaint();
    }
}
void EngineView::paint (Graphics& g)
{
    switch (engine)
    {
    case 0:
        paintWave (g);
        break;
    case 1:
        paintSpectrum (g);
        break;
    case 2:
        paintSample (g);
        break;
    default:
        paintMutation (g);
        break;
    }
}
void EngineView::paintWave (Graphics& g)
{
    const auto* t = p.table ((int)p.value (P::T1));
    const auto r = getLocalBounds().toFloat().reduced (large ? 18.0f : 6.0f, large ? 14.0f : 4.0f);
    if (t == nullptr)
        return;
    const Colour c = skin (forest).accent;
    const float pos = p.tele.live[P::Pos1].load();
    const int n = large ? 40 : 14, cur = jlimit (0, t->numFrames - 1, (int)(pos * (float)(t->numFrames - 1) + 0.5f));
    const float dx = r.getWidth() * 0.22f, dy = r.getHeight() * 0.46f, w = r.getWidth() - dx,
                amp = r.getHeight() * (editFrame ? 0.45f : 0.24f);
    const int step = large ? 6 : 16;
    auto draw = [&] (int f, float z, Colour col, float th)
    {
        Path q;
        const float ox = r.getX() + dx * z, oy = editFrame ? r.getCentreY() : r.getBottom() - amp - dy * z;
        for (int i = 0; i <= 2048; i += step)
        {
            const float x = ox + w * (float)i / 2048, y = oy - amp * t->source[(size_t)f][(size_t)(i & 2047)];
            if (i == 0)
                q.startNewSubPath (x, y);
            else
                q.lineTo (x, y);
        }
        g.setColour (col);
        g.strokePath (q, PathStrokeType (th));
    };
    if (! editFrame)
        for (int k = n - 1; k >= 0; --k)
        {
            const float z = (float)k / (float)(n - 1);
            draw ((int)(z * (float)(t->numFrames - 1)), z,
                  c.interpolatedWith (skin (forest).second, z).withAlpha (0.42f - 0.26f * z), 1.0f);
        }
    if (editFrame && stroke.size() == 2048 && (isMouseButtonDown() || p.busy()))
    {
        Path q;
        for (int i = 0; i < 2048; i += 4)
        {
            const float x = r.getX() + w * (float)i / 2048, y = r.getCentreY() - amp * stroke[(size_t)i];
            if (i == 0)
                q.startNewSubPath (x, y);
            else
                q.lineTo (x, y);
        }
        g.setColour (cream);
        g.strokePath (q, PathStrokeType (2.2f));
    }
    else
        draw (cur, editFrame ? 0.0f : pos, cream, large ? 2.2f : 1.8f);
    if (large)
    {
        g.setColour (cream.withAlpha (0.9f));
        g.setFont (font (14, 1));
        g.drawText (t->name, r.toNearestInt(), Justification::topLeft);
        g.setFont (font (13));
        g.setColour (cream.withAlpha (0.7f));
        g.drawText ("Frame " + String (cur + 1) + " / " + String (t->numFrames) +
                        (editFrame ? "   draw on the waveform" : "   drag to scan"),
                    r.toNearestInt().withTrimmedTop (18), Justification::topLeft);
    }
}
void EngineView::paintSpectrum (Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (large ? 0.0f : 8.0f, large ? 0.0f : 6.0f);
    std::vector<float> v;
    for (int i = 0; i < P::kNumVoiceParams; ++i)
        v.push_back (p.tele.live[(size_t)i].load (std::memory_order_relaxed));
    Arr::Table a;
    p.arrays.copyTo (a);
    const auto& s = skin (signal);
    const float t = (float)(Time::getMillisecondCounter() % 1000000) * 0.001f * v[P::SpAnimR];
    float pk = 1e-4f, amp[64], rat[64];
    for (int k = 0; k < 64; ++k)
    {
        rat[k] = SpectralEngine::partialRatio (v.data(), a, k);
        amp[k] = SpectralEngine::partialAmp (v.data(), a, k, 130.8f * rat[k] + v[P::SpShift], t);
        pk = jmax (pk, amp[k]);
    }
    for (int k = 0; k < 64; ++k)
    {
        const float hz = std::fabs (130.8f * rat[k] + v[P::SpShift]),
                    x = r.getX() + r.getWidth() * jlimit (0.0f, 1.0f, std::log2 (jmax (hz, 40.0f) / 60) / 7.8f),
                    h = std::pow (amp[k] / pk, 0.45f) * r.getHeight() * 0.96f;
        if (amp[k] < 1e-4f)
            continue;
        const Colour c = (k & 1) ? s.second : s.accent;
        g.setGradientFill (
            ColourGradient (c.withAlpha (0.95f), x, r.getBottom() - h, c.withAlpha (0.12f), x, r.getBottom(), false));
        g.fillRect (x - (large ? 1.6f : 1.1f), r.getBottom() - h, large ? 3.2f : 2.2f, h);
    }
}
void EngineView::paintSample (Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (large ? 18.0f : 6.0f, large ? 14.0f : 4.0f);
    const int si = (int)p.value (P::TxSample);
    const auto* s = p.sample (si);
    const auto& k = skin (cashmere);
    const float st = p.value (P::TxStart), en = p.value (P::TxEnd);
    if (s == nullptr)
    {
        g.setColour (cream.withAlpha (0.85f));
        g.setFont (font (large ? 16.0f : 13.0f));
        const String e = si >= 6 ? p.userSample[si - 6].error : String();
        g.drawFittedText (e.isNotEmpty() ? "Missing: " + p.userSample[si - 6].name + " - press Import to relink"
                          : si >= 6      ? "Drop a WAV or AIFF here, or press Import"
                                         : "Building sample...",
                          getLocalBounds().reduced (10), Justification::centred, 2);
        return;
    }
    const int bars = large ? 256 : 88;
    const float w = r.getWidth() / (float)bars;
    for (int i = 0; i < bars; ++i)
    {
        const float x = (float)i / (float)bars;
        float v = 0;
        for (int q = i * 512 / bars; q < (i + 1) * 512 / bars; ++q)
            v = jmax (v, s->peaks[(size_t)q]);
        const bool in = x >= jmin (st, en) && x <= jmax (st, en);
        g.setColour (k.accent.withAlpha (in ? 0.75f : 0.2f));
        const float h = jmax (1.0f, v * r.getHeight() * 0.92f);
        g.fillRect (r.getX() + (float)i * w, r.getCentreY() - h * 0.5f, jmax (1.0f, w - (large ? 1.2f : 0.8f)), h);
    }
    for (auto& gr : p.tele.grains)
    {
        const float x = gr.load();
        if (x < 0)
            continue;
        const float d = large ? 13.0f : 6.0f;
        const auto c = Point<float> (r.getX() + x * r.getWidth(),
                                     r.getCentreY() + ((float)((&gr - p.tele.grains.data()) % 7) - 3) * r.getHeight() * 0.11f);
        g.setColour (k.second.withAlpha (0.75f));
        g.fillEllipse (Rectangle<float> (d, d).withCentre (c));
        g.setColour (cream.withAlpha (0.7f));
        g.drawEllipse (Rectangle<float> (d, d).withCentre (c), 0.8f);
    }
    if (large)
    {
        const float px = r.getX() + (st + (en - st) * p.tele.live[P::TxPos].load()) * r.getWidth();
        g.setColour (cream);
        g.fillRect (px - 0.8f, r.getY(), 1.6f, r.getHeight());
        for (float x : { st, en })
        {
            g.setColour (k.second);
            g.fillRect (r.getX() + x * r.getWidth() - 1, r.getY(), 2.0f, r.getHeight());
        }
        g.setColour (cream);
        g.setFont (font (14, 1));
        g.drawText (s->name, r.toNearestInt(), Justification::topLeft);
        g.setFont (font (13));
        g.setColour (cream.withAlpha (0.75f));
        g.drawText (String (s->length / s->sampleRate, 2) + " s    root " + String (s->rootHz, 1) + " Hz",
                    r.toNearestInt().withTrimmedTop (18), Justification::topLeft);
    }
}
void EngineView::paintMutation (Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (large ? 18.0f : 6.0f, large ? 14.0f : 6.0f);
    std::vector<float> v;
    for (int i = 0; i < P::kNumVoiceParams; ++i)
        v.push_back (p.tele.live[(size_t)i].load (std::memory_order_relaxed));
    const int n = large ? 700 : 220;
    std::vector<float> d ((size_t)n);
    const auto& s = skin (ember);
    const float base = v[P::MuInt];
    for (int k = large ? 6 : 3; k >= 0; --k)
    {
        v[P::MuInt] = jmin (1.0f, base + (float)k * 0.07f);
        MutationEngine::drawCycle (v.data(), d.data(), n);
        Path q;
        for (int i = 0; i < n; ++i)
        {
            const float x = r.getX() + r.getWidth() * (float)i / (float)(n - 1),
                        y = r.getCentreY() - (float)k * r.getHeight() * 0.03f -
                            jlimit (-1.5f, 1.5f, d[(size_t)i]) * r.getHeight() * 0.27f;
            if (i == 0)
                q.startNewSubPath (x, y);
            else
                q.lineTo (x, y);
        }
        g.setColour (k == 0 ? cream : s.accent.interpolatedWith (s.second, (float)k / 6).withAlpha (0.55f - 0.07f * (float)k));
        g.strokePath (q, PathStrokeType (k == 0 ? (large ? 2.2f : 1.8f) : 1.0f));
    }
    if (large)
    {
        g.setColour (cream.withAlpha (0.9f));
        g.setFont (font (14, 1));
        g.drawText (P::mutationNames[(int)v[P::MuAlgo]], r.toNearestInt(), Justification::topLeft);
        g.setFont (font (13));
        g.setColour (cream.withAlpha (0.75f));
        g.drawText ("Drag: intensity up / down, seed left / right", r.toNearestInt().withTrimmedTop (18), Justification::topLeft);
    }
}
void EngineView::drawInto (const MouseEvent& e, bool first)
{
    const auto r = getLocalBounds().toFloat().reduced (18, 14);
    const float w = r.getWidth() * 0.78f, amp = r.getHeight() * 0.45f;
    const float x = jlimit (0.0f, 2047.0f, (e.position.x - r.getX()) / w * 2048),
                y = jlimit (-1.0f, 1.0f, (r.getCentreY() - e.position.y) / amp);
    if (first)
    {
        const auto* t = p.table ((int)p.value (P::T1));
        if (t == nullptr)
            return;
        stroke = t->source[(size_t)(p.value (P::Pos1) * (float)(t->numFrames - 1) + 0.5f)];
        last = { x, y };
    }
    if (stroke.size() != 2048)
        return;
    const int a = (int)jmin (last.x, x), b = (int)jmax (last.x, x);
    for (int i = a; i <= b; ++i)
        stroke[(size_t)i] = b == a ? y : lerp (last.y, y, std::fabs ((float)i - last.x) / jmax (1.0f, std::fabs (x - last.x)));
    last = { x, y };
    repaint();
}
void EngineView::mouseDown (const MouseEvent& e)
{
    last = e.position;
    if (engine == 0 && editFrame)
    {
        drawInto (e, true);
        return;
    }
    if (! large)
        return;
    if (engine == 2)
    {
        const auto r = getLocalBounds().toFloat().reduced (18, 14);
        const float x = (e.position.x - r.getX()) / r.getWidth();
        drag = std::fabs (x - p.value (P::TxStart)) < 0.012f ? P::TxStart
               : std::fabs (x - p.value (P::TxEnd)) < 0.012f ? P::TxEnd
                                                             : P::TxPos;
        mouseDrag (e);
    }
}
void EngineView::mouseDrag (const MouseEvent& e)
{
    if (engine == 0 && editFrame)
    {
        if (e.getDistanceFromDragStart() > 0)
            drawInto (e, false);
        return;
    }
    if (! large)
        return;
    const auto d = e.position - last;
    last = e.position;
    if (engine == 0)
        p.setValue (P::Pos1, jlimit (0.0f, 1.0f, p.value (P::Pos1) - d.y / (float)getHeight() + d.x / (float)getWidth()));
    if (engine == 2)
    {
        const auto r = getLocalBounds().toFloat().reduced (18, 14);
        float x = jlimit (0.0f, 1.0f, (e.position.x - r.getX()) / r.getWidth());
        if (drag == P::TxPos)
        {
            const float a = p.value (P::TxStart), b = p.value (P::TxEnd);
            x = jlimit (0.0f, 1.0f, (x - a) / jmax (0.001f, b - a));
        }
        if (drag >= 0)
            p.setValue (drag, x);
    }
    if (engine == 3)
    {
        p.setValue (P::MuInt, jlimit (0.0f, 1.0f, p.value (P::MuInt) - d.y / (float)getHeight()));
        p.setValue (P::MuSeed, jlimit (0.0f, 100.0f, p.value (P::MuSeed) + d.x * 0.02f));
    }
}
void EngineView::mouseUp (const MouseEvent&)
{
    drag = -1;
    if (engine != 0 || ! editFrame || stroke.size() != 2048)
        return;
    const auto* t = p.table ((int)p.value (P::T1));
    if (t == nullptr)
        return;
    auto f = std::make_shared<Wavetable::Frames> (t->source);
    const int cur = (int)(p.value (P::Pos1) * (float)(t->numFrames - 1) + 0.5f);
    for (int k = std::max (0, cur - editSpread); k <= std::min (t->numFrames - 1, cur + editSpread); ++k)
    {
        const float w = editSpread == 0 ? 1.0f : 0.5f + 0.5f * std::cos (kPi * (float)(k - cur) / (float)(editSpread + 1));
        for (size_t i = 0; i < 2048; ++i)
            (*f)[(size_t)k][i] = lerp ((*f)[(size_t)k][i], stroke[i], w);
    }
    auto& q = p;
    const int slot = editSlot;
    const String n = t->name.endsWith (" edit") ? t->name : t->name + " edit";
    p.enqueue (
        [&q, slot, f, n]
        {
            q.setUserTable (slot, *f, n, true);
            q.setStatus ("Edited table is in User " + String (slot + 1));
        });
    p.setValue (P::T1, (float)(14 + slot)); // rebuilt with new mip levels off the GUI thread
}
// ------------------------------------------------------------------ RoutingView
RoutingView::RoutingView (EwsProcessor& q) : p (q)
{
    setTitle ("Routing editor");
}
Point<float> RoutingView::node (int i) const
{
    const float w = (float)getWidth(), h = (float)getHeight();
    static const float x[] = { 0.13f, 0.40f, 0.13f, 0.40f }, y[] = { 0.25f, 0.25f, 0.75f, 0.75f };
    const float sx[] = { 0.12f, 0.33f, 0.54f, 0.75f };
    return (int)p.value (P::RouteMode) == 1 ? Point<float> (w * sx[i], h * 0.5f) : Point<float> (w * x[i] * 1.35f, h * y[i]);
}
Point<float> RoutingView::mid (int a, int b) const
{
    const auto u = node (a), v = node (b);
    const auto d = v - u;
    const float l = jmax (1.0f, std::sqrt (d.x * d.x + d.y * d.y));
    return (u + v) * 0.5f + Point<float> (-d.y, d.x) / l * 9.0f;
}
int RoutingView::nodeAt (Point<float> q) const
{
    for (int i = 0; i < 4; ++i)
        if (node (i).getDistanceFrom (q) < 17)
            return i;
    return -1;
}
bool RoutingView::edgeAt (Point<float> q, int& a, int& b) const
{
    for (a = 0; a < 4; ++a)
        for (b = 0; b < 4; ++b)
            if (a != b && p.value (P::send (a, b)) > 0.001f && mid (a, b).getDistanceFrom (q) < 10)
                return true;
    return false;
}
void RoutingView::paint (Graphics& g)
{
    std::vector<float> v;
    for (int i = 0; i < P::kNumVoiceParams; ++i)
        v.push_back (p.value (i));
    v.resize ((size_t)P::kNum);
    v[P::RouteMode] = p.value (P::RouteMode);
    const auto plan = RoutingPlan::resolve (v.data(), (int)p.value (P::RouteMode), p.value (P::RouteFb) > 0.5f);
    const int ph[] = { forest, signal, cashmere, ember };
    const auto out = Point<float> ((float)getWidth() - 20, (float)getHeight() * 0.5f);
    const bool hybrid = (int)v[P::RouteMode] == 2;
    for (int a = 0; a < 4; ++a)
        if (plan.out[a])
        {
            Path l;
            l.startNewSubPath (node (a));
            const auto u = node (a);
            l.cubicTo (u.x + 50, u.y, out.x - 45, out.y, out.x, out.y);
            g.setColour (skin (ph[a]).accent.withAlpha (0.55f));
            g.strokePath (l, PathStrokeType (1.6f));
        }
    for (int a = 0; a < 4; ++a)
        for (int b = 0; b < 4; ++b)
            if (a != b)
            {
                const bool rej = hybrid && plan.rejected[a][b] && plan.fb[a][b] <= 0, loop = hybrid && plan.fb[a][b] > 0;
                const float s = rej || loop ? p.value (P::send (a, b)) : plan.send[a][b];
                if (s <= 0)
                    continue;
                const auto m = mid (a, b);
                Path l;
                l.startNewSubPath (node (a));
                l.quadraticTo (m, node (b));
                const Colour c = rej ? Colour (0xffd64a24) : loop ? cream : skin (ph[a]).accent;
                g.setColour (c.withAlpha (rej ? 0.7f : 0.95f));
                if (rej || loop)
                {
                    const float dash[] = { 4, 4 };
                    PathStrokeType (1.4f).createDashedStroke (l, l, dash, 2);
                    g.fillPath (l);
                }
                else
                    g.strokePath (l, PathStrokeType (1.2f + 2.2f * s));
                if (hybrid)
                {
                    g.setColour (ink);
                    g.fillEllipse (Rectangle<float> (17, 17).withCentre (m));
                    g.setColour (c);
                    g.drawEllipse (Rectangle<float> (17, 17).withCentre (m), 1.2f);
                    g.setColour (cream);
                    g.setFont (font (10.5f, 1));
                    g.drawText (rej ? "x" : loop ? "fb" : String (roundToInt (s * 100)),
                                Rectangle<float> (22, 14).withCentre (m).toNearestInt(), Justification::centred, false);
                }
            }
    if (from >= 0)
    {
        g.setColour (cream);
        g.drawLine ({ node (from), pos }, 1.4f);
    }
    for (int i = 0; i < 4; ++i)
    {
        const auto c = Rectangle<float> (28, 28).withCentre (node (i));
        const bool on = v[(size_t)P::e (i, P::On)] > 0.5f;
        g.setColour (ink);
        g.fillEllipse (c.expanded (1.5f));
        g.setColour (on ? skin (ph[i]).accent : Colour (0xff3a3e41));
        g.fillEllipse (c);
        g.setColour (on ? ink : muted);
        g.setFont (font (14, 1));
        g.drawText (String (i + 1), c.toNearestInt(), Justification::centred, false);
    }
    g.setColour (cream);
    g.setFont (font (12.5f, 1));
    g.fillEllipse (Rectangle<float> (9, 9).withCentre (out));
    g.drawText ("OUT", Rectangle<float> (34, 14).withCentre (out.translated (0, 15)).toNearestInt(), Justification::centred,
                false);
}
void RoutingView::mouseDown (const MouseEvent& e)
{
    from = ea = -1;
    pos = e.position;
    if ((int)p.value (P::RouteMode) != 2)
    {
        p.setStatus ("Choose Hybrid routing to draw connections");
        return;
    }
    int a, b;
    if (edgeAt (pos, a, b))
    {
        ea = a;
        eb = b;
        v0 = p.value (P::send (a, b));
    }
    else
        from = nodeAt (pos);
}
void RoutingView::mouseDrag (const MouseEvent& e)
{
    pos = e.position;
    if (ea >= 0)
        p.setValue (P::send (ea, eb), jlimit (0.01f, 1.0f, v0 - (float)e.getDistanceFromDragStartY() / 120));
    repaint();
}
void RoutingView::mouseUp (const MouseEvent& e)
{
    if (from >= 0)
    {
        const int t = nodeAt (e.position);
        if (t >= 0 && t != from)
        {
            p.setValue (P::send (from, t), 0.7f);
            std::vector<float> v;
            for (int i = 0; i < P::kNum; ++i)
                v.push_back (p.value (i));
            v[(size_t)P::send (from, t)] = 0.7f;
            if (RoutingPlan::resolve (v.data(), 2, false).rejected[from][t] && p.value (P::RouteFb) < 0.5f)
            {
                p.setValue (P::send (from, t), 0);
                p.setStatus ("That connection closes a loop. Turn on Feedback to allow it.");
            }
        }
    }
    from = ea = -1;
    repaint();
}
void RoutingView::mouseDoubleClick (const MouseEvent& e)
{
    int a, b;
    if (edgeAt (e.position, a, b))
        p.setValue (P::send (a, b), 0);
    else if (const int n = nodeAt (e.position); n >= 0)
        p.setValue (P::e (n, P::Out), p.value (P::e (n, P::Out)) > 0.5f ? 0.0f : 1.0f);
}
// ------------------------------------------------------------------ Meter, XY
void Meter::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    auto bar = [&] (Rectangle<float> b, float v, const String& n)
    {
        g.setColour (ink);
        g.fillRoundedRectangle (b, 2);
        const float db = jlimit (0.0f, 1.0f, (Decibels::gainToDecibels (v, -60.0f) + 60) / 60);
        auto f = b.reduced (1.5f);
        f = f.withTop (f.getBottom() - f.getHeight() * db);
        g.setGradientFill (
            ColourGradient (Colour (0xffd64a24), 0, b.getY(), Colour (0xff4d8f98), 0, b.getY() + b.getHeight() * 0.5f, false));
        g.fillRect (f);
        g.setColour (cream.withAlpha (0.8f));
        g.setFont (font (11.5f));
        g.drawText (n, Rectangle<float> (b.getX() - 6, b.getBottom() + 1, b.getWidth() + 12, 13).toNearestInt(),
                    Justification::centred, false);
    };
    r.removeFromBottom (14);
    const float w = r.getWidth() / 3;
    bar (r.removeFromLeft (w).reduced (3, 0), p.tele.peakL, "L");
    bar (r.removeFromLeft (w).reduced (3, 0), p.tele.peakR, "R");
    bar (r.reduced (3, 0), p.tele.rms, "RMS");
}
void XYPad::paint (Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    glass (g, r, arc, 0, 0.42f, 6);
    g.setColour (Colours::white.withAlpha (0.07f));
    for (int i = 1; i < 4; ++i)
    {
        g.drawVerticalLine (roundToInt (r.getWidth() * (float)i / 4), 2, r.getBottom() - 2);
        g.drawHorizontalLine (roundToInt (r.getHeight() * (float)i / 4), 2, r.getRight() - 2);
    }
    const float x = p.tele.morphX, y = p.tele.morphY, px = p.value (P::MorphX), py = p.value (P::MorphY);
    const Point<float> pt (r.getWidth() * x, r.getHeight() * y);
    const float w[] = { (1 - x) * (1 - y), x * (1 - y), (1 - x) * y, x * y };
    const Point<float> cor[] = {
        { 26, 26 }, { r.getWidth() - 26, 26 }, { 26, r.getHeight() - 26 }, { r.getWidth() - 26, r.getHeight() - 26 }
    };
    const bool on = p.value (P::MorphOn) > 0.5f;
    for (int i = 0; i < 4; ++i)
    {
        const bool f = p.scenes[i].filled;
        const Colour c = skin (arc).accent;
        if (on && f)
        {
            g.setColour (c.withAlpha (0.12f + 0.5f * w[i]));
            g.drawLine ({ cor[i], pt }, 1.0f + 3 * w[i]);
        }
        g.setColour (ink);
        g.fillEllipse (Rectangle<float> (34, 34).withCentre (cor[i]));
        g.setColour (f ? c.withAlpha (0.35f + 0.65f * w[i]) : Colour (0xff3a3e41));
        g.fillEllipse (Rectangle<float> (30, 30).withCentre (cor[i]));
        g.setColour (f ? ink : muted);
        g.setFont (font (16, 1));
        g.drawText (String::charToString ((juce_wchar)('A' + i)), Rectangle<float> (30, 30).withCentre (cor[i]).toNearestInt(),
                    Justification::centred, false);
    }
    g.setColour (cream.withAlpha (0.35f));
    g.drawEllipse (Rectangle<float> (22, 22).withCentre ({ r.getWidth() * px, r.getHeight() * py }), 1.2f);
    g.setColour (on ? cream : muted);
    g.fillEllipse (Rectangle<float> (14, 14).withCentre (pt));
    if (! on)
    {
        g.setFont (font (14));
        g.setColour (cream.withAlpha (0.8f));
        g.drawText ("Morph is off", getLocalBounds().withTrimmedTop (getHeight() - 60), Justification::centred, false);
    }
}
void XYPad::mouseDown (const MouseEvent& e)
{
    p.param (P::MorphX)->beginChangeGesture();
    p.param (P::MorphY)->beginChangeGesture();
    if (p.value (P::MorphOn) < 0.5f && (p.scenes[0].filled || p.scenes[1].filled || p.scenes[2].filled || p.scenes[3].filled))
        p.setValue (P::MorphOn, 1);
    mouseDrag (e);
}
void XYPad::mouseDrag (const MouseEvent& e)
{
    p.param (P::MorphX)->setValueNotifyingHost (jlimit (0.0f, 1.0f, e.position.x / (float)getWidth()));
    p.param (P::MorphY)->setValueNotifyingHost (jlimit (0.0f, 1.0f, e.position.y / (float)getHeight()));
}
void XYPad::mouseUp (const MouseEvent&)
{
    p.param (P::MorphX)->endChangeGesture();
    p.param (P::MorphY)->endChangeGesture();
}
} // namespace Ui
