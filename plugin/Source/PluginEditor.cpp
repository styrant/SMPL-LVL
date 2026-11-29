#include "PluginEditor.h"

using namespace juce;

namespace ui
{

// ---------------------------------------------------------------- theme
Theme Theme::make (bool light, float hue)
{
    Theme t;
    const float h = hue / 360.0f;
    if (! light)
    {
        t.bg = Colour (0xff121316); t.panel = Colour (0xff1b1d22); t.edge = Colour (0xff2a2d34); t.ink = Colour (0xffe8e9ec);
        t.dim = Colour (0xff8a8f99); t.ok = Colour (0xff4dd6a0); t.warn = Colour (0xffffc04d); t.well = Colour (0xff0d0e11);
        t.ctl = Colour (0xff262931); t.seg = Colour (0xff1f2127); t.sub = Colour (0xff15171b);
        t.knobA = Colour (0xff30333b); t.knobB = Colour (0xff1a1c21); t.mark = Colours::white.withAlpha (0.6f); t.ledOff = Colour (0xff333333);
        t.acc = Colour::fromHSL (h, 1.0f, 0.65f, 1.0f);
    }
    else
    {
        t.bg = Colour (0xffe6e8ec); t.panel = Colour (0xfff7f8fa); t.edge = Colour (0xffd3d6dd); t.ink = Colour (0xff1b1d22);
        t.dim = Colour (0xff6b7080); t.ok = Colour (0xff23a877); t.warn = Colour (0xffd9961a); t.well = Colours::white;
        t.ctl = Colour (0xffeceef2); t.seg = Colour (0xffeceef2); t.sub = Colour (0xfff0f1f4);
        t.knobA = Colours::white; t.knobB = Colour (0xffdde0e6); t.mark = Colour (0xff1b1d22).withAlpha (0.55f); t.ledOff = Colour (0xffc9ccd3);
        t.acc = Colour::fromHSL (h, 0.85f, 0.52f, 1.0f);
    }
    t.onAcc = Colours::white;
    return t;
}

static Font uiFont (float size, bool bold = false) { return Font (FontOptions (size, bold ? Font::bold : Font::plain)); }

static float levelPos (float db) { return jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f); }

// Base for components that draw with the editor's theme
struct Themed
{
    explicit Themed (SmplLvlEditor& e) : ed (e) {}
    const Theme& th() const { return ed.theme(); }
    SmplLvlEditor& ed;
};

// ---------------------------------------------------------------- knob with optional sticky detents
class Knob final : public Component, Themed
{
public:
    using Fmt = std::function<String (float norm)>;

    Knob (SmplLvlEditor& e, RangedAudioParameter& p, String lbl, bool isBig, Fmt f, std::vector<float> det = {})
        : Themed (e), param (p), label (std::move (lbl)), big (isBig), fmt (std::move (f)), detents (std::move (det)),
          att (p, [this] (float v) { norm = param.convertTo0to1 (v); repaint(); }, nullptr)
    {
        att.sendInitialUpdate();
        setRepaintsOnMouseActivity (false);
    }

    std::function<bool()> ledOn;   // shows an LED next to the label when set
    float hold = 0.05f;            // extra drag travel per detent

    int knobSize() const { return big ? 128 : 74; }

    void paint (Graphics& g) override
    {
        const float s = (float) knobSize();
        const auto r = Rectangle<float> ((getWidth() - s) / 2.0f, 9.0f, s, s);
        const auto c = r.getCentre();
        const float stroke = big ? 6.0f : 4.0f, rad = s / 2 + 4;

        // body
        g.setGradientFill (ColourGradient (th().knobA, c.x, r.getY() + s * 0.35f, th().knobB, c.x, r.getBottom() + s * 0.2f, true));
        g.fillEllipse (r);
        g.setColour (th().edge);
        g.drawEllipse (r, 1.0f);

        // arcs
        const float a0 = -MathConstants<float>::pi * 0.75f, a1 = MathConstants<float>::pi * 0.75f;
        Path bgArc; bgArc.addCentredArc (c.x, c.y, rad, rad, 0, a0, a1, true);
        g.setColour (th().edge);
        g.strokePath (bgArc, PathStrokeType (stroke, PathStrokeType::curved, PathStrokeType::rounded));
        if (norm > 0.002f)
        {
            Path fg; fg.addCentredArc (c.x, c.y, rad, rad, 0, a0, a0 + (a1 - a0) * norm, true);
            g.setColour (th().acc);
            g.strokePath (fg, PathStrokeType (stroke, PathStrokeType::curved, PathStrokeType::rounded));
        }
        // detent ticks
        g.setColour (th().dim);
        for (auto d : detents)
        {
            const float a = a0 + (a1 - a0) * d;
            const Point<float> dir (std::sin (a), -std::cos (a));
            g.drawLine (Line<float> (c + dir * (rad + 5), c + dir * (rad + 9)), 1.5f);
        }

        // value
        g.setColour (th().ink);
        g.setFont (uiFont (big ? 26.0f : 13.0f, true));
        g.drawText (fmt (norm), r, Justification::centred);

        // label (+ optional LED)
        auto lr = Rectangle<float> (0, r.getBottom() + 10, (float) getWidth(), 14);
        g.setFont (uiFont (11.0f));
        const auto text = label.toUpperCase();
        const float tw = GlyphArrangement::getStringWidth (g.getCurrentFont(), text) + 2.0f * text.length();
        float tx = lr.getCentreX() - tw / 2;
        if (ledOn)
        {
            const bool on = ledOn();
            tx += 7;
            auto led = Rectangle<float> (tx - 14, lr.getCentreY() - 4, 8, 8);
            if (on) { g.setColour (th().warn.withAlpha (0.4f)); g.fillEllipse (led.expanded (2)); }
            g.setColour (on ? th().warn : th().ledOff);
            g.fillEllipse (led);
        }
        g.setColour (th().dim);
        drawSpaced (g, text, tx, lr.getY(), lr.getHeight());
    }

