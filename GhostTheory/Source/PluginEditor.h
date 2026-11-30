#pragma once
#include "PluginProcessor.h"
#include "Ui.h"
#include "../../Shared/GhostUI.h"

class GhostTheoryEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit GhostTheoryEditor (GhostTheoryProcessor&);
    ~GhostTheoryEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;
    void showTab (int i);
    juce::Component* tabContent (int i) { return juce::isPositiveAndBelow (i, (int) pages.size()) ? pages[(size_t) i].get() : nullptr; }

private:
    void timerCallback() override;
    GhostTheoryProcessor& proc;
    ghostui2::LookAndFeel lnf;
    gth::Ctx ctx;
    juce::OwnedArray<juce::TextButton> tabs;
    std::vector<std::unique_ptr<juce::Component>> pages;
    std::unique_ptr<juce::Component> keyboardBar;
    int current = 0;
    juce::String toastText; double toastUntil = 0;
};
