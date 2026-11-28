#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

namespace gcui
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
const juce::Colour kindCol[3] = { juce::Colour (0xff7ee0a1), juce::Colour (0xffffb547), juce::Colour (0xffff5cd6) };
juce::Font font (float size, bool bold = false);

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool, bool) override;
    void drawComboBox (juce::Graphics&, int, int, bool, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return font (13.0f, true); }
    juce::Font getPopupMenuFont() override { return font (14.0f); }
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return font (13.0f, true); }
};

/** One chord tile. Press = hear it, release = add it (right-click = replace the selected slot). */
class ChordCard : public juce::Component
{
public:
    gc::Chord chord;
    juce::String name, sub, reason;
    juce::Colour colour { accent };
    int kind = -1;
    bool dimmed = false;
    std::function<void (const gc::Chord&, bool)> onAudition;
    std::function<void (const gc::Chord&, bool replace)> onPick;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
private:
    bool down = false;
};

class LabeledCombo : public juce::Component
{
public:
    explicit LabeledCombo (const juce::String& l) : label (l) { addAndMakeVisible (box); }
    void resized() override { box.setBounds (getLocalBounds().withTrimmedTop (15)); }
    void paint (juce::Graphics& g) override { g.setColour (dimText); g.setFont (font (10.5f, true)); g.drawText (label, getLocalBounds().removeFromTop (14), juce::Justification::left); }
    juce::ComboBox box;
    juce::String label;
};

class PlayButton : public juce::Button
{
public:
    PlayButton() : juce::Button ("play") {}
    bool playing = false;
    void paintButton (juce::Graphics&, bool over, bool down) override;
};

/** Progression timeline: up to 8 chord slots. */
class Strip : public juce::Component, private juce::Timer
{
public:
    explicit Strip (GhostChordsProcessor& p) : proc (p) { startTimerHz (30); }
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
private:
    void timerCallback() override;
    juce::Rectangle<float> slotRect (int i) const;
    int slotAt (juce::Point<float>) const;
    GhostChordsProcessor& proc;
    int pressed = -1, dragTo = -1, lastPlaying = -2;
};

/** Mini piano roll of everything that will be dragged out. */
class Roll : public juce::Component, private juce::Timer
{
public:
    explicit Roll (GhostChordsProcessor& p) : proc (p) { startTimerHz (30); }
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override { if (proc.playheadBeat() >= 0 || wasPlaying) repaint(); wasPlaying = proc.playheadBeat() >= 0; }
    GhostChordsProcessor& proc;
    bool wasPlaying = false;
};

/** Drag one of these onto FL's piano roll (or the playlist). */
class DragChip : public juce::Component
{
public:
    DragChip (GhostChordsProcessor& p, int partMask, juce::String text, juce::Colour c) : proc (p), mask (partMask), label (std::move (text)), colour (c) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { setMouseCursor (juce::MouseCursor::DraggingHandCursor); repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    std::function<void (const juce::String&)> onHint;
    bool enabled() const;
private:
    GhostChordsProcessor& proc;
    int mask;
    juce::String label;
    juce::Colour colour;
    bool dragging = false;
};
} // namespace gcui

class GhostChordsEditor : public juce::AudioProcessorEditor, private juce::ChangeListener, private juce::Timer
{
public:
    explicit GhostChordsEditor (GhostChordsProcessor&);
    ~GhostChordsEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    /** used by the test harness to show the add-on rows on */
    void refreshAll();

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refreshAll(); }
    void timerCallback() override;
    void rebuildPalette();
    void rebuildBuilder();
    void layoutCards (std::vector<std::unique_ptr<gcui::ChordCard>>& cards, juce::Rectangle<int> area, int cols, int gap);
    gcui::ChordCard* makeCard (const gc::Chord& c, juce::Colour col);
    void hint (const juce::String& s) { hintText = s; repaint (hintArea); }
    juce::Colour moodColour() const;

    GhostChordsProcessor& proc;
    gcui::LookAndFeel lnf;

    // header
    juce::ComboBox keyBox, scaleBox, soundBox;
    gcui::PlayButton play;
    juce::ToggleButton follow { "Play with FL" }, linkBtn { "Send to Ghost plugins" };
    juce::Slider bpm;
    juce::Rectangle<int> logoArea, bpmArea;

    // moods
    juce::OwnedArray<juce::TextButton> moodButtons;

    // palette
    juce::Rectangle<int> paletteArea, builderArea, paletteHeader, builderHeader, paletteGrid, builderGrid;
    std::vector<std::unique_ptr<gcui::ChordCard>> paletteCards, builderCards;
    juce::OwnedArray<juce::TextButton> rootButtons;
    juce::ComboBox progBox;
    juce::TextButton generate { "GENERATE" };
    juce::String paletteKeyCache, builderKeyCache;
    int lastMood = 0;

    // progression
    juce::Rectangle<int> progArea;
    juce::TextButton clear { "CLEAR" };
    gcui::LabeledCombo rhythm { "CHORD RHYTHM" }, voicing { "VOICING" }, octave { "CHORD OCTAVE" };
    juce::ToggleButton humanize { "Humanize" }, chordBass { "Bass note in chords" };
    gcui::Strip strip;
    gcui::Roll roll;
    juce::ToggleButton hearC { "Chords" }, hearB { "Bass" }, hearM { "Top line" };
    juce::Rectangle<int> rollArea;

    // add-ons
    juce::Rectangle<int> addonArea, dragArea, hintArea;
    juce::ToggleButton melOn { "TOP LINE" }, bassOn { "BASS LINE" };
    gcui::LabeledCombo melStyle { "STYLE" }, melDensity { "DENSITY" }, melOct { "RANGE" }, bassStyle { "STYLE" }, bassOct { "OCTAVE" };
    juce::TextButton newMelody { "NEW MELODY" };
    std::unique_ptr<gcui::DragChip> dragChords, dragBass, dragMel, dragAll;
    juce::TextButton saveMidi { "SAVE .MID FILES" };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String hintText;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GhostChordsEditor)
};