    static void drawSpaced (Graphics& g, const String& t, float x, float y, float h)
    {
        for (auto ch : t)
        {
            const String s = String::charToString (ch);
            const float w = GlyphArrangement::getStringWidth (g.getCurrentFont(), s);
            g.drawText (s, Rectangle<float> (x, y, w + 1, h), Justification::centredLeft, false);
            x += w + 2.0f;
        }
    }

    void mouseDown (const MouseEvent& e) override
    {
        att.beginGesture();
        dragging = true;
        y0 = e.position.y;
        raw0 = toRaw (norm);
    }

    void mouseDrag (const MouseEvent& e) override
    {
        if (! dragging) return;
        const float sens = e.mods.isShiftDown() ? 600.0f : 200.0f;
        setNorm (toVal (raw0 + (y0 - e.position.y) / sens), false);
    }

    void mouseUp (const MouseEvent&) override
    {
        if (dragging) att.endGesture();
        dragging = false;
    }

    void mouseDoubleClick (const MouseEvent&) override
    {
        att.setValueAsCompleteGesture (param.convertFrom0to1 (param.getDefaultValue()));
    }

    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w) override
    {
        setNorm (norm + (w.deltaY > 0 ? 0.01f : -0.01f) * (w.isReversed ? -1.0f : 1.0f), true);
    }

private:
    void setNorm (float v, bool complete)
    {
        v = jlimit (0.0f, 1.0f, v);
        const float d = param.convertFrom0to1 (v);
        if (complete) att.setValueAsCompleteGesture (d);
        else att.setValueAsPartOfGesture (d);
    }

    // sticky detents: each detent occupies 'hold' of extra drag travel where the value stays put
    float toVal (float r) const
    {
        float off = 0;
        for (auto d : detents)
        {
            const float s0 = d + off;
            if (r < s0) return r - off;
            if (r <= s0 + hold) return d;
            off += hold;
        }
        return r - off;
    }

    float toRaw (float v) const
    {
        int n = 0;
        for (auto d : detents)
        {
            if (std::abs (v - d) < 1e-4f) return v + n * hold + hold / 2;
            if (d < v) ++n;
        }
        return v + n * hold;
    }

    RangedAudioParameter& param;
    String label;
    bool big;
    Fmt fmt;
    std::vector<float> detents;
    ParameterAttachment att;
    float norm = 0, y0 = 0, raw0 = 0;
    bool dragging = false;
};

// ---------------------------------------------------------------- segmented selector (choice or bool param)
class SegButtons final : public Component, Themed
{
public:
    SegButtons (SmplLvlEditor& e, RangedAudioParameter& p, StringArray opts)
        : Themed (e), options (std::move (opts)),
          att (p, [this] (float v) { index = roundToInt (v); repaint(); }, nullptr)
    {
        att.sendInitialUpdate();
    }

    int preferredWidth() const { return options.size() * 44; }

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        Path clip; clip.addRoundedRectangle (r, 6.0f);
        g.saveState();
        g.reduceClipRegion (clip);
        const float w = r.getWidth() / (float) options.size();
        for (int i = 0; i < options.size(); ++i)
        {
            auto b = Rectangle<float> (r.getX() + w * i, r.getY(), w, r.getHeight());
            g.setColour (i == index ? th().acc : th().seg);
            g.fillRect (b);
            g.setColour (i == index ? th().onAcc : th().dim);
            g.setFont (uiFont (10.0f, true));
            g.drawText (options[i], b, Justification::centred);
        }
        g.restoreState();
        g.setColour (th().edge);
        g.drawRoundedRectangle (r, 6.0f, 1.0f);
    }

    void mouseDown (const MouseEvent& e) override
    {
        const int i = jlimit (0, options.size() - 1, (int) (e.position.x / getWidth() * options.size()));
        att.setValueAsCompleteGesture ((float) i);
    }

private:
    StringArray options;
    ParameterAttachment att;
    int index = 0;
};

// ---------------------------------------------------------------- level meter with draggable gain trim
class TrimMeter final : public Component, Themed
{
public:
    TrimMeter (SmplLvlEditor& e, RangedAudioParameter& p, String lbl, bool showGate)
        : Themed (e), param (p), label (std::move (lbl)), gateLine (showGate),
          att (p, [this] (float v) { gainDb = v; repaint(); }, nullptr)
    {
        att.sendInitialUpdate();
        setMouseCursor (MouseCursor::UpDownResizeCursor);
    }

