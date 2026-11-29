#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <deque>
#include "PluginProcessor.h"

namespace ui
{
struct Theme
{
    juce::Colour bg, panel, edge, ink, dim, ok, warn, well, ctl, seg, sub, knobA, knobB, mark, ledOff, acc, onAcc;
    static Theme make (bool light, float hue);
};

class Knob;
class SegButtons;
class TrimMeter;
class GainMeter;
class Graph;
class IconButton;
class ViewPopup;
class AdvancedPanel;
} // namespace ui

class SmplLvlEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SmplLvlEditor (SmplLvlProcessor&);
    ~SmplLvlEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

    const ui::Theme& theme() const { return th; }
    void setView (bool light, float hue);
    bool isLight() const { return light; }
    float getHue() const { return hue; }

    SmplLvlProcessor& proc;

private:
    void timerCallback() override;
    void layoutSize();

    ui::Theme th;
    bool light = false;
    float hue = 350.0f;
    std::unique_ptr<juce::PropertiesFile> prefs;

    std::unique_ptr<ui::IconButton> viewBtn, bypassBtn, cogBtn;
    std::unique_ptr<ui::TrimMeter> inMeter, outMeter;
    std::unique_ptr<ui::GainMeter> gainMeter;
    std::unique_ptr<ui::Graph> graph;
    std::unique_ptr<ui::Knob> lowCut, gate, level, shape;
    std::unique_ptr<ui::SegButtons> lcMode, toneSel;
    std::unique_ptr<ui::AdvancedPanel> advanced;
    std::unique_ptr<ui::ViewPopup> viewPopup;
    std::unique_ptr<juce::ParameterAttachment> bypassAtt;
    bool bypassed = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SmplLvlEditor)
};
