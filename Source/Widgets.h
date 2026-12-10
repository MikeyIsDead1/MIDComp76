#pragma once
#include "Crayon.h"
#include "PluginProcessor.h"

// Header-only widgets for the MIDComp76 editor. Everything is drawn wobbly, like MIDDrum / MIDEsser.
namespace widgets
{
using namespace crayon;

//==============================================================================
/** toolbar buttons that carry a drawn icon instead of text */
class IconButton : public juce::Button
{
public:
    enum Icon { Undo, Redo, Prev, Next, Menu };
    IconButton (Icon i, juce::Colour c) : juce::Button (""), icon (i), colour (c) {}

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        const auto r = getLocalBounds().toFloat().reduced (2.0f);
        auto box = wobblyRect (r, seedOf (this), 1.3f);
        const float alpha = isEnabled() ? 1.0f : 0.4f;
        g.setColour ((down ? colour.darker (0.2f) : highlighted ? colour.brighter (0.15f) : colour).withAlpha (alpha));
        g.fillPath (box);
        scribble (g, box, ink.withAlpha (alpha), 2.2f);

        const P c = r.getCentre();
        const float s = juce::jmin (r.getWidth(), r.getHeight()) * 0.28f;
        juce::Path ic;
        auto head = [&ic] (P tip, float dx, float s2)   // arrow head pointing in direction dx
        {
            ic.startNewSubPath (tip.x - dx * s2 * 0.9f, tip.y - s2 * 0.8f);
            ic.lineTo (tip);
            ic.lineTo (tip.x - dx * s2 * 0.9f, tip.y + s2 * 0.8f);
        };

        switch (icon)
        {
            case Prev: ic.startNewSubPath (c.x + s, c.y); ic.lineTo (c.x - s, c.y); head ({ c.x - s, c.y }, -1.0f, s); break;
            case Next: ic.startNewSubPath (c.x - s, c.y); ic.lineTo (c.x + s, c.y); head ({ c.x + s, c.y }, 1.0f, s); break;
            case Undo:
            case Redo:
            {
                const float f = icon == Undo ? 1.0f : -1.0f;   // mirror for redo
                ic.startNewSubPath (c.x - f * s, c.y + s * 0.1f);
                ic.quadraticTo (c.x - f * s * 0.2f, c.y - s * 1.4f, c.x + f * s, c.y + s * 0.5f);
                head ({ c.x - f * s, c.y + s * 0.1f }, -f * 1.0f, s * 0.9f);
                break;
            }
            case Menu:
                for (int k = -1; k <= 1; ++k)
                {
                    ic.startNewSubPath (c.x - s, c.y + (float) k * s * 0.7f);
                    ic.lineTo (c.x + s, c.y + (float) k * s * 0.7f);
                }
                break;
        }
        scribble (g, ic, ink.withAlpha (alpha), 2.6f);
    }

private:
    Icon icon;
    juce::Colour colour;
};

//==============================================================================
/** on/off button bound to a bool parameter; the label changes with the value (e.g. Split / Wide) */
class FlipButton : public juce::Component
{
public:
    FlipButton (juce::RangedAudioParameter& p, juce::UndoManager* um, juce::String onText, juce::String offText, juce::Colour col)
        : onT (std::move (onText)), offT (std::move (offText)), colour (col),
          att (p, [this] (float v) { value = v > 0.5f; repaint(); }, um)
    {
        att.sendInitialUpdate();
    }

    void paint (juce::Graphics& g) override
    {
        auto box = wobblyRect (getLocalBounds().toFloat().reduced (3.0f), seedOf (this), 1.5f);
        g.setColour (colour.withAlpha (hover ? 0.95f : 0.8f));
        g.fillPath (box);
        scribble (g, box, ink, 2.6f);
        g.setColour (ink);
        g.setFont (font (18.0f));
        g.drawText (value ? onT : offT, getLocalBounds(), juce::Justification::centred, false);
    }
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { hover = false; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (contains (e.getPosition())) att.setValueAsCompleteGesture (value ? 0.0f : 1.0f);
    }

private:
    juce::String onT, offT;
    juce::Colour colour;
    bool value = false, hover = false;
    juce::ParameterAttachment att;
};