    float levelDb = -120, targetDb = -18, gateDb = -80;

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (th().well);
        g.fillRoundedRectangle (r, 8.0f);

        Path clip; clip.addRoundedRectangle (r, 8.0f);
        g.saveState();
        g.reduceClipRegion (clip);
        const float h = r.getHeight();
        const float lp = levelPos (levelDb);
        if (lp > 0)
        {
            ColourGradient grad (th().ok, 0, r.getBottom(), th().acc, 0, r.getY(), false);
            grad.addColour (0.85, th().warn);
            g.setGradientFill (grad);
            g.fillRect (r.withTop (r.getBottom() - h * lp));
        }
        g.setColour (th().mark);
        g.fillRect (r.getX(), r.getBottom() - h * levelPos (targetDb) - 1, r.getWidth(), 2.0f);
        if (gateLine && gateDb > -80)
        {
            g.setColour (th().warn.withAlpha (0.6f));
            g.fillRect (r.getX(), r.getBottom() - h * levelPos (gateDb), r.getWidth(), 1.0f);
        }

        // trim thumb (-24..+24 dB over the full height)
        const float ty = r.getBottom() - h * (gainDb + 24.0f) / 48.0f;
        g.setColour (th().panel);
        g.fillRoundedRectangle (r.getX(), ty - 2.5f, r.getWidth(), 5.0f, 2.0f);
        g.setColour (hover ? th().acc : th().ink);
        g.fillRoundedRectangle (r.getX(), ty - 1.5f, r.getWidth() - 6, 3.0f, 1.5f);
        Path tri; tri.addTriangle (r.getRight(), ty - 6, r.getRight(), ty + 6, r.getRight() - 7, ty);
        g.fillPath (tri);

        // label
        auto lr = r.removeFromBottom (30);
        g.setColour (th().well);
        g.fillRect (lr);
        g.setColour (th().dim);
        g.setFont (uiFont (10.0f));
        g.drawText (label, lr.removeFromTop (14).translated (0, 3), Justification::centred);
        g.setColour (th().ink);
        g.setFont (uiFont (10.0f, true));
        g.drawText ((gainDb > 0 ? "+" : "") + String (gainDb, 1), lr.translated (0, 1), Justification::centred);
        g.restoreState();

        g.setColour (th().edge);
        g.drawRoundedRectangle (r.expanded (0, 0), 8.0f, 1.0f);
    }

    void mouseEnter (const MouseEvent&) override { hover = true; repaint(); }
    void mouseExit (const MouseEvent&) override { hover = false; repaint(); }

    void mouseDown (const MouseEvent& e) override { att.beginGesture(); y0 = e.position.y; v0 = gainDb; }

    void mouseDrag (const MouseEvent& e) override
    {
        float v = v0 + (y0 - e.position.y) / (float) getHeight() * 48.0f * (e.mods.isShiftDown() ? 0.25f : 1.0f);
        if (std::abs (v) < 0.4f) v = 0;   // small snap at 0 dB
        att.setValueAsPartOfGesture (jlimit (-24.0f, 24.0f, std::round (v * 10) / 10));
    }

    void mouseUp (const MouseEvent&) override { att.endGesture(); }
    void mouseDoubleClick (const MouseEvent&) override { att.setValueAsCompleteGesture (0.0f); }

    void mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w) override
    {
        att.setValueAsCompleteGesture (jlimit (-24.0f, 24.0f, gainDb + (w.deltaY > 0 ? 0.5f : -0.5f)));
    }

private:
    RangedAudioParameter& param;
    String label;
    bool gateLine;
    ParameterAttachment att;
    float gainDb = 0, y0 = 0, v0 = 0;
    bool hover = false;
};

// ---------------------------------------------------------------- gain meter (centre zero, +/-24 dB)
class GainMeter final : public Component, Themed
{
public:
    explicit GainMeter (SmplLvlEditor& e) : Themed (e) {}
    float gainDb = 0;

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (th().well);
        g.fillRoundedRectangle (r, 8.0f);
        const float mid = r.getCentreY(), hh = jmin (r.getHeight() / 2, std::abs (gainDb) / 24.0f * r.getHeight() / 2);
        g.setColour (th().acc);
        g.fillRect (r.getX() + 1, gainDb >= 0 ? mid - hh : mid, r.getWidth() - 2, hh);
        g.setColour (th().mark);
        g.fillRect (r.getX(), mid, r.getWidth(), 1.0f);
        g.setColour (th().dim);
        g.setFont (uiFont (10.0f));
        g.drawText ("GAIN", r.removeFromBottom (18), Justification::centred);
        g.setColour (th().edge);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 8.0f, 1.0f);
    }
};

// ---------------------------------------------------------------- history graph + shaper bands
class Graph final : public Component, Themed
{
public:
    explicit Graph (SmplLvlEditor& e) : Themed (e) {}

