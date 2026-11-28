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

juce::Font font (float size, bool bold = false);

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawTabButton (juce::TabBarButton&, juce::Graphics&, bool isMouseOver, bool isMouseDown) override;
    int getTabButtonBestWidth (juce::TabBarButton&, int tabDepth) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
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

/** One control bound to a parameter: knob, combo box or toggle, picked from the parameter type. */
class ParamControl : public juce::Component
{
public:
    ParamControl (GhostTuneProcessor& p, const juce::String& paramId, const juce::String& labelOverride = {});
    void resized() override;
    bool isKnob() const { return kind == Kind::knob; }
private:
    enum class Kind { knob, combo, toggle } kind = Kind::knob;
    juce::Slider slider;
    juce::ComboBox combo;
    juce::ToggleButton toggle;
    juce::Label label;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> cAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bAtt;
};

/** A titled effect block with an optional power switch and a row of controls. */
class Section : public juce::Component
{
public:
    Section (GhostTuneProcessor& p, const juce::String& title, const juce::String& powerId,
             const std::vector<juce::String>& ids, const juce::String& hint = {});
    void paint (juce::Graphics&) override;
    void resized() override;
    void refreshPower();
private:
    GhostTuneProcessor& proc;
    juce::String title, powerId, hint;
    juce::ToggleButton power { "ON" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> pAtt;
    std::vector<std::unique_ptr<ParamControl>> controls;
};

/** A tab page made of stacked sections. */
class ModulePage : public juce::Component
{
public:
    void add (std::unique_ptr<Section> s, float weight = 1.0f) { addAndMakeVisible (*s); weights.push_back (weight); sections.push_back (std::move (s)); }
    void resized() override;
    void refreshPower() { for (auto& s : sections) s->refreshPower(); }
private:
    std::vector<std::unique_ptr<Section>> sections;
    std::vector<float> weights;
};

class TunePage : public juce::Component
{
public:
    explicit TunePage (GhostTuneProcessor& p);
    void resized() override;
private:
    GhostTuneProcessor& proc;
    PitchGraph graph;
    std::vector<std::unique_ptr<ParamControl>> top, knobs;
};

class PresetsPage : public juce::Component
{
public:
    explicit PresetsPage (GhostTuneProcessor& p);
    void resized() override;
    void paint (juce::Graphics&) override;
    void refresh();
private:
    void showCategory (int c);
    GhostTuneProcessor& proc;
    int category = 0;
    juce::OwnedArray<juce::TextButton> catButtons, presetButtons;
    std::vector<int> presetIndex;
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

    GhostTuneProcessor& proc;
    ghostui::LookAndFeel lnf;
    juce::TabbedComponent tabs { juce::TabbedButtonBar::TabsAtTop };
    ghostui::PresetsPage* presetsPage = nullptr;
    std::vector<ghostui::ModulePage*> modulePages;
    juce::TextButton prevBtn { "<" }, nextBtn { ">" }, presetName;
    juce::ToggleButton linkBtn { "Follow GhostChords" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> linkAtt;
    juce::String noteText, centsText;
    float centsDev = 0.0f;
    int lastProgram = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GhostTuneEditor)
};