//==============================================================================
/** A crayon knob with a printed scale (1-7 or 0-10), name and a small value readout. */
class Knob : public juce::Component, public juce::SettableTooltipClient
{
public:
    struct Tick { float value; juce::String text; };

    Knob (juce::RangedAudioParameter& p, juce::UndoManager* um, juce::String name, std::vector<Tick> scale,
          std::function<juce::String (float)> readoutFn, juce::Colour c)
        : param (p), label (std::move (name)), ticks (std::move (scale)), readout (std::move (readoutFn)), colour (c),
          att (p, [this] (float v) { value = v; repaint(); }, um)
    {
        defaultValue = p.convertFrom0to1 (p.getDefaultValue());
        att.sendInitialUpdate();
    }

    void paint (juce::Graphics& g) override
    {
        const float w = (float) getWidth(), h = (float) getHeight();
        const float ringR = juce::jmin (w * 0.5f - 2.0f, (h - 52.0f) * 0.5f);
        const P c (w * 0.5f, ringR + 4.0f);
        const float knobR = ringR * 0.60f;
        const float norm = param.convertTo0to1 (value);

        // printed scale
        g.setFont (font (juce::jlimit (11.0f, 16.0f, ringR * 0.2f)));
        for (auto& t : ticks)
        {
            const float a = angleFor (param.convertTo0to1 (t.value));
            const P dir (std::sin (a), -std::cos (a));
            g.setColour (ink.withAlpha (0.8f));
            g.drawLine (c.x + dir.x * (knobR + 6.0f), c.y + dir.y * (knobR + 6.0f), c.x + dir.x * (knobR + 13.0f), c.y + dir.y * (knobR + 13.0f), 2.0f);
            const P tp = c + dir * (ringR - 2.0f);
            g.setColour (ink);
            g.drawText (t.text, juce::Rectangle<float> (24.0f, 16.0f).withCentre (tp), juce::Justification::centred, false);
        }

        // the knob
        auto blob = wobblyEllipse (juce::Rectangle<float> (knobR * 2.0f, knobR * 2.0f).withCentre (c), seedOf (this), 2.2f);
        g.setColour (colour.withAlpha (0.55f));
        g.fillPath (blob);
        hatch (g, blob, colour.darker (0.25f).withAlpha (0.7f), seedOf (this) + 1, 7.0f);
        scribble (g, blob, ink, 3.2f);

        const float a = angleFor (norm);
        const P dir (std::sin (a), -std::cos (a));
        scribble (g, wobblyLine (c + dir * (knobR * 0.18f), c + dir * (knobR * 0.92f), seedOf (this) + 2, 0.7f), ink, 4.2f);
        g.setColour (ink);
        g.fillEllipse (c.x - 4.0f, c.y - 4.0f, 8.0f, 8.0f);

        // name + readout
        wonkyText (g, label, w * 0.5f, c.y + ringR + 4.0f, 22.0f, ink, seedOf (this) + 5, true);
        g.setColour (ink.withAlpha (0.7f));
        g.setFont (font (12.0f, false));
        g.drawText (readout ? readout (value) : juce::String(), juce::Rectangle<int> (0, (int) (c.y + ringR + 28.0f), (int) w, 16), juce::Justification::centred, false);
    }

    void mouseDown (const juce::MouseEvent&) override { dragStart = param.convertTo0to1 (value); att.beginGesture(); }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        const float sens = e.mods.isShiftDown() ? 1000.0f : 220.0f;
        att.setValueAsPartOfGesture (param.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, dragStart + (float) (e.getMouseDownY() - e.y) / sens)));
    }
    void mouseUp (const juce::MouseEvent&) override { att.endGesture(); }
    void mouseDoubleClick (const juce::MouseEvent&) override { att.setValueAsCompleteGesture (defaultValue); }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wd) override
    {
        const float step = e.mods.isShiftDown() ? 0.005f : 0.025f;
        att.setValueAsCompleteGesture (param.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, param.convertTo0to1 (value) + (wd.deltaY > 0 ? step : -step))));
    }