    struct Pt { float L, g; bool valid; };
    std::deque<Pt> hist;
    float targetDb = -18, gateDb = -80;
    bool showBands = false;
    std::array<float, 8> bands {};
    std::array<float, 8> bandHz {};
    int numBands = 0;

    void push (Pt p)
    {
        hist.push_back (p);
        const auto maxN = (size_t) jmax (10, getWidth() / 2);
        while (hist.size() > maxN) hist.pop_front();
    }

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (th().well);
        g.fillRoundedRectangle (r, 8.0f);
        const float W = r.getWidth(), H = r.getHeight(), x0 = r.getX(), y0 = r.getY();
        auto yL = [&] (float l) { return y0 + H - (jlimit (-60.0f, 0.0f, l) + 60.0f) / 60.0f * H; };
        auto yG = [&] (float gg) { return y0 + H / 2 - jlimit (-24.0f, 24.0f, gg) / 24.0f * (H / 2); };

        const float dash[] = { 3.0f, 5.0f };
        g.setColour (th().mark.withMultipliedAlpha (0.6f));
        g.drawDashedLine (Line<float> (x0, yL (targetDb), x0 + W, yL (targetDb)), dash, 2, 1.0f);
        if (gateDb > -80)
        {
            g.setColour (th().warn.withAlpha (0.5f));
            g.drawDashedLine (Line<float> (x0, yL (gateDb), x0 + W, yL (gateDb)), dash, 2, 1.0f);
        }

        auto trace = [&] (bool level, Colour col)
        {
            Path p;
            bool pen = false;
            float x = x0;
            for (auto& pt : hist)
            {
                if (! pt.valid) { pen = false; x += 2; continue; }
                const float y = level ? yL (pt.L) : yG (pt.g);
                if (pen) p.lineTo (x, y); else p.startNewSubPath (x, y);
                pen = true;
                x += 2;
            }
            g.setColour (col);
            g.strokePath (p, PathStrokeType (1.5f));
        };
        trace (true, th().dim);
        trace (false, th().acc);

        if (showBands && numBands > 0)
        {
            const float bw = 13, gap = 4, bx = x0 + W - numBands * (bw + gap) - 8, yc = y0 + H - 36, sc = 25.0f / 12.0f;
            g.setColour (th().well.withAlpha (0.85f));
            g.fillRect (bx - 6, yc - 31, numBands * (bw + gap) + 8, 64.0f);
            g.setColour (th().mark.withMultipliedAlpha (0.5f));
            g.drawLine (bx - 2, yc, bx + numBands * (bw + gap), yc, 1.0f);
            g.setFont (uiFont (9.0f));
            for (int i = 0; i < numBands; ++i)
            {
                const float x = bx + i * (bw + gap), h = bands[(size_t) i] * sc;
                g.setColour (h >= 0 ? th().warn : th().ok);
                g.fillRect (x, h >= 0 ? yc - h : yc, bw, std::abs (h));
                const float hz = bandHz[(size_t) i];
                g.setColour (th().dim);
                g.drawText (hz >= 1000 ? String (hz / 1000, 0) + "k" : String ((int) hz), Rectangle<float> (x - 4, yc + 18, bw + 8, 12), Justification::centred);
            }
        }
        g.setColour (th().edge);
        g.drawRoundedRectangle (r, 8.0f, 1.0f);
    }
};

// ---------------------------------------------------------------- round icon button
class IconButton final : public Component, Themed
{
public:
    enum Kind { power, palette, cog };
    IconButton (SmplLvlEditor& e, Kind k) : Themed (e), kind (k) { setMouseCursor (MouseCursor::PointingHandCursor); }
    std::function<void()> onClick;
    bool on = false, accentWhenOn = false;

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1);
        const bool acc = on && accentWhenOn;
        g.setColour (acc ? th().acc : th().ctl);
        g.fillEllipse (r);
        g.setColour (acc ? th().acc : (on ? th().dim : th().edge));
        g.drawEllipse (r, 1.0f);
        g.setColour (acc ? th().onAcc : (on ? th().ink : th().dim));
        const auto c = r.getCentre();
        const PathStrokeType st (1.7f, PathStrokeType::curved, PathStrokeType::rounded);
        Path p;
        if (kind == power)
        {
            p.addCentredArc (c.x, c.y, 5.5f, 5.5f, 0, 0.75f, MathConstants<float>::twoPi - 0.75f, true);
            p.startNewSubPath (c.x, c.y - 7); p.lineTo (c.x, c.y - 1);
            g.strokePath (p, st);
        }
        else if (kind == palette)
        {
            p.addEllipse (c.x - 7, c.y - 7, 14, 14);
            g.strokePath (p, st);
            for (auto d : { Point<float> (-3.5f, 0.5f), Point<float> (-1.5f, -3.5f), Point<float> (2.5f, -3.0f) })
                g.fillEllipse (c.x + d.x - 1.2f, c.y + d.y - 1.2f, 2.4f, 2.4f);
            g.fillEllipse (c.x + 1.0f, c.y + 1.5f, 3.5f, 3.5f);
        }
        else
        {
            for (int i = 0; i < 8; ++i)
            {
                const float a = MathConstants<float>::twoPi * i / 8;
                p.startNewSubPath (c + Point<float> (std::sin (a), -std::cos (a)) * 5.0f);
                p.lineTo (c + Point<float> (std::sin (a), -std::cos (a)) * 7.5f);
            }
            p.addEllipse (c.x - 5, c.y - 5, 10, 10);
            g.strokePath (p, PathStrokeType (1.8f));
            g.drawEllipse (c.x - 2, c.y - 2, 4, 4, 1.4f);
        }
    }

    void mouseUp (const MouseEvent& e) override
    {
        if (onClick && getLocalBounds().contains (e.getPosition())) onClick();
    }

