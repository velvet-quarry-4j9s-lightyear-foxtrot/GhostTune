#pragma once
#include "PluginProcessor.h"
#include "../../Shared/GhostControls.h"

namespace gspui
{
using namespace ghostui2;
juce::Colour laneColour (int lane);

/** A row of buttons bound to a choice parameter (SONG | DRUM LOOP etc.). */
class Tabs : public juce::Component
{
public:
    Tabs (GhostSplitProcessor& p, const juce::String& id, juce::StringArray labels, juce::Colour c);
    void resized() override;
    void refresh();
    std::function<void()> onChange;
private:
    GhostSplitProcessor& proc; juce::String paramId; juce::Colour colour;
    juce::OwnedArray<juce::TextButton> buttons;
};

class LaneRow : public juce::Component
{
public:
    LaneRow (GhostSplitProcessor& p, int lane);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent& e) override { mouseDown (e); }
    std::function<void (const juce::String&)> onHint;
    int lane;
private:
    juce::Rectangle<int> waveArea, meterArea;
    GhostSplitProcessor& proc;
    juce::TextButton mute { "M" }, solo { "S" };
    juce::Slider vol, pan;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> mA, sA;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> vA, pA;
    DragOut drag;
};
} // namespace gspui

class GhostSplitEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::ChangeListener, private juce::Timer
{
public:
    explicit GhostSplitEditor (GhostSplitProcessor&);
    ~GhostSplitEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragHover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dragHover = false; repaint(); }
    void refresh();
    void pump() { timerCallback(); } // tests
private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override { refresh(); }
    void timerCallback() override;
    void hint (const juce::String& s) { hintText = s; repaint (hintArea); }
    void layoutLanes();

    GhostSplitProcessor& proc;
    gspui::LookAndFeel lnf;
    juce::TextButton loadBtn { "LOAD" }, splitBtn { "SPLIT" }, cancelBtn { "CANCEL" }, downloadBtn { "DOWNLOAD" }, importBtn { "IMPORT" },
                     exportBtn { "EXPORT..." }, folderBtn { "SHOW FOLDER" };
    gspui::Tabs modeTabs, qualityTabs, stemTabs;
    std::unique_ptr<gspui::ParamControl> splitDrums, cleanLoop, sumMix, cleanup, drumStrength, follow;
    juce::Slider startBar, master;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> startBarA, masterA;
    gspui::PlayButton playBtn;
    gspui::DragOut dragAll { "DRAG ALL", gspui::accent2 };
    juce::OwnedArray<gspui::LaneRow> rows;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Rectangle<int> logoArea, fileArea, modelArea, settingsArea, progressArea, transportArea, lanesArea, hintArea, timeArea, infoArea, startBarCaption, masterCaption;
    juce::String hintText;
    bool dragHover = false, wasBusy = false, wasDl = false;
    std::shared_ptr<const gsp::LaneSet> shownSet;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GhostSplitEditor)
};