private:
    static float angleFor (float norm01) { return juce::degreesToRadians (-135.0f + 270.0f * norm01); }

    juce::RangedAudioParameter& param;
    juce::String label;
    std::vector<Tick> ticks;
    std::function<juce::String (float)> readout;
    juce::Colour colour;
    float value = 0.0f, dragStart = 0.0f, defaultValue = 0.0f;
    juce::ParameterAttachment att;
};

//==============================================================================
/** push button bound to one index of a choice parameter (ratio buttons, meter selector). Shift-click picks shiftIndex. */
class IndexButton : public juce::Component, public juce::SettableTooltipClient
{
public:
    IndexButton (juce::RangedAudioParameter& p, juce::UndoManager* um, int idx, juce::String text, juce::Colour litColour, int shiftIdx = -1)
        : index (idx), shiftIndex (shiftIdx), label (std::move (text)), colour (litColour),
          att (p, [this] (float v) { on = (int) std::lround (v) == index; repaint(); }, um)
    {
        att.sendInitialUpdate();
    }

    void paint (juce::Graphics& g) override
    {
        auto box = wobblyRect (getLocalBounds().toFloat().reduced (3.0f), seedOf (this), 1.4f);
        g.setColour (on ? colour : (hover ? paper.darker (0.04f) : paper.brighter (0.2f)));
        g.fillPath (box);
        scribble (g, box, ink, 2.6f);
        if (on) hatch (g, box, ink.withAlpha (0.18f), seedOf (this) + 1, 6.0f);
        g.setColour (ink);
        g.setFont (font (juce::jmin (20.0f, (float) getHeight() * 0.55f)));
        g.drawText (label, getLocalBounds(), juce::Justification::centred, false);
    }
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { hover = false; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! contains (e.getPosition())) return;
        const int target = (e.mods.isShiftDown() && shiftIndex >= 0) ? shiftIndex : index;
        att.setValueAsCompleteGesture ((float) target);
    }

private:
    int index, shiftIndex;
    juce::String label;
    juce::Colour colour;
    bool on = false, hover = false;
    juce::ParameterAttachment att;
};

//==============================================================================
/** The illuminated VU meter. needle01 is the needle position along the scale (0 = left stop, 1 = right stop). */
class VUMeter : public juce::Component
{
public:
    /** where a VU reading sits on a standard VU scale: 0 VU at ~71%, +3 VU at the right stop */
    static float positionForVu (float vu) { return juce::jlimit (0.0f, 1.0f, 0.7079f * std::pow (10.0f, vu / 20.0f)); }

    void setNeedle (float position01, const juce::String& modeText)
    {
        if (std::abs (position01 - needle) > 0.002f || modeText != mode) { needle = position01; mode = modeText; repaint(); }
    }