private:
    Kind kind;
};

// ---------------------------------------------------------------- horizontal parameter slider (advanced panel)
class HSlider final : public Component, Themed
{
public:
    HSlider (SmplLvlEditor& e, RangedAudioParameter& p, String lbl)
        : Themed (e), param (p), label (std::move (lbl)),
          att (p, [this] (float v) { value = v; repaint(); }, nullptr)
    {
        att.sendInitialUpdate();
    }

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        auto top = r.removeFromTop (16);
        g.setFont (uiFont (12.0f));
        g.setColour (th().dim);
        g.drawText (label, top, Justification::centredLeft);
        g.setColour (th().ink);
        g.setFont (uiFont (12.0f, true));
        g.drawText (param.getCurrentValueAsText(), top, Justification::centredRight);
        track = r.withSizeKeepingCentre (r.getWidth() - 12, 4).withY (r.getCentreY());
        const float n = param.convertTo0to1 (value);
        g.setColour (th().edge);
        g.fillRoundedRectangle (track, 2);
        g.setColour (th().acc);
        g.fillRoundedRectangle (track.withWidth (track.getWidth() * n), 2);
        g.fillEllipse (track.getX() + track.getWidth() * n - 7, track.getCentreY() - 7, 14, 14);
    }

    void mouseDown (const MouseEvent& e) override { att.beginGesture(); set (e, false); }
    void mouseDrag (const MouseEvent& e) override { set (e, false); }
    void mouseUp (const MouseEvent&) override { att.endGesture(); }
    void mouseDoubleClick (const MouseEvent&) override { att.setValueAsCompleteGesture (param.convertFrom0to1 (param.getDefaultValue())); }

private:
    void set (const MouseEvent& e, bool)
    {
        const float n = jlimit (0.0f, 1.0f, (e.position.x - track.getX()) / jmax (1.0f, track.getWidth()));
        att.setValueAsPartOfGesture (param.convertFrom0to1 (n));
    }

    RangedAudioParameter& param;
    String label;
    ParameterAttachment att;
    float value = 0;
    Rectangle<float> track;
};

// ---------------------------------------------------------------- advanced panel (behind the cog)
class AdvancedPanel final : public Component, Themed
{
public:
    AdvancedPanel (SmplLvlEditor& e, AudioProcessorValueTreeState& s)
        : Themed (e),
          target (e, *s.getParameter (ids::target), "Target"),
          speed (e, *s.getParameter (ids::shapeSpeed), "Shape speed"),
          range (e, *s.getParameter (ids::shapeRange), "Shape range"),
          mode (e, *s.getParameter (ids::shapeDynamic), StringArray { "STATIC", "DYNAMIC" })
    {
        addAndMakeVisible (mode);
        addAndMakeVisible (target);
        addAndMakeVisible (speed);
        addAndMakeVisible (range);
    }

    float gainDb = 0, inputDb = -120;

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (th().sub);
        g.fillRoundedRectangle (r, 10);
        g.setColour (th().edge);
        g.drawRoundedRectangle (r, 10, 1);
        auto c = colRect (0).toFloat();
        auto row = [&] (const String& k, const String& v, Rectangle<float> rr)
        {
            g.setFont (uiFont (12.0f)); g.setColour (th().dim); g.drawText (k, rr, Justification::centredLeft);
            g.setFont (uiFont (12.0f, true)); g.setColour (th().ink); g.drawText (v, rr, Justification::centredRight);
        };
        row ("Gain", (gainDb > 0 ? "+" : "") + String (gainDb, 1) + " dB", c.removeFromTop (18));
        row ("Input", inputDb < -100 ? String ("-inf") : String (inputDb, 1) + " dB", c.removeFromTop (18));
        g.setFont (uiFont (12.0f)); g.setColour (th().dim);
        g.drawText ("Shape mode", colRect (4).toFloat().removeFromTop (16), Justification::centredLeft);
    }

    void resized() override
    {
        target.setBounds (colRect (1));
        speed.setBounds (colRect (2));
        range.setBounds (colRect (3));
        mode.setBounds (colRect (4).withTrimmedTop (20).withHeight (20));
    }

private:
    Rectangle<int> colRect (int i) const
    {
        auto r = getLocalBounds().reduced (14, 12);
        const int w = (r.getWidth() - 4 * 16) / 5;
        return Rectangle<int> (r.getX() + i * (w + 16), r.getY(), w, 38);
    }

    HSlider target, speed, range;
    SegButtons mode;
};

