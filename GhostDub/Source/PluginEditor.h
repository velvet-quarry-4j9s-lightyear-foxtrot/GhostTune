#pragma once
#include "PluginProcessor.h"
#include "../../Shared/GhostControls.h"

namespace gdbui
{
using namespace ghostui2;
juce::String noteName (int midi); // FL naming: 60 = C5

/** Scrolling pitch history: raw sung pitch (thin line) vs the notes GhostDub sends (blocks), key notes highlighted. */
class Trace : public juce::Component
{
public:
    explicit Trace (GhostDubProcessor& p) : proc (p) { frames.assign (1500, { -1.0f, 0.0f, -100.0f, (short) -1, (short) -1 }); }
    void push (const GhostDubProcessor::UiFrame* f, int n);
    void paint (juce::Graphics&) override;
private:
    void paintHits (juce::Graphics&, juce::Rectangle<float>);
    GhostDubProcessor& proc;
    std::vector<GhostDubProcessor::UiFrame> frames;
    int head = 0;
    float centre = 60;
};

class KeyWheel : public juce::Component
{
public:
    explicit KeyWheel (GhostDubProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
private:
    GhostDubProcessor& proc;
};

class BigNote : public juce::Component
{
public:
    explicit BigNote (GhostDubProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    float lastMidi = -1;
private:
    GhostDubProcessor& proc;
};

class Meter : public juce::Component
{
public:
    explicit Meter (GhostDubProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { setGate (e); }
    void mouseDrag (const juce::MouseEvent& e) override { setGate (e); }
    float level = -100;
private:
    void setGate (const juce::MouseEvent& e) { proc.setParam ("gate", juce::jlimit (-70.0f, -10.0f, -80.0f + e.position.x / (float) getWidth() * 80.0f)); }
    GhostDubProcessor& proc;
};

class TriggerPad : public juce::Component
{
public:
    TriggerPad (GhostDubProcessor& p, int s);
    void paint (juce::Graphics&) override;
    void resized() override;
    float glow = 0;
private:
    GhostDubProcessor& proc; int slot;
    juce::TextButton trainBtn { "TRAIN" }, clearBtn { "CLEAR" };
    std::unique_ptr<ParamControl> note;
};

class TakeRoll : public juce::Component
{
public:
    explicit TakeRoll (GhostDubProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
private:
    GhostDubProcessor& proc;
};
} // namespace gdbui

class GhostDubEditor : public juce::AudioProcessorEditor, private juce::ChangeListener, private juce::Timer
{
public:
    explicit GhostDubEditor (GhostDubProcessor&);
    ~GhostDubEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    void pump() { timerCallback(); } // tests
private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    void timerCallback() override;
    void hint (const juce::String& s) { hintText = s; repaint (hintArea); }

    GhostDubProcessor& proc;
    gdbui::LookAndFeel lnf;
    juce::OwnedArray<juce::TextButton> modeBtns;
    juce::TextButton calibBtn { "AUTO-SET THRESHOLD" }, recBtn { "REC" }, clearTake { "CLEAR" }, findKeyBtn { "USE IT" };
    gdbui::Meter meter;
    gdbui::Trace trace;
    gdbui::KeyWheel wheel;
    gdbui::BigNote bigNote;
    gdbui::TakeRoll roll;
    std::unique_ptr<gdbui::DragOut> dragTake;
    std::unique_ptr<gdbui::Section> keySec, notesSec, chordsSec, paletteSec, beatSec, monitorSec, ccSec, takeSec;
    juce::OwnedArray<gdbui::TriggerPad> pads;
    juce::Label beatHelp;
    juce::Rectangle<int> logoArea, hintArea, centreArea, guessArea, leftArea, rightArea, bottomArea;
    juce::String hintText;
    int mode = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GhostDubEditor)
};
