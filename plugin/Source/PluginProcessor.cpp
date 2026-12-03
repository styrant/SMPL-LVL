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
    p.push_back (std::make_unique<P> (ParameterID { ids::level, 1 }, "Level", NormalisableRange<float> (0, 100, 0.1f), 0.0f,
                                      A().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + "%"; })));
    p.push_back (std::make_unique<P> (ParameterID { ids::gate, 1 }, "Gate", NormalisableRange<float> (-80, -20, 0.1f), -80.0f,
                                      A().withStringFromValueFunction ([] (float v, int) { return v <= -79.5f ? String ("OFF") : String (roundToInt (v)) + " dB"; })));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ids::gateMode, 1 }, "Gate Mode", StringArray { "Smooth", "Hard" }, 0));
    p.push_back (std::make_unique<P> (ParameterID { ids::lowCut, 1 }, "Low Cut", NormalisableRange<float> (0, 1), 0.0f,
                                      A().withStringFromValueFunction ([] (float v, int) { const auto hz = lowCutHzFromNorm (v); return hz <= 0 ? String ("OFF") : String (roundToInt (hz)) + " Hz"; })));
    p.push_back (std::make_unique<P> (ParameterID { ids::shape, 1 }, "Shape", NormalisableRange<float> (0, 100, 0.1f), 0.0f, A().withStringFromValueFunction (pct)));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ids::tone, 1 }, "Shape Target", StringArray { "Brown", "Pink", "White", "Vocal" }, 1));
    p.push_back (std::make_unique<P> (ParameterID { ids::target, 1 }, "Target", NormalisableRange<float> (-30, -6, 0.5f), -18.0f, A().withStringFromValueFunction (db)));
    p.push_back (std::make_unique<P> (ParameterID { ids::shapeSpeed, 1 }, "Shape Speed", NormalisableRange<float> (100, 2000, 10), 400.0f,
                                      A().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + " ms"; })));
    p.push_back (std::make_unique<P> (ParameterID { ids::shapeBoost, 1 }, "Shape Boost Range", NormalisableRange<float> (0, 12, 0.5f), 6.0f,
                                      A().withStringFromValueFunction ([] (float v, int) { return "+" + String (v, 1) + " dB"; })));
    p.push_back (std::make_unique<P> (ParameterID { ids::shapeCut, 1 }, "Shape Cut Range", NormalisableRange<float> (0, 12, 0.5f), 6.0f,
                                      A().withStringFromValueFunction ([] (float v, int) { return String::charToString (0x2212) + String (v, 1) + " dB"; })));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ids::shapeDynamic, 1 }, "Shape Dynamic", false));
    auto hzText = [] (float v, int) { return v >= 1000 ? String (v / 1000, 1) + " kHz" : String (roundToInt (v)) + " Hz"; };
    NormalisableRange<float> loR (20, 2000), hiR (1000, 20000);
    loR.setSkewForCentre (200); hiR.setSkewForCentre (5000);
    p.push_back (std::make_unique<P> (ParameterID { ids::shapeLo, 1 }, "Shape Low Limit", loR, 20.0f, A().withStringFromValueFunction (hzText)));
    p.push_back (std::make_unique<P> (ParameterID { ids::shapeHi, 1 }, "Shape High Limit", hiR, 20000.0f, A().withStringFromValueFunction (hzText)));
    p.push_back (std::make_unique<P> (ParameterID { ids::comp, 1 }, "Comp", NormalisableRange<float> (0, 40, 0.1f), 0.0f,
                                      A().withStringFromValueFunction ([] (float v, int) { return v < 0.05f ? String ("OFF") : String (v, 1); })));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ids::compAuto, 1 }, "Comp Auto Gain", true));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ids::compChar, 1 }, "Comp Character", StringArray { "Classic", "76", "1B", "2B", "XV" }, 0));
    p.push_back (std::make_unique<P> (ParameterID { ids::deess, 1 }, "De-Ess", NormalisableRange<float> (0, 100, 0.1f), 0.0f, A().withStringFromValueFunction (pct)));
    p.push_back (std::make_unique<P> (ParameterID { ids::deessThresh, 1 }, "De-Ess Threshold", NormalisableRange<float> (-60, 0, 0.1f), -35.0f,
                                      A().withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; })));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ids::deessMode, 1 }, "De-Ess Mode", StringArray { "Smart", "Smart 2", "Manual" }, 0));
    auto eqDb = [] (float v, int) { return (v > 0 ? "+" : "") + String (v, 1) + " dB"; };
    auto hz = [] (float v, int) { return v >= 1000 ? String (v / 1000, 1) + " kHz" : String (roundToInt (v)) + " Hz"; };
    for (auto [id, name] : { std::pair<const char*, const char*> { ids::eqLow, "EQ Low" }, { ids::eqMid, "EQ Mid" }, { ids::eqHigh, "EQ High" } })
        p.push_back (std::make_unique<P> (ParameterID { id, 1 }, name, NormalisableRange<float> (-12, 12, 0.1f), 0.0f, A().withStringFromValueFunction (eqDb)));
    { NormalisableRange<float> r (40, 400); r.setSkewForCentre (120);
      p.push_back (std::make_unique<P> (ParameterID { ids::eqLoHz, 1 }, "EQ Low Freq", r, 120.0f, A().withStringFromValueFunction (hz))); }
    { NormalisableRange<float> r (300, 6000); r.setSkewForCentre (1500);
      p.push_back (std::make_unique<P> (ParameterID { ids::eqMidHz, 1 }, "EQ Mid Freq", r, 1500.0f, A().withStringFromValueFunction (hz))); }
    { NormalisableRange<float> r (3000, 18000); r.setSkewForCentre (10000);
      p.push_back (std::make_unique<P> (ParameterID { ids::eqHiHz, 1 }, "EQ High Freq", r, 5500.0f, A().withStringFromValueFunction (hz))); }
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ids::eqChar, 1 }, "EQ Character", StringArray { "Clean", "Smooth", "Vintage" }, 0));
    p.push_back (std::make_unique<P> (ParameterID { ids::eqAir, 1 }, "EQ Air", NormalisableRange<float> (0, 100, 0.5f), 0.0f,
                                      A().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + "%"; })));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ids::airMode, 1 }, "Air Style", StringArray { "Air 1", "Air 2", "Modern", "Vintage" }, 0));
    p.push_back (std::make_unique<P> (ParameterID { ids::sat, 1 }, "Saturation", NormalisableRange<float> (0, 100, 0.1f), 0.0f, A().withStringFromValueFunction (pct)));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ids::satMode, 1 }, "Saturation Mode", StringArray { "Clean", "Even", "Odd", "Crush", "Tube", "Class A", "Model B" }, 0));
    p.push_back (std::make_unique<P> (ParameterID { ids::satTrim, 1 }, "Saturation Trim", NormalisableRange<float> (-12, 12, 0.1f), 0.0f, A().withStringFromValueFunction (eqDb)));
    p.push_back (std::make_unique<P> (ParameterID { ids::satMix, 1 }, "Saturation Mix", NormalisableRange<float> (0, 100, 0.1f), 100.0f, A().withStringFromValueFunction (pct)));
    {
        NormalisableRange<float> fr (20, 20000); fr.setSkewForCentre (630);   // log-like: 630 Hz is the geometric centre of 20 Hz..20 kHz
        auto hz = [] (float v, int) { return v >= 1000 ? String (v / 1000, 1) + " kHz" : String (roundToInt (v)) + " Hz"; };
        p.push_back (std::make_unique<P> (ParameterID { ids::satLo, 1 }, "Saturation Low Limit", fr, 60.0f, A().withStringFromValueFunction (hz)));
        p.push_back (std::make_unique<P> (ParameterID { ids::satHi, 1 }, "Saturation High Limit", fr, 20000.0f, A().withStringFromValueFunction (hz)));
    }
    // Delta listen: index 0 off, 1 whole plugin, 2 + smpl::Module id (order matches the enum)
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ids::delta, 1 }, "Delta",
                 StringArray { "Off", "All", "Low Cut", "Gate", "Level", "Shape", "Comp", "De-Ess", "EQ", "Sat" }, 0));
    {
        static const char* names[] = { "Low Cut On", "Gate On", "Level On", "Shape On", "Comp On", "De-Ess On", "EQ On", "Sat On" };
        for (int id = 0; id < smpl::kNumModules; ++id)
            p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ids::moduleOn (id), 1 }, names[id], true));
    }
    // FX page
    p.push_back (std::make_unique<P> (ParameterID { ids::stereo, 1 }, "Stereo Width", NormalisableRange<float> (0, 100, 0.1f), 50.0f, A().withStringFromValueFunction (pct)));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ids::stereoOn, 1 }, "Stereo On", false));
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
            apvts.getRawParameterValue (ids::level), apvts.getRawParameterValue (ids::gate), apvts.getRawParameterValue (ids::gateMode),
            apvts.getRawParameterValue (ids::lowCut),
            apvts.getRawParameterValue (ids::shape), apvts.getRawParameterValue (ids::tone),
            apvts.getRawParameterValue (ids::target), apvts.getRawParameterValue (ids::shapeSpeed),
            apvts.getRawParameterValue (ids::shapeBoost), apvts.getRawParameterValue (ids::shapeCut), apvts.getRawParameterValue (ids::shapeDynamic), apvts.getRawParameterValue (ids::shapeLo), apvts.getRawParameterValue (ids::shapeHi),
            apvts.getRawParameterValue (ids::comp), apvts.getRawParameterValue (ids::compAuto), apvts.getRawParameterValue (ids::compChar),
            apvts.getRawParameterValue (ids::deess), apvts.getRawParameterValue (ids::deessThresh), apvts.getRawParameterValue (ids::deessMode),
            apvts.getRawParameterValue (ids::bypass), apvts.getRawParameterValue (ids::matchBypass),
            apvts.getRawParameterValue (ids::eqLow), apvts.getRawParameterValue (ids::eqMid), apvts.getRawParameterValue (ids::eqHigh),
            apvts.getRawParameterValue (ids::eqLoHz), apvts.getRawParameterValue (ids::eqMidHz), apvts.getRawParameterValue (ids::eqHiHz), apvts.getRawParameterValue (ids::eqChar),
            apvts.getRawParameterValue (ids::sat), apvts.getRawParameterValue (ids::satMode), apvts.getRawParameterValue (ids::delta),
            apvts.getRawParameterValue (ids::satLo), apvts.getRawParameterValue (ids::satHi), apvts.getRawParameterValue (ids::satTrim), apvts.getRawParameterValue (ids::satMix),
            apvts.getRawParameterValue (ids::eqAir), apvts.getRawParameterValue (ids::airMode) };
    for (int id = 0; id < smpl::kNumModules; ++id) modOn[(size_t) id] = apvts.getRawParameterValue (ids::moduleOn (id));
    stereoAmt = apvts.getRawParameterValue (ids::stereo); stereoOn = apvts.getRawParameterValue (ids::stereoOn);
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
    p.gateDb = raw.gate->load(); p.gateMode = (int) raw.gateMode->load();
    p.lowCutHz = lowCutHzFromNorm (raw.lowCut->load());
    p.order = unpack (orderPacked.load());
    p.shape = raw.shape->load() / 100.0f;
    p.tone = (int) raw.tone->load();
    p.targetDb = raw.target->load();
    p.shapeSpeedS = raw.shapeSpeed->load() / 1000.0f;
    p.shapeBoostDb = raw.shapeBoost->load(); p.shapeCutDb = raw.shapeCut->load();
    p.shapeDynamic = raw.shapeDynamic->load() > 0.5f;
    p.shapeLoHz = raw.shapeLo->load();
    p.shapeHiHz = raw.shapeHi->load();
    p.compDb = raw.comp->load();
    p.compAutoGain = raw.compAuto->load() > 0.5f;
    p.compChar = (int) raw.compChar->load();
    p.bypass = forceBypass || raw.bypass->load() > 0.5f;
    p.deessAmount = raw.deess->load() / 100.0f;
    p.deessThreshDb = raw.deessThresh->load();
    p.deessMode = (int) raw.deessMode->load();
    p.eqLowDb = raw.eqLow->load(); p.eqMidDb = raw.eqMid->load(); p.eqHighDb = raw.eqHigh->load();
    p.eqLoHz = raw.eqLoHz->load(); p.eqMidHz = raw.eqMidHz->load(); p.eqHiHz = raw.eqHiHz->load(); p.eqMode = (int) raw.eqChar->load();
    p.eqAir = raw.eqAir->load() / 100.0f; p.airMode = (int) raw.airMode->load();
    p.satAmount = raw.sat->load() / 100.0f;
    p.satMode = (int) raw.satMode->load();
    p.satTrimDb = raw.satTrim->load(); p.satMix = raw.satMix->load() / 100.0f;
    p.satLoHz = raw.satLo->load(); p.satHiHz = raw.satHi->load();
    p.delta = (int) raw.delta->load();
    p.matchedBypass = raw.matchBypass->load() > 0.5f;
    p.stereoWidth = stereoOn->load() > 0.5f ? stereoAmt->load() / 100.0f : 0.0f;
    // a switched-off module gets its neutral setting (bit-transparent, latency kept)
    const auto off = [this] (int id) { return modOn[(size_t) id]->load() < 0.5f; };
    if (off (smpl::kLowCut)) p.lowCutHz = 0;
    if (off (smpl::kGate))   p.gateDb = -80;
    if (off (smpl::kLevel))  p.amount = 0;
    if (off (smpl::kShape))  p.shape = 0;
    if (off (smpl::kComp))   p.compDb = 0;
    if (off (smpl::kDeEss))  p.deessAmount = 0;
    if (off (smpl::kEq))     { p.eqLowDb = p.eqMidDb = p.eqHighDb = 0; p.eqMode = 0; p.eqAir = 0; }
    if (off (smpl::kSat))    p.satAmount = 0;

    const int n = buffer.getNumSamples(), nch = jmax (1, getTotalNumOutputChannels());
    const bool feed = analyzerWanted.load();
    int s1 = 0, n1 = 0, s2 = 0, n2 = 0;
    if (feed)
    {
        specFifo.prepareToWrite (n, s1, n1, s2, n2);
        auto mono = [&] (std::vector<float>& dst)
        {
            for (int i = 0; i < n1 + n2; ++i)
            {
                float m = 0;
                for (int c = 0; c < nch; ++c) m += buffer.getSample (c, i);
                dst[(size_t) (i < n1 ? s1 + i : s2 + i - n1)] = m / (float) nch;
            }
        };
        mono (specIn);
        engine.process (buffer.getArrayOfWritePointers(), getTotalNumOutputChannels(), n, p);
        mono (specOut);
        specFifo.finishedWrite (n1 + n2);
    }
    else engine.process (buffer.getArrayOfWritePointers(), getTotalNumOutputChannels(), n, p);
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
    if (t.size() == 6) { t.add ("6"); t.add ("7"); }                    // sessions from before EQ and SAT: add them at the end
    smpl::Order o = smpl::kDefaultOrder;
    if (t.size() == smpl::kNumModules) for (int k = 0; k < smpl::kNumModules; ++k) o[(size_t) k] = t[k].getIntValue();
    if (smpl::Engine::validOrder (o)) orderPacked = pack (o);
}

AudioProcessorEditor* SmplLvlProcessor::createEditor() { return new SmplLvlEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new SmplLvlProcessor(); }