    void paint (juce::Graphics& g) override
    {
        const auto bounds = getLocalBounds().toFloat().reduced (3.0f);
        auto frame = wobblyRect (bounds, seedOf (this), 2.0f);

        // lit face
        g.setColour (juce::Colour (0xfffff0a8));
        g.fillPath (frame);
        hatch (g, frame, juce::Colour (0xffe8c75a).withAlpha (0.45f), seedOf (this) + 1, 10.0f);

        const float w = bounds.getWidth(), h = bounds.getHeight();
        const P pivot (bounds.getCentreX(), bounds.getBottom() - h * 0.06f);
        const float R = juce::jmin (h * 0.74f, w * 0.47f);
        auto angleOf = [] (float f) { return juce::degreesToRadians (-45.0f + 90.0f * f); };
        auto pt = [&] (float f, float r) { const float a = angleOf (f); return P (pivot.x + r * std::sin (a), pivot.y - r * std::cos (a)); };

        g.saveState();
        g.reduceClipRegion (frame, juce::AffineTransform());

        // scale arc: black up to 0 VU, red above
        juce::Path arcA, arcB;
        for (int k = 0; k <= 40; ++k)
        {
            const float f = positionForVu (-20.0f) + (positionForVu (0.0f) - positionForVu (-20.0f)) * (float) k / 40.0f;
            auto p = pt (f, R);
            if (k == 0) arcA.startNewSubPath (p); else arcA.lineTo (p);
        }
        for (int k = 0; k <= 12; ++k)
        {
            const float f = positionForVu (0.0f) + (1.0f - positionForVu (0.0f)) * (float) k / 12.0f;
            auto p = pt (f, R);
            if (k == 0) arcB.startNewSubPath (p); else arcB.lineTo (p);
        }
        scribble (g, arcA, ink, 2.4f);
        scribble (g, arcB, juce::Colour (0xffd8281c), 5.0f);

        // marks + numbers
        static const int marks[] = { -20, -10, -7, -5, -3, 0, 1, 2, 3 };
        g.setFont (font (juce::jlimit (11.0f, 15.0f, R * 0.09f)));
        for (int vu : marks)
        {
            const float f = positionForVu ((float) vu);
            const bool red = vu >= 0;
            g.setColour (red ? juce::Colour (0xffd8281c) : ink);
            g.drawLine (pt (f, R - 8.0f).x, pt (f, R - 8.0f).y, pt (f, R + 7.0f).x, pt (f, R + 7.0f).y, 2.0f);
            const auto tp = pt (f, R - 22.0f);
            g.drawText (vu > 0 ? "+" + juce::String (vu) : juce::String (vu), juce::Rectangle<float> (30.0f, 16.0f).withCentre (tp), juce::Justification::centred, false);
        }

        // labels
        wonkyText (g, "VU", bounds.getCentreX(), bounds.getBottom() - h * 0.40f, 30.0f, ink.withAlpha (0.85f), seedOf (this) + 7, true);
        g.setColour (ink.withAlpha (0.7f));
        g.setFont (font (14.0f));
        g.drawText (mode, juce::Rectangle<int> ((int) bounds.getX() + 12, (int) bounds.getY() + 8, 80, 18), juce::Justification::centredLeft, false);

        // needle
        const P tip = pt (juce::jlimit (0.0f, 1.0f, needle), R + 4.0f);
        scribble (g, wobblyLine (pivot, tip, seedOf (this) + 9, 0.5f), juce::Colour (0xff1a1613), 3.4f);
        g.setColour (ink);
        g.fillEllipse (pivot.x - 9.0f, pivot.y - 9.0f, 18.0f, 18.0f);
        g.restoreState();

        scribble (g, frame, ink, 4.0f);
    }

private:
    float needle = 0.0f;
    juce::String mode;
};

//==============================================================================
/** the preset name bar: shows "A: Default Preset" and opens the preset list when clicked */
class PresetBar : public juce::Component
{
public:
    std::function<void()> onClick;
    void setText (const juce::String& t) { if (t != text) { text = t; repaint(); } }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced (3.0f);
        auto box = wobblyRect (r, seedOf (this), 1.4f);
        g.setColour (hover ? paper.brighter (0.5f) : paper.brighter (0.3f));
        g.fillPath (box);
        scribble (g, box, ink, 2.6f);

        g.setColour (ink);
        g.setFont (font (20.0f));
        g.drawText (text, getLocalBounds().reduced (30, 0), juce::Justification::centred, true);

        juce::Path t;
        const float tx = r.getRight() - 20.0f, ty = r.getCentreY();
        t.addTriangle (tx - 8.0f, ty - 5.0f, tx + 8.0f, ty - 5.0f, tx, ty + 6.0f);
        g.fillPath (t);
    }
    void mouseEnter (const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override  { hover = false; repaint(); }
    void mouseUp (const juce::MouseEvent& e) override { if (contains (e.getPosition()) && onClick) onClick(); }

private:
    juce::String text;
    bool hover = false;
};
} // namespace widgets