// ---------------------------------------------------------------- view settings popup (theme + accent hue)
class ViewPopup final : public Component, Themed
{
public:
    explicit ViewPopup (SmplLvlEditor& e) : Themed (e) {}

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (Colours::black.withAlpha (0.18f));
        g.fillRoundedRectangle (r.translated (0, 3), 10);
        g.setColour (th().panel);
        g.fillRoundedRectangle (r, 10);
        g.setColour (th().edge);
        g.drawRoundedRectangle (r, 10, 1);

        g.setFont (uiFont (12.0f));
        g.setColour (th().dim);
        g.drawText ("Theme", Rectangle<float> (12, 12, 80, 20), Justification::centredLeft);
        g.drawText ("Accent hue", Rectangle<float> (12, 44, 120, 16), Justification::centredLeft);

        // theme seg
        const auto seg = segRect();
        for (int i = 0; i < 2; ++i)
        {
            auto b = seg.withWidth (seg.getWidth() / 2).translated (i * seg.getWidth() / 2, 0);
            const bool sel = (i == 1) == ed.isLight();
            g.setColour (sel ? th().acc : th().seg);
            g.fillRect (b);
            g.setColour (sel ? th().onAcc : th().dim);
            g.setFont (uiFont (10.0f, true));
            g.drawText (i == 0 ? "DARK" : "LIGHT", b, Justification::centred);
        }
        g.setColour (th().edge);
        g.drawRect (seg, 1.0f);

        // hue bar
        const auto hb = hueRect();
        ColourGradient grad (Colour::fromHSV (0.0f, 1.0f, 1.0f, 1.0f), hb.getX(), 0, Colour::fromHSV (0.999f, 1.0f, 1.0f, 1.0f), hb.getRight(), 0, false);
        for (int i = 1; i < 6; ++i) grad.addColour (i / 6.0, Colour::fromHSV (i / 6.0f, 1.0f, 1.0f, 1.0f));
        g.setGradientFill (grad);
        g.fillRoundedRectangle (hb, 5);
        const float x = hb.getX() + hb.getWidth() * ed.getHue() / 360.0f;
        g.setColour (th().acc);
        g.fillEllipse (x - 8, hb.getCentreY() - 8, 16, 16);
        g.setColour (th().ink);
        g.drawEllipse (x - 8, hb.getCentreY() - 8, 16, 16, 2);
    }

    void mouseDown (const MouseEvent& e) override
    {
        const auto seg = segRect();
        if (seg.contains (e.position)) { ed.setView (e.position.x > seg.getCentreX(), ed.getHue()); return; }
        draggingHue = hueRect().expanded (0, 8).contains (e.position);
        mouseDrag (e);
    }

    void mouseDrag (const MouseEvent& e) override
    {
        if (! draggingHue) return;
        const auto hb = hueRect();
        ed.setView (ed.isLight(), jlimit (0.0f, 360.0f, (e.position.x - hb.getX()) / hb.getWidth() * 360.0f));
    }

private:
    Rectangle<float> segRect() const { return { (float) getWidth() - 12 - 100, 12, 100, 20 }; }
    Rectangle<float> hueRect() const { return { 14, 68, (float) getWidth() - 28, 10 }; }
    bool draggingHue = false;
};

} // namespace ui

// ================================================================ editor
static constexpr int kW = 760, kH = 528, kAdvH = 84;
static constexpr float kMinScale = 0.6f, kMaxScale = 2.0f;

