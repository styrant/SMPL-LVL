#include <functional>
// Renders the editor with real audio flowing through the processor and saves PNG snapshots.
// usage: editor_snapshot in.f32 out_prefix [hoverModuleId]
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <cstdio>
#include <vector>

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    std::vector<float> x;
    if (FILE* f = std::fopen (argv[1], "rb")) { float b[4096]; size_t r; while ((r = std::fread (b, 4, 4096, f)) > 0) x.insert (x.end(), b, b + r); std::fclose (f); }
    SmplLvlProcessor proc;
    proc.setPlayConfigDetails (2, 2, 48000, 512);
    proc.prepareToPlay (48000, 512);
    auto setP = [&] (const char* id, float v) { if (auto* p = proc.apvts.getParameter (id)) p->setValueNotifyingHost (p->convertTo0to1 (v)); };
    setP (ids::level, 60); setP (ids::lowCut, SmplLvlProcessor::lowCutNormFromHz (80)); setP (ids::shape, 70); if (const char* am = std::getenv ("AIRMODE")) setP (ids::airMode, (float) std::atoi (am)); setP (ids::tone, std::getenv ("TONE") ? (float) std::atoi (std::getenv ("TONE")) : 3.0f);
    setP (ids::deess, 40); setP (ids::comp, 10); setP (ids::eqMid, 3); setP (ids::sat, 25); setP (ids::gate, -50);
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi;
    size_t pos = 0;
    auto feed = [&] (int ms)
    {
        for (int t = 0; t < ms; t += 10)
        {
            for (int b = 0; b < 1; ++b)   // ~10 ms of audio per 10 ms of message loop
            {
                for (int i = 0; i < 480; ++i) { const float v = x.empty() ? 0.f : x[pos++ % x.size()]; buf.setSample (0, i, v); buf.setSample (1, i, v); }
                juce::AudioBuffer<float> blk (buf.getArrayOfWritePointers(), 2, 480);
                proc.processBlock (blk, midi);
            }
            juce::Thread::sleep (10);
            juce::Timer::callPendingTimersSynchronously();
        }
    };
    feed (6000);
    auto snap = [&] (const juce::String& name)
    {
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::File out (juce::File::getCurrentWorkingDirectory().getChildFile (name));
        out.deleteFile(); juce::FileOutputStream os (out); juce::PNGImageFormat().writeImageToStream (img, os);
    };
    snap (juce::String (argv[2]) + "_main.png");
    {   // FX page preview: STEREO on, swap the slot row (wide FX slots) and hide the send strip
        setP ("onStereo", 1); feed (200);
        snap (juce::String (argv[2]) + "_mixfx.png");
        std::function<void (juce::Component&, bool)> swap = [&] (juce::Component& c, bool fx)
        {
            for (auto* k : c.getChildren())
            {
                if (k->getHeight() == 173 && k->getY() == 234) k->setVisible ((k->getWidth() > 200) == fx);
                else if (k->getHeight() == 110 && k->getWidth() == 44) k->setVisible (! fx);
                else if (k->getHeight() == 34 && k->getY() == 428) k->setVisible (! fx);
                else swap (*k, fx);
            }
        };
        swap (*ed, true); feed (200);
        snap (juce::String (argv[2]) + "_fx.png");
        swap (*ed, false); setP ("onStereo", 0); feed (100);
    }
    setP ("onGate", 0); setP ("onEq", 0);
    feed (200);
    snap (juce::String (argv[2]) + "_modoff.png");
    setP ("matchBypass", 1);
    feed (200);
    snap (juce::String (argv[2]) + "_byp.png");
    setP ("matchBypass", 0); setP ("onGate", 1); setP ("onEq", 1);
    feed (100);
    // modular chain: second COMP, SAT, second EQ after the first module; then the picker; then a full chain
    proc.addModule (smpl::kComp); proc.addModule (smpl::kSat); proc.addModule (smpl::kEq, 3);
    setP ("comp2", 6); setP ("compChar2", 3); setP ("eqCut2", 120); setP ("sat", 30);
    feed (300);
    snap (juce::String (argv[2]) + "_chain.png");
    if (auto* se = dynamic_cast<SmplLvlEditor*> (ed.get())) se->openAddMenu();
    feed (100);
    snap (juce::String (argv[2]) + "_picker.png");
    proc.addModule (smpl::kTune, 2);
    feed (300);
    snap (juce::String (argv[2]) + "_full.png");
    proc.removeModule (smpl::kComp);   // promotes COMP 2
    feed (300);
    snap (juce::String (argv[2]) + "_promote.png");
    proc.setOrder (smpl::kDefaultOrder);
    feed (300);
    // the theme popup (hidden child sized 230 x 158): show it for a second snapshot
    std::function<void (juce::Component&)> openPopup = [&] (juce::Component& c)
    {
        for (auto* k : c.getChildren())
        {
            if (! k->isVisible() && k->getWidth() == 230 && k->getHeight() == 158) { k->setVisible (true); k->toFront (false); }
            openPopup (*k);
        }
    };
    openPopup (*ed);
    feed (200);
    snap (juce::String (argv[2]) + "_popup.png");
    // the advanced (cog) panel: a hidden child almost as wide as the window; show it and grow the window like the cog does
    std::function<bool (juce::Component&)> openAdv = [&] (juce::Component& c)
    {
        for (auto* k : c.getChildren())
        {
            if (! k->isVisible() && k->getWidth() > 800) { k->setVisible (true); return true; }
            if (openAdv (*k)) return true;
        }
        return false;
    };
    if (openAdv (*ed))
    {
        ed->setSize (ed->getWidth(), ed->getHeight() * (484 + 184) / 484);   // kH + kAdvH
        ed->resized();
        feed (100);
        snap (juce::String (argv[2]) + "_cog.png");
        proc.addModule (smpl::kEq);   // a second EQ: the panel shows 1 | 2
        feed (400);
        snap (juce::String (argv[2]) + "_cog2.png");
    }
    std::printf ("latency %d samples\n", proc.getLatencySamples());
    return 0;
}
