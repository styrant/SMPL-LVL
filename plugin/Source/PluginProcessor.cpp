#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

AudioProcessorValueTreeState::ParameterLayout SmplLvlProcessor::createLayout()
{
    using P = AudioParameterFloat;
    using A = AudioParameterFloatAttributes;
    auto db = [] (float v, int) { return (v > 0 ? "+" : "") + String (v, 1) + " dB"; };
    auto pct = [] (float v, int) { return v < 0.5f ? String ("OFF") : String (roundToInt (v)) + "%"; };

    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    p.push_back (std::make_unique<P> (ParameterID { ids::inGain, 1 }, "Input Gain", NormalisableRange<float> (-24, 24, 0.1f), 0.0f, A().withStringFromValueFunction (db)));
    p.push_back (std::make_unique<P> (ParameterID { ids::outGain, 1 }, "Output Gain", NormalisableRange<float> (-24, 24, 0.1f), 0.0f, A().withStringFromValueFunction (db)));
    p.push_back (std::make_unique<P> (ParameterID { ids::level, 1 }, "Level", NormalisableRange<float> (0, 100, 0.1f), 50.0f,
                                      A().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + "%"; })));
    p.push_back (std::make_unique<P> (ParameterID { ids::gate, 1 }, "Gate", NormalisableRange<float> (-80, -20, 0.1f), -80.0f,
                                      A().withStringFromValueFunction ([] (float v, int) { return v <= -79.5f ? String ("OFF") : String (roundToInt (v)) + " dB"; })));
    p.push_back (std::make_unique<P> (ParameterID { ids::lowCut, 1 }, "Low Cut", NormalisableRange<float> (0, 1), 0.0f,
                                      A().withStringFromValueFunction ([] (float v, int) { const auto hz = lowCutHzFromNorm (v); return hz <= 0 ? String ("OFF") : String (roundToInt (hz)) + " Hz"; })));
    p.push_back (std::make_unique<P> (ParameterID { ids::shape, 1 }, "Shape", NormalisableRange<float> (0, 100, 0.1f), 0.0f, A().withStringFromValueFunction (pct)));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ids::tone, 1 }, "Shape Target", StringArray { "Brown", "Pink", "White", "Vocal" }, 1));
    p.push_back (std::make_unique<P> (ParameterID { ids::target, 1 }, "Target", NormalisableRange<float> (-30, -6, 0.5f), -18.0f, A().withStringFromValueFunction (db)));
    p.push_back (std::make_unique<P> (ParameterID { ids::shapeSpeed, 1 }, "Shape Speed", NormalisableRange<float> (100, 2000, 10), 400.0f,
                                      A().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " ms"; })));
    p.push_back (std::make_unique<P> (ParameterID { ids::shapeRange, 1 }, "Shape Range", NormalisableRange<float> (2, 12, 0.5f), 6.0f,
                                      A().withStringFromValueFunction ([] (float v, int) { return String::charToString (0xb1) + String (v, 1) + " dB"; })));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ids::shapeDynamic, 1 }, "Shape Dynamic", false));
    auto hzText = [] (float v, int) { return v >= 1000 ? String (v / 1000, 1) + " kHz" : String (roundToInt (v)) + " Hz"; };
    NormalisableRange<float> loR (20, 2000), hiR (1000, 20000);
    loR.setSkewForCentre (200); hiR.setSkewForCentre (5000);
    p.push_back (std::make_unique<P> (ParameterID { ids::shapeLo, 1 }, "Shape Low Limit", loR, 20.0f, A().withStringFromValueFunction (hzText)));
    p.push_back (std::make_unique<P> (ParameterID { ids::shapeHi, 1 }, "Shape High Limit", hiR, 20000.0f, A().withStringFromValueFunction (hzText)));
    p.push_back (std::make_unique<P> (ParameterID { ids::comp, 1 }, "Comp", NormalisableRange<float> (0, 40, 0.1f), 0.0f,
                                      A().withStringFromValueFunction ([] (float v, int) { return v < 0.05f ? String ("OFF") : String (v, 1); })));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ids::compAuto, 1 }, "Comp Auto Gain", true));
    p.push_back (std::make_unique<P> (ParameterID { ids::deess, 1 }, "De-Ess", NormalisableRange<float> (0, 100, 0.1f), 0.0f, A().withStringFromValueFunction (pct)));
    p.push_back (std::make_unique<P> (ParameterID { ids::deessThresh, 1 }, "De-Ess Threshold", NormalisableRange<float> (-60, 0, 0.1f), -35.0f,
                                      A().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; })));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ids::deessSmart, 1 }, "De-Ess Smart", true));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ids::bypass, 1 }, "Bypass", false));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ids::matchBypass, 1 }, "Matched Bypass", false));
    return { p.begin(), p.end() };
}

