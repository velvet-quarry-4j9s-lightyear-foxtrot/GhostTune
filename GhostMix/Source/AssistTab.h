#pragma once
// The ASSIST tab: teal-coloured so it reads as separate from GhostMix's own settings.
// On the master GhostMix: references, ANALYZE, scores, suggestions, apply/undo, translation checks, song energy.
// On every other GhostMix: link status, this track's ASSIST fixes, the lock, and what the master said about it.
#include "PluginEditor.h"
#include "AssistSession.h"

namespace gmui
{
const juce::Colour teal     { 0xff5ce1e6 };
const juce::Colour tealDark { 0xff0f2a2c };

/** Draws the three ASSIST fix bands of one GhostMix. */
class FixCurve : public juce::Component, private juce::Timer
{
public:
    explicit FixCurve (GhostMixProcessor& p) : proc (p) { startTimerHz (12); }
    void paint (juce::Graphics&) override;
private:
    void timerCallback() override { repaint(); }
    GhostMixProcessor& proc;
};

/** This track's fixes + lock (shown on every GhostMix; on the master behind the MY FIXES switch). */
class TrackAssistView : public juce::Component, private juce::Timer
{
public:
    explicit TrackAssistView (GhostMixProcessor& p);
    void paint (juce::Graphics&) override;
    void resized() override;
private:
    void timerCallback() override;
    GhostMixProcessor& proc;
    ParamControl fixesOn, allow, duckSrc;
    std::vector<std::unique_ptr<ParamControl>> knobs;
    FixCurve curve;
    juce::TextButton clearFixes { "RESET FIXES" };
    juce::String linkText;
    juce::StringArray diagnosis;
    juce::Rectangle<int> headArea, diagArea, bandArea;
};

class AssistTab : public juce::Component, private juce::Timer, private juce::ListBoxModel, public juce::FileDragAndDropTarget
{
public:
    explicit AssistTab (GhostMixProcessor& p);
    ~AssistTab() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return proc.isMasterRole(); }
    void filesDropped (const juce::StringArray& files, int, int) override;
private:
    void timerCallback() override;
    void layoutMaster (juce::Rectangle<int>);
    // list
    int getNumRows() override { return (int) report.proposals.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void paintTonal (juce::Graphics&, juce::Rectangle<float>);
    void paintEnergy (juce::Graphics&, juce::Rectangle<float>);
    void pickReference (int slot);

    GhostMixProcessor& proc;
    bool wasMaster = false, showMyFixes = false;
    TrackAssistView trackView;
    // master widgets
    juce::TextButton viewDoctor { "MIX DOCTOR" }, viewFixes { "MY FIXES" };
    juce::TextButton refButtons[3], refClear[3];
    juce::TextButton analyze { "ANALYZE" }, cancel { "CANCEL" };
    juce::ComboBox length;
    juce::TextButton apply { "APPLY SELECTED" }, undo { "UNDO" }, beforeAfter { "BEFORE / AFTER" }, selAll { "ALL" }, selNone { "NONE" };
    juce::TextButton mon[5];
    juce::TextButton scan { "SCAN SONG" };
    juce::ListBox list { "suggestions", this };
    std::unique_ptr<juce::FileChooser> chooser;
    gm::assist::Report report;
    std::vector<gm::assist::Reference> refs;
    int shownReport = -1, shownRefs = -1;
    juce::String status, energyText;
    juce::Rectangle<int> refArea, analyzeArea, scoreArea, listArea, tonalArea, energyArea, notesArea, bottomArea, progressArea, monLabelArea;
    std::vector<float> energy;
};
} // namespace gmui
