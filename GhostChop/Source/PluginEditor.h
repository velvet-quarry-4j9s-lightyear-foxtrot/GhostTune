#pragma once
#include "PluginProcessor.h"
#include "../../Shared/GhostUI.h"

namespace gchui
{
using namespace ghostui2;
juce::Colour sliceColour (int i);

class ParamControl : public juce::Component
{
public:
    ParamControl (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::String& label = {}, juce::Colour c = accent, bool choiceAsKnob = false);
    void resized() override;
    void paint (juce::Graphics&) override;
    enum class Kind { knob, combo, toggle } kind = Kind::knob;
    void setTextFunction (std::function<juce::String (double)> f) { slider.textFromValueFunction = std::move (f); slider.updateText(); }
private:
    juce::String label;
    juce::Slider slider; juce::ComboBox combo; juce::ToggleButton toggle;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sA;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> cA;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bA;
};

class Section : public juce::Component
{
public:
    Section (juce::AudioProcessorValueTreeState& s, const juce::String& t, juce::Colour c) : apvts (s), title (t), colour (c) {}
    ParamControl* add (const juce::String& id, const juce::String& label = {}, bool choiceAsKnob = false);
    void addComp (juce::Component* c) { comps.push_back (c); addAndMakeVisible (c); }
    void paint (juce::Graphics&) override;
    void resized() override;
    int columns = 0;
    juce::String note;
    std::vector<juce::Component*> comps;
private:
    juce::AudioProcessorValueTreeState& apvts;
    juce::String title; juce::Colour colour;
    std::vector<std::unique_ptr<ParamControl>> owned;
};

/** Big waveform with chop markers. Click = select + hear, drag a marker = move it, double-click = add, right-click = delete. */
class Wave : public juce::Component
{
public:
    explicit Wave (GhostChopProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void resized() override { peaksFor = nullptr; }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    std::function<void (int)> onSelect;
    std::function<void (const juce::String&)> onHint;
private:
    int markerAt (float x) const;
    float xOf (int sample, int len) const { return (float) sample / (float) std::max (1, len) * (float) getWidth(); }
    void buildPeaks (const gch::PlayData&);
    GhostChopProcessor& proc;
    const gch::Buf* peaksFor = nullptr;
    std::vector<std::pair<float, float>> peaks;
    int dragMarker = -1, playing = -1;
    float dragX = 0;
};

class Pad : public juce::Component
{
public:
    Pad (GhostChopProcessor& p, int i) : proc (p), index (i) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    int bank = 0;
    float glow = 0;
    std::function<void (int)> onSelect;
    std::function<void (const juce::String&)> onHint;
    int slice() const { return bank * 16 + index; }
private:
    GhostChopProcessor& proc;
    int index;
    bool dragged = false;
};

/** Spinning record: drag it to scratch; it slows / stops / spins back with the performance buttons. */
class Platter : public juce::Component
{
public:
    explicit Platter (GhostChopProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void tick (double dt);
private:
    float angleAt (juce::Point<float> p) const;
    GhostChopProcessor& proc;
    double angle = 0, lastAngle = 0, lastTime = 0;
    bool held = false;
};

class PatternView : public juce::Component
{
public:
    explicit PatternView (GhostChopProcessor& p) : proc (p) {}
    void paint (juce::Graphics&) override;
private:
    GhostChopProcessor& proc;
};

class HoldButton : public juce::TextButton
{
public:
    HoldButton (const juce::String& t, GhostChopProcessor& p, const juce::String& id) : juce::TextButton (t), proc (p), param (id) {}
    void buttonStateChanged() override
    {
        const bool down = isDown();
        if (down != last) { last = down; proc.setParam (param, down ? 1.0f : 0.0f); }
        juce::TextButton::buttonStateChanged();
    }
private:
    GhostChopProcessor& proc; juce::String param; bool last = false;
};
} // namespace gchui

class GhostChopEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::ChangeListener, private juce::Timer
{
public:
    explicit GhostChopEditor (GhostChopProcessor&);
    ~GhostChopEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void refresh();
    void showTab (int t);
    void select (int slice);
private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    void timerCallback() override;
    void hint (const juce::String& s) { hintText = s; repaint (hintArea); }
    void load (const juce::File& f);
    juce::Slider& sliceKnob (juce::Slider& s, double lo, double hi, double step, const juce::String& suffix, std::function<void (gch::SliceSet&, double)> fn);
    void refreshSlicePanel();

    GhostChopProcessor& proc;
    gchui::LookAndFeel lnf;
    juce::TextButton loadBtn { "LOAD SAMPLE" }, prevPreset { "<" }, nextPreset { ">" };
    juce::ComboBox presetBox;
    // tempo + key strip
    juce::Label bpmLabel;
    juce::TextButton halfBtn { "/2" }, dblBtn { "x2" }, matchKeyBtn { "MATCH KEY" };
    juce::ComboBox targetBox;
    std::unique_ptr<gchui::ParamControl> matchBpm, mode, speed;
    juce::Slider pitchS, fineS;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> pitchA, fineA;
    // chop row
    std::unique_ptr<gchui::Section> chopRow;
    // main views
    gchui::Wave wave;
    juce::OwnedArray<gchui::Pad> pads;
    juce::OwnedArray<juce::TextButton> bankBtns;
    juce::OwnedArray<juce::TextButton> tabBtns;
    int tab = 0, bank = 0;
    // slice tab
    juce::Component slicePanel;
    juce::Slider sPitch, sFine, sGain, sPan, sAttack, sRelease, sBrake, sSpin, sTone;
    juce::ToggleButton sReverse { "Reverse" }, sLoop { "Loop" }, sMute { "Mute" };
    juce::TextButton copyAll { "COPY TO ALL" }, resetSlice { "RESET CHOP" }, revOther { "REVERSE EVERY OTHER" }, randFlip { "RANDOM FLIPS" }, resetAll { "RESET ALL" };
    juce::StringArray sliceLabels;
    std::vector<juce::Slider*> sliceKnobs;
    // fx tab
    juce::Component fxPanel;
    juce::OwnedArray<gchui::Section> fxSections;
    // pattern tab
    juce::Component patPanel;
    juce::ComboBox patStyle, patBars;
    juce::Slider patSwing;
    juce::TextButton newPat { "NEW PATTERN" }, saveAll { "SAVE ALL CHOPS AS WAV" };
    gchui::PlayButton play;
    juce::ToggleButton followBtn { "Play with FL" };
    gchui::PatternView patView;
    std::unique_ptr<gchui::DragOut> dragMidi, dragAudio, dragFull;
    // perform column
    gchui::Platter platter;
    std::unique_ptr<gchui::HoldButton> tapeBtn, spinBtn, stutBtn;
    std::unique_ptr<gchui::Section> perfSection, playSection;

    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> logoArea, nameArea, stripArea, keyArea, bpmArea, hintArea, centreArea, perfArea, padsArea;
    juce::String hintText;
    double lastTime = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GhostChopEditor)
};