SmplLvlProcessor::SmplLvlProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", AudioChannelSet::stereo(), true)
                          .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "SMPL_LVL", createLayout())
{
    raw = { apvts.getRawParameterValue (ids::inGain), apvts.getRawParameterValue (ids::outGain),
            apvts.getRawParameterValue (ids::level), apvts.getRawParameterValue (ids::gate),
            apvts.getRawParameterValue (ids::lowCut),
            apvts.getRawParameterValue (ids::shape), apvts.getRawParameterValue (ids::tone),
            apvts.getRawParameterValue (ids::target), apvts.getRawParameterValue (ids::shapeSpeed),
            apvts.getRawParameterValue (ids::shapeRange), apvts.getRawParameterValue (ids::shapeDynamic), apvts.getRawParameterValue (ids::shapeLo), apvts.getRawParameterValue (ids::shapeHi),
            apvts.getRawParameterValue (ids::comp), apvts.getRawParameterValue (ids::compAuto),
            apvts.getRawParameterValue (ids::deess), apvts.getRawParameterValue (ids::deessThresh), apvts.getRawParameterValue (ids::deessSmart),
            apvts.getRawParameterValue (ids::bypass), apvts.getRawParameterValue (ids::matchBypass) };
}

void SmplLvlProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
    setLatencySamples (engine.latency());
}

bool SmplLvlProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != AudioChannelSet::mono() && out != AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void SmplLvlProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&) { run (buffer, false); }
void SmplLvlProcessor::processBlockBypassed (AudioBuffer<float>& buffer, MidiBuffer&) { run (buffer, true); }

void SmplLvlProcessor::run (AudioBuffer<float>& buffer, bool forceBypass)
{
    ScopedNoDenormals noDenormals;
    for (auto i = getTotalNumInputChannels(); i < getTotalNumOutputChannels(); ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    smpl::Params p;
    p.inGainDb = raw.inGain->load();
    p.outGainDb = raw.outGain->load();
    p.amount = raw.level->load() / 100.0f;
    p.gateDb = raw.gate->load();
    p.lowCutHz = lowCutHzFromNorm (raw.lowCut->load());
    p.order = unpack (orderPacked.load());
    p.shape = raw.shape->load() / 100.0f;
    p.tone = (int) raw.tone->load();
    p.targetDb = raw.target->load();
    p.shapeSpeedS = raw.shapeSpeed->load() / 1000.0f;
    p.shapeRangeDb = raw.shapeRange->load();
    p.shapeDynamic = raw.shapeDynamic->load() > 0.5f;
    p.shapeLoHz = raw.shapeLo->load();
    p.shapeHiHz = raw.shapeHi->load();
    p.compDb = raw.comp->load();
    p.compAutoGain = raw.compAuto->load() > 0.5f;
    p.bypass = forceBypass || raw.bypass->load() > 0.5f;
    p.deessAmount = raw.deess->load() / 100.0f;
    p.deessThreshDb = raw.deessThresh->load();
    p.deessSmart = raw.deessSmart->load() > 0.5f;
    p.matchedBypass = raw.matchBypass->load() > 0.5f;

    engine.process (buffer.getArrayOfWritePointers(), getTotalNumOutputChannels(), buffer.getNumSamples(), p);
}

void SmplLvlProcessor::getStateInformation (MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void SmplLvlProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (ValueTree::fromXml (*xml));
            loadOrderFromState();
        }
}

smpl::Order SmplLvlProcessor::getOrder() const { return unpack (orderPacked.load()); }

void SmplLvlProcessor::setOrder (const smpl::Order& o)
{
    if (! smpl::Engine::validOrder (o)) return;
    orderPacked = pack (o);
    String s;
    for (int id : o) s << id << ",";
    apvts.state.setProperty ("order", s.dropLastCharacters (1), nullptr);
}

void SmplLvlProcessor::loadOrderFromState()
{
    auto t = StringArray::fromTokens (apvts.state.getProperty ("order", "").toString(), ",", "");
    if (t.size() == 5) t.insert (jmax (0, t.indexOf ("4")), "5");   // sessions from before the de-esser: put it before COMP
    smpl::Order o = smpl::kDefaultOrder;
    if (t.size() == smpl::kNumModules) for (int k = 0; k < smpl::kNumModules; ++k) o[(size_t) k] = t[k].getIntValue();
    if (smpl::Engine::validOrder (o)) orderPacked = pack (o);
}

AudioProcessorEditor* SmplLvlProcessor::createEditor() { return new SmplLvlEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SmplLvlProcessor(); }