SmplLvlEditor::SmplLvlEditor (SmplLvlProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    PropertiesFile::Options o;
    o.applicationName = "SMPL-LVL";
    o.filenameSuffix = "settings";
    o.folderName = "SMPL-LVL";
    o.osxLibrarySubFolder = "Application Support";
   #if JUCE_LINUX
    o.folderName = ".config/SMPL-LVL";
   #endif
    prefs = std::make_unique<PropertiesFile> (o);
    light = prefs->getBoolValue ("light", false);
    hue = (float) prefs->getDoubleValue ("hue", 350.0);
    scale = jlimit (kMinScale, kMaxScale, (float) prefs->getDoubleValue ("scale", 1.0));
    th = ui::Theme::make (light, hue);

    auto& s = proc.apvts;
    using ui::Knob;

    viewBtn = std::make_unique<ui::IconButton> (*this, ui::IconButton::palette);
    bypassBtn = std::make_unique<ui::IconButton> (*this, ui::IconButton::power);
    cogBtn = std::make_unique<ui::IconButton> (*this, ui::IconButton::cog);
    bypassBtn->accentWhenOn = true;

    inMeter = std::make_unique<ui::TrimMeter> (*this, *s.getParameter (ids::inGain), "IN", true);
    outMeter = std::make_unique<ui::TrimMeter> (*this, *s.getParameter (ids::outGain), "OUT", false);
    gainMeter = std::make_unique<ui::GainMeter> (*this);
    graph = std::make_unique<ui::Graph> (*this);

    std::vector<float> lcDetents;
    for (float hz : { 40.0f, 60.0f, 80.0f, 100.0f, 120.0f }) lcDetents.push_back (SmplLvlProcessor::lowCutNormFromHz (hz));
    lowCut = std::make_unique<Knob> (*this, *s.getParameter (ids::lowCut), "Low Cut", false,
                                     [] (float v) { const auto hz = SmplLvlProcessor::lowCutHzFromNorm (v); return hz <= 0 ? String ("OFF") : String (roundToInt (hz)) + "Hz"; },
                                     lcDetents);
    auto* gp = s.getParameter (ids::gate);
    gate = std::make_unique<Knob> (*this, *gp, "Gate", false,
                                   [gp] (float v) { const auto d = gp->convertFrom0to1 (v); return d <= -79.5f ? String ("OFF") : String (roundToInt (d)); });
    gate->ledOn = [this] { return proc.engine.tele.gated.load(); };
    level = std::make_unique<Knob> (*this, *s.getParameter (ids::level), "Level", true,
                                    [] (float v) { return String (roundToInt (v * 100)) + "%"; });
    shape = std::make_unique<Knob> (*this, *s.getParameter (ids::shape), "Shape", false,
                                    [] (float v) { return v < 0.005f ? String ("OFF") : String (roundToInt (v * 100)) + "%"; });
    comp = std::make_unique<Knob> (*this, *s.getParameter (ids::comp), "Comp", false,
                                   [] (float v) { return v < 0.002f ? String ("OFF") : String (roundToInt (v * 40)); });
    comp->ledOn = [this] { return proc.engine.tele.compGr.load() > 1.0f; };
    compAuto = std::make_unique<ui::SegButtons> (*this, *s.getParameter (ids::compAuto), StringArray { "MANUAL", "AUTO" });
    lcMode = std::make_unique<ui::SegButtons> (*this, *s.getParameter (ids::lowCutPost), StringArray { "PRE", "POST" });
    toneSel = std::make_unique<ui::SegButtons> (*this, *s.getParameter (ids::tone), StringArray { "BRN", "PINK", "WHT", "FLAT" });
    advanced = std::make_unique<ui::AdvancedPanel> (*this, s);
    viewPopup = std::make_unique<ui::ViewPopup> (*this);

    for (Component* c : std::initializer_list<Component*> { viewBtn.get(), bypassBtn.get(), cogBtn.get(), inMeter.get(), outMeter.get(),
                                                            gainMeter.get(), graph.get(), lowCut.get(), gate.get(), level.get(), shape.get(), comp.get(),
                                                            lcMode.get(), toneSel.get(), compAuto.get() })
        content.addAndMakeVisible (c);
    content.addChildComponent (advanced.get());
    content.addChildComponent (viewPopup.get());

    content.onPaint = [this] (Graphics& g) { paintContent (g); };
    content.onResize = [this] { layoutContent(); };
    content.onMouseDown = [this] (const MouseEvent&)
    {
        if (viewPopup->isVisible()) { viewPopup->setVisible (false); viewBtn->on = false; viewBtn->repaint(); }
    };
    addAndMakeVisible (content);

    bypassAtt = std::make_unique<ParameterAttachment> (*s.getParameter (ids::bypass),
                                                       [this] (float v) { bypassed = v > 0.5f; bypassBtn->on = bypassed; bypassBtn->repaint(); }, nullptr);
    bypassAtt->sendInitialUpdate();
    bypassBtn->onClick = [this] { bypassAtt->setValueAsCompleteGesture (bypassed ? 0.0f : 1.0f); };
    cogBtn->onClick = [this] { advanced->setVisible (! advanced->isVisible()); cogBtn->on = advanced->isVisible(); layoutSize(); };
    viewBtn->onClick = [this] { viewPopup->setVisible (! viewPopup->isVisible()); viewBtn->on = viewPopup->isVisible(); viewPopup->toFront (false); repaint(); };

    setResizable (true, true);
    ready = true;
    layoutSize();
    startTimerHz (30);
}

SmplLvlEditor::~SmplLvlEditor() { stopTimer(); }

int SmplLvlEditor::baseHeight() const { return kH + (advanced->isVisible() ? kAdvH : 0); }

// Keeps the aspect ratio of the logical layout; the advanced panel changes the base height.
void SmplLvlEditor::layoutSize()
{
    const int bh = baseHeight();
    const float want = scale;   // setResizeLimits may trigger resized() and clamp 'scale'
    content.setSize (kW, bh);
    setResizeLimits (roundToInt (kW * kMinScale), roundToInt (bh * kMinScale), roundToInt (kW * kMaxScale), roundToInt (bh * kMaxScale));
    if (auto* c = getConstrainer()) c->setFixedAspectRatio ((double) kW / bh);
    setSize (roundToInt (kW * want), roundToInt (bh * want));
    resized();
}

void SmplLvlEditor::setView (bool l, float h)
{
    light = l;
    hue = h;
    th = ui::Theme::make (light, hue);
    prefs->setValue ("light", light);
    prefs->setValue ("hue", (double) hue);
    prefs->saveIfNeeded();
    repaint();
    for (auto* c : getChildren()) c->repaint();
    viewPopup->repaint();
}

