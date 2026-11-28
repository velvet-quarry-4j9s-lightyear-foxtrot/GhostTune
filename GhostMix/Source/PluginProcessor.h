#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Strip.h"

class GhostMixProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    GhostMixProcessor();
    ~GhostMixProcessor() override { cancelPendingUpdate(); }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "GhostMix"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return role; }
    void setCurrentProgram (int index) override { loadRole (index, style, true); }
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ------------------------------------------------------------------ API for the editor
    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void loadRole (int roleIndex, int styleIndex, bool resetMacrosAndGain);
    void setArtist (int artistIndex);
    int getArtist() const { return artist; }
    int getRole() const { return role; }
    int getStyle() const { return style; }
    float getRoleTarget() const;
    bool isMasterRole() const;
    gm::StripParams effectiveParams();
    gm::Meters meters;
    double getSampleRateSafe() const { return currentSr; }

    // Auto Level
    void startAutoLevel() { learnRequest.store (true); }
    void cancelAutoLevel() { learnCancel.store (true); }
    std::atomic<int> learnPhase { 0 };          // 0 idle, 1 input, 2 output, 3 master
    std::atomic<float> learnProgress { 0 };     // 0..1 for the current phase
    std::atomic<float> learnInLufs { -100 }, learnOutLufs { -100 }, learnTrimSet { 0 }, learnOutSet { 0 };
    std::atomic<int> learnDoneCount { 0 };      // bumps every time a learn finishes
    std::atomic<bool> learnWasMaster { false };

private:
    void handleAsyncUpdate() override;
    void setParam (const char* id, float value);
    void runLearn (int n);

    gm::Strip strip;
    juce::AudioBuffer<float> work;
    std::vector<float> dryL, dryR;
    gm::Loudness inLoud, outLoud, dryLoud;
    gm::Delay dryDelay[2];
    float matchGain = 1.0f;
    double currentSr = 48000;
    int role = 0, style = 0, artist = 0;

    std::atomic<bool> learnRequest { false }, learnCancel { false };
    double phaseSeconds = 0; int settle = 0;
    std::atomic<float> pendingTrim { 0 }, pendingOut { 0 }, pendingDrive { 0 };
    std::atomic<int> pendingWhat { 0 };   // bit 1 trim, 2 out, 4 drive

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GhostMixProcessor)
};
