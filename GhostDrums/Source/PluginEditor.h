#pragma once
#include "PluginProcessor.h"
#include "../../Shared/GhostUI.h"

namespace gdui
{
using namespace ghostui2;

/** The step sequencer: 8 lanes, up to 64 steps. Lane names drag out as MIDI. */
class Grid : public juce::Component, private juce::Timer
{
public:
    explicit Grid (GhostDrumsProcessor& p) : proc (p) { startTimerHz (30); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    std::function<void (const juce::String&)> onHint;
    static constexpr int headerW = 196;
private:
    void timerCallback() override;
    juce::Rectangle<int> laneRow (int l) const;
    juce::Rectangle<float> cell (int l, int i) const;
    juce::Rectangle<int> nameArea (int l) const { return laneRow (l).withWidth (headerW - 62); }
    juce::Rectangle<int> diceArea (int l) const { return laneRow (l).withX (headerW - 60).withWidth (26).reduced (0, 4); }
    juce::Rectangle<int> muteArea (int l) const { return laneRow (l).withX (headerW - 30).withWidth (26).reduced (0, 4); }
    std::pair<int, int> hitCell (juce::Point<float>) const;
    void stepMenu (int l, int i);

    GhostDrumsProcessor& proc;
    int playStep = -1;
    int dragLane = -1, dragStep = -1, startVel = 100; bool paintMode = false, paintOn = false, draggedOut = false;
    std::pair<int, int> lastPainted { -1, -1 };
};
} // namespace gdui

class GhostDrumsEditor : public juce::AudioProcessorEditor, private juce::ChangeListener, private juce::Timer
{
public:
    explicit GhostDrumsEditor (GhostDrumsProcessor&);
    ~GhostDrumsEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void refreshAll();
private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refreshAll(); }
    void timerCallback() override;
    void hint (const juce::String& s) { hintText = s; repaint (hintArea); }
    juce::Slider& makeBar (juce::Slider& s, double lo, double hi, juce::Colour c, std::function<void (double)> fn);

    GhostDrumsProcessor& proc;
    gdui::LookAndFeel lnf;
    gdui::PlayButton play;
    juce::ToggleButton follow { "Play with FL" }, link { "808 follows GhostChords" };
    juce::ComboBox kitBox, barsBox, keyBox, octBox;
    juce::Slider bpm, complexity, rolls, swing, glide, decay;
    std::unique_ptr<gdui::Captioned> capKit, capBars, capKey, capOct, capCx, capRolls, capSwing, capGlide, capDecay;
    juce::OwnedArray<juce::TextButton> styleButtons;
    juce::TextButton generate { "GENERATE" }, saveMidi { "SAVE .MID FILES" };
    gdui::Grid grid;
    std::unique_ptr<gdui::DragOut> dragAll, drag808;
    juce::Rectangle<int> logoArea, bpmArea, ctrlArea, gridArea, bottomArea, hintArea, linkArea;
    juce::String hintText;
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GhostDrumsEditor)
};
