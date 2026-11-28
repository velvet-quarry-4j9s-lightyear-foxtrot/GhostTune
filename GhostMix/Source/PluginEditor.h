#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

namespace gmui
{
const juce::Colour bg      { 0xff0e0c13 };
const juce::Colour panel   { 0xff17141f };
const juce::Colour panelHi { 0xff221e2d };
const juce::Colour line    { 0xff2c2639 };
const juce::Colour accent  { 0xffa46bff };
const juce::Colour accent2 { 0xff5ce1e6 };
const juce::Colour warm    { 0xffffb547 };
const juce::Colour textCol { 0xffece8f5 };
const juce::Colour dimText { 0xff8f88a3 };
juce::Font font (float size, bool bold = false);

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawTabButton (juce::TabBarButton&, juce::Graphics&, bool, bool) override;
    int getTabButtonBestWidth (juce::TabBarButton&, int) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) override;
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return font (14.0f, true); }
    juce::Font getPopupMenuFont() override { return font (14.0f); }
};

/** Knob / combo / toggle bound to one parameter (picked from the parameter type). */
class ParamControl : public juce::Component
{
public:
    ParamControl (GhostMixProcessor&, const juce::String& id, const juce::String& label = {}, bool big = false);
    void resized() override;
    bool big = false;
private:
    enum class Kind { knob, combo, toggle } kind = Kind::knob;
    juce::Slider slider; juce::ComboBox combo; juce::ToggleButton toggle; juce::Label label;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sA;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> cA;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bA;
};

/** Titled module with a power switch and a row (or two) of controls. */
class Section : public juce::Component
{
public:
    Section (GhostMixProcessor&, const juce::String& title, const juce::String& powerId, const std::vector<juce::String>& ids, const juce::String& hint = {});
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
    juce::String extraText;
private:
    GhostMixProcessor& proc;
    juce::String title, powerId, hint;
    juce::ToggleButton power { "ON" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> pA;
    std::vector<std::unique_ptr<ParamControl>> controls;
};

class EqCurve : public juce::Component, private juce::Timer
{
public:
    explicit EqCurve (GhostMixProcessor& p) : proc (p) { startTimerHz (20); }
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override { repaint(); }
    GhostMixProcessor& proc;
};

class Meters : public juce::Component, private juce::Timer
{
public:
    explicit Meters (GhostMixProcessor& p) : proc (p) { startTimerHz (30); }
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override;
    GhostMixProcessor& proc;
    float in = -100, out = -100, gr = 0, inHold = -100, outHold = -100, st = -100;
};

class AutoLevel : public juce::Component, private juce::Timer
{
public:
    explicit AutoLevel (GhostMixProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override;
    GhostMixProcessor& proc;
    juce::TextButton button;
    std::unique_ptr<ParamControl> trim, out;
    juce::String status;
    int lastDone = -1;
};

class MixPage : public juce::Component, private juce::Timer
{
public:
    explicit MixPage (GhostMixProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override { repaint (chainArea); }
    GhostMixProcessor& proc;
    AutoLevel autoLevel;
    Meters meters;
    std::vector<std::unique_ptr<ParamControl>> macros;
    juce::Rectangle<int> macroArea, chainArea;
};

class GridPage : public juce::Component, private juce::Timer
{
public:
    GridPage() { startTimerHz (8); }
    /** add a section into a row; rows are stacked with the given relative heights. */
    void addRow (float height, std::vector<std::pair<std::unique_ptr<juce::Component>, float>> items);
    void resized() override;
    std::vector<Section*> sections;
private:
    void timerCallback() override { for (auto* s : sections) s->refresh(); }
    struct Row { float h; std::vector<std::pair<std::unique_ptr<juce::Component>, float>> items; };
    std::vector<Row> rows;
};
} // namespace gmui

class GhostMixEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit GhostMixEditor (GhostMixProcessor&);
    ~GhostMixEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override;
    void fillInstrumentBox();
    GhostMixProcessor& proc;
    gmui::LookAndFeel lnf;
    juce::ComboBox instrument, style, artistBox;
    juce::TextButton compare;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> compareA;
    juce::TabbedComponent tabs { juce::TabbedButtonBar::TabsAtTop };
    int shownRole = -1, shownStyle = -1, shownArtist = -1;
    gmui::Section* duckSection = nullptr;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GhostMixEditor)
};
