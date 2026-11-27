#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

namespace ghostui
{
const juce::Colour bg       { 0xff0f0d14 };
const juce::Colour panel    { 0xff1a1722 };
const juce::Colour panelHi  { 0xff262132 };
const juce::Colour accent   { 0xffa46bff };
const juce::Colour accent2  { 0xff5ce1e6 };
const juce::Colour textCol  { 0xffece8f5 };
const juce::Colour dimText  { 0xff8a8399 };

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
};

/** Scrolling pitch graph: grey = what you sang, purple = what comes out. */
class PitchGraph : public juce::Component, private juce::Timer
{
public:
    explicit PitchGraph (GhostTuneProcessor& p);
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override { repaint(); }
    GhostTuneProcessor& proc;
    float centre = 60.0f;
};
} // namespace ghostui

class GhostTuneEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit GhostTuneEditor (GhostTuneProcessor&);
    ~GhostTuneEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };

    GhostTuneProcessor& proc;
    ghostui::LookAndFeel lnf;
    ghostui::PitchGraph graph;
    juce::ComboBox presetBox, keyBox, scaleBox, voiceBox;
    juce::Label presetLbl, keyLbl, scaleLbl, voiceLbl;
    juce::ToggleButton midiBtn { "MIDI control" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> keyAtt, scaleAtt, voiceAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> midiAtt;
    std::vector<std::unique_ptr<Knob>> knobs;
    juce::String noteText, centsText;
    float centsDev = 0.0f;

    void addKnob (const juce::String& id, const juce::String& name, bool big = false);
    void setupCombo (juce::ComboBox&, juce::Label&, const juce::String& text);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GhostTuneEditor)
};
