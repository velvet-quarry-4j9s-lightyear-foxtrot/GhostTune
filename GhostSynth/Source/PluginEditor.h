#pragma once
#include "PluginProcessor.h"
#include "../../Shared/GhostUI.h"

namespace gsui
{
using namespace ghostui2;

/** Knob / combo / toggle bound to one parameter (picked from the parameter type). */
class ParamControl : public juce::Component
{
public:
    ParamControl (GhostSynthProcessor&, const juce::String& id, const juce::String& label = {}, juce::Colour c = accent);
    void resized() override;
    void paint (juce::Graphics&) override;
    enum class Kind { knob, combo, toggle } kind = Kind::knob;
    bool big = false;
    void setLabel (const juce::String& l) { label = l; repaint(); }
private:
    juce::String label;
    juce::Slider slider; juce::ComboBox combo; juce::ToggleButton toggle;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sA;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> cA;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bA;
};

/** Titled panel with an optional power switch, an optional display on top and a grid of controls. */
class Section : public juce::Component
{
public:
    Section (GhostSynthProcessor&, const juce::String& title, const juce::String& powerId, juce::Colour colour = accent);
    ParamControl* add (const juce::String& id, const juce::String& label = {});
    void setView (juce::Component* v, int height) { view = v; viewH = height; if (v) addAndMakeVisible (v); }
    void addExtra (juce::Component* c, int width) { extras.push_back ({ c, width }); addAndMakeVisible (c); }
    void paint (juce::Graphics&) override;
    void resized() override;
    int columns = 0; // 0 = everything in one row
    juce::String note;
private:
    GhostSynthProcessor& proc;
    juce::String title;
    juce::Colour colour;
    std::unique_ptr<juce::ToggleButton> power;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> pA;
    std::vector<std::unique_ptr<ParamControl>> controls;
    std::vector<std::pair<juce::Component*, int>> extras;
    juce::Component* view = nullptr; int viewH = 0;
};

class WaveView : public juce::Component, private juce::Timer
{
public:
    WaveView (GhostSynthProcessor& p, int o) : proc (p), osc (o) { startTimerHz (20); }
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override;
    GhostSynthProcessor& proc; int osc; float lastPos = -1; int lastTable = -1;
};

class EnvView : public juce::Component, private juce::Timer
{
public:
    EnvView (GhostSynthProcessor& p, int e) : proc (p), env (e) { startTimerHz (10); }
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override { repaint(); }
    GhostSynthProcessor& proc; int env;
};

class LfoView : public juce::Component, private juce::Timer
{
public:
    LfoView (GhostSynthProcessor& p, int l) : proc (p), lfo (l) { startTimerHz (10); }
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override { repaint(); }
    GhostSynthProcessor& proc; int lfo;
};

/** Category list + preset list. */
class Browser : public juce::Component, private juce::ListBoxModel, private juce::ChangeListener
{
public:
    explicit Browser (GhostSynthProcessor&);
    ~Browser() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void refresh();
private:
    int getNumRows() override;
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    GhostSynthProcessor& proc;
    juce::StringArray cats;
    int cat = 0;
    std::vector<int> rows;         // factory preset indices for the selected category
    juce::Array<juce::File> users; // when "User" is selected
    juce::OwnedArray<juce::TextButton> catButtons;
    juce::ListBox list;
};

class Page : public juce::Component
{
public:
    std::function<void (Page&, juce::Rectangle<int>)> layout;
    void resized() override { if (layout) layout (*this, getLocalBounds()); }
};
} // namespace gsui

class GhostSynthEditor : public juce::AudioProcessorEditor, private juce::ChangeListener, private juce::Timer
{
public:
    explicit GhostSynthEditor (GhostSynthProcessor&);
    ~GhostSynthEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void showPage (int i);
    void refresh();
private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    void timerCallback() override;
    void step (int d);
    void importTable (int osc);
    void buildPages();

    GhostSynthProcessor& proc;
    gsui::LookAndFeel lnf;
    juce::TextButton prevBtn { "<" }, nextBtn { ">" }, presetBtn, saveBtn { "SAVE" };
    juce::OwnedArray<juce::TextButton> tabButtons;
    juce::OwnedArray<gsui::Page> pages;
    juce::OwnedArray<juce::Component> owned; // sections, views, knobs owned by the pages
    std::vector<gsui::ParamControl*> macroKnobs;
    juce::Slider masterSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> masterAtt;
    juce::MidiKeyboardComponent keyboard;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> logoArea, headerArea;
    int page = 0;
    float meter = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GhostSynthEditor)
};