void SmplLvlEditor::paint (Graphics& g) { g.fillAll (th.bg); }

void SmplLvlEditor::resized()
{
    if (! ready) return;   // ignore resizes during construction, before the saved scale is applied
    scale = jlimit (kMinScale, kMaxScale, (float) getWidth() / (float) kW);
    content.setTransform (AffineTransform::scale (scale));
    if (prefs) { prefs->setValue ("scale", (double) scale); prefs->saveIfNeeded(); }
}

void SmplLvlEditor::paintContent (Graphics& g)
{
    const int W = content.getWidth();
    g.fillAll (th.bg);
    auto r = content.getLocalBounds().toFloat().reduced (8);
    g.setColour (th.panel);
    g.fillRoundedRectangle (r, 14);
    g.setColour (th.edge);
    g.drawRoundedRectangle (r, 14, 1);

    // centred title "SMPL-LVL" with accent dash
    g.setFont (ui::uiFont (22.0f, true));
    const String a = "SMPL", d = "-", b = "LVL";
    auto spaced = [&] (const String& t) { float w = 0; for (auto ch : t) w += GlyphArrangement::getStringWidth (g.getCurrentFont(), String::charToString (ch)) + 3; return w; };
    const float total = spaced (a) + spaced (d) + spaced (b);
    float x = W / 2.0f - total / 2.0f;
    auto draw = [&] (const String& t, Colour c)
    {
        g.setColour (c);
        for (auto ch : t)
        {
            const auto s = String::charToString (ch);
            const float w = GlyphArrangement::getStringWidth (g.getCurrentFont(), s);
            g.drawText (s, Rectangle<float> (x, 22, w + 2, 30), Justification::centredLeft, false);
            x += w + 3;
        }
    };
    draw (a, th.ink); draw (d, th.acc); draw (b, th.ink);
}

void SmplLvlEditor::layoutContent()
{
    const int pad = 26, W = content.getWidth(), H = content.getHeight();
    viewBtn->setBounds (pad, 24, 28, 28);
    bypassBtn->setBounds (W - pad - 28, 24, 28, 28);
    viewPopup->setBounds (pad, 58, 230, 94);

    // meters + graph
    auto row = Rectangle<int> (pad, 66, W - 2 * pad, 260);
    inMeter->setBounds (row.removeFromLeft (44));
    row.removeFromLeft (10);
    outMeter->setBounds (row.removeFromRight (44));
    row.removeFromRight (10);
    gainMeter->setBounds (row.removeFromRight (44));
    row.removeFromRight (10);
    graph->setBounds (row);

    // controls: [LOW CUT  GATE]  LEVEL  [SHAPE]  with LEVEL centred
    const int cy = 336, cx = W / 2;
    const int smallW = 110, bigW = 150, gap = 22;
    level->setBounds (cx - bigW / 2, cy, bigW, 170);
    gate->setBounds (cx - bigW / 2 - gap - smallW, cy, smallW, 120);
    lowCut->setBounds (gate->getX() - gap - smallW, cy, smallW, 120);
    shape->setBounds (cx + bigW / 2 + gap, cy, smallW, 120);
    comp->setBounds (shape->getRight() + gap, cy, smallW, 120);
    lcMode->setBounds (lowCut->getBounds().getCentreX() - 43, cy + 122, 86, 20);
    compAuto->setBounds (comp->getBounds().getCentreX() - 46, cy + 122, 92, 20);
    const int tw = 164;
    toneSel->setBounds (shape->getBounds().getCentreX() - tw / 2, cy + 122, tw, 20);

    advanced->setBounds (pad, kH - 18, W - 2 * pad - 44, kAdvH - 10);
    cogBtn->setBounds (W - pad - 28, H - pad - 28, 28, 28);
}

void SmplLvlEditor::timerCallback()
{
    auto& t = proc.engine.tele;
    auto& s = proc.apvts;
    const float target = s.getRawParameterValue (ids::target)->load();
    const float gateDb = s.getRawParameterValue (ids::gate)->load();
    const bool active = t.inDb.load() > -100;

    inMeter->levelDb = t.inDb; inMeter->targetDb = target; inMeter->gateDb = gateDb;
    outMeter->levelDb = t.outDb; outMeter->targetDb = target;
    gainMeter->gainDb = t.gainDb + t.compGain;
    graph->targetDb = target; graph->gateDb = gateDb;
    graph->push ({ t.detDb.load(), t.gainDb.load() + t.compGain.load(), active && ! bypassed });
    graph->showBands = t.shaperOn.load();
    graph->numBands = t.numBands.load();
    for (int i = 0; i < graph->numBands; ++i) { graph->bands[(size_t) i] = t.band[(size_t) i]; graph->bandHz[(size_t) i] = t.bandHz[(size_t) i]; }
    advanced->gainDb = t.gainDb; advanced->inputDb = t.detDb;

    for (Component* c : std::initializer_list<Component*> { inMeter.get(), outMeter.get(), gainMeter.get(), graph.get(), gate.get(), comp.get() })
        c->repaint();
    if (advanced->isVisible()) advanced->repaint();
}
