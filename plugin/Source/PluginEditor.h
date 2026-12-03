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
class PresetBar;
class ViewPopup;
class AdvancedPanel;
class ToggleBtn;
class LowCutSlider;
class GateFader;
class Slot;
class MeterBar;
class BiSlider;
class Readout;
class Spectrum;
class ModeSwitch;
class DeltaBtn;
class PowerToggle;
class PageTabs;
class FxSend;

// Fixed-size logical canvas that the editor scales to fit (dynamic resizing).
struct Content final : juce::Component
{
    std::function<void (juce::Graphics&)> onPaint;
    std::function<void()> onResize;
    std::function<void (const juce::MouseEvent&)> onMouseDown;
    void paint (juce::Graphics& g) override { if (onPaint) onPaint (g); }
    void resized() override { if (onResize) onResize(); }
    void mouseDown (const juce::MouseEvent& e) override { if (onMouseDown) onMouseDown (e); }
};
} // namespace ui

class SmplLvlEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit SmplLvlEditor (SmplLvlProcessor&);
    ~SmplLvlEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    const ui::Theme& theme() const { return th; }
    void setView (bool light, float hue);
    bool isLight() const { return light; }
    float getHue() const { return hue; }

    SmplLvlProcessor& proc;

private:
    void timerCallback() override;
    void layoutSize();
    void paintContent (juce::Graphics&);
    void layoutContent();
    int baseHeight() const;

    ui::Content content;
    float scale = 1.0f;
    bool ready = false;
    ui::Theme th;
    bool light = false;
    float hue = 350.0f;
    std::unique_ptr<juce::PropertiesFile> prefs;

    std::unique_ptr<ui::IconButton> viewBtn, bypassBtn, cogBtn, matchBtn;
    std::unique_ptr<ui::TrimMeter> inMeter, outMeter;
    std::unique_ptr<ui::Spectrum> spectrum;
    std::unique_ptr<ui::MeterBar> gateMeter, levelMeter, deessMeter, compMeter;
    std::unique_ptr<ui::BiSlider> eqLo, eqMid, eqHi, eqAir;
    std::unique_ptr<ui::Readout> levelRead, eqRead;
    std::unique_ptr<ui::LowCutSlider> lowCut;
    std::unique_ptr<ui::GateFader> gate, compF, satF;
    std::unique_ptr<ui::Knob> level, shape, deessAmt, deessThr, satTrim, satMix;
    std::unique_ptr<ui::ModeSwitch> gateSel, toneSel, satSel, compSel, eqSel, deessMode, airSel;
    std::array<std::unique_ptr<ui::DeltaBtn>, smpl::kNumModules> deltaBtns;
    std::array<std::unique_ptr<ui::PowerToggle>, smpl::kNumModules> powerBtns;
    void refreshGrey();
    std::unique_ptr<ui::IconButton> deltaBtn;
    std::unique_ptr<ui::PresetBar> presetBar;
    std::unique_ptr<juce::ParameterAttachment> deltaAtt;
    int deltaVal = 0;
    std::array<std::unique_ptr<ui::Slot>, smpl::kNumModules> slots;   // indexed by smpl::Module id
    smpl::Order order = smpl::kDefaultOrder;
    int dragId = -1;
    int focusModule() const;   // module under the mouse (or being adjusted) -> spectrum zoom
    double tonalDb (double f) const;
    void layoutSlots (bool animate);
    void dragSlot (int id, float x);
    std::unique_ptr<ui::AdvancedPanel> advanced;
    std::unique_ptr<ui::ViewPopup> viewPopup;
    std::unique_ptr<juce::ParameterAttachment> bypassAtt, matchAtt;
    bool matched = false;
    bool bypassed = false;

    // FX page (MIX | FX tabs); the MIX page gets a send strip with each FX amount
    std::unique_ptr<ui::PageTabs> pageTabs;
    static constexpr int kNumFx = 4;   // STEREO, DIMENSION, DELAY, REVERB (only STEREO is built so far)
    std::array<std::unique_ptr<ui::Slot>, kNumFx> fxSlots;
    std::array<std::unique_ptr<ui::FxSend>, kNumFx> fxSends;
    std::unique_ptr<ui::GateFader> stereoF;
    std::unique_ptr<ui::PowerToggle> stereoPower;
    std::vector<std::unique_ptr<ui::Readout>> fxLabels;
    int page = 0;
    void setPage (int p);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SmplLvlEditor)
};
