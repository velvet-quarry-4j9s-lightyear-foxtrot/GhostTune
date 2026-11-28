#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/TuneEngine.h"
#include "dsp/FxChain.h"
#include "../Shared/GhostLink.h"

class GhostTuneProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    GhostTuneProcessor();
    ~GhostTuneProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "GhostTune"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    ghost::PitchHistory& getHistory() { return engine.getHistory(); }
    std::array<bool, 12> getAllowedNotes() const;
    bool isMidiControlling() const { return midiControlling.load(); }

    static const juce::StringArray keyNames, scaleNames, voiceNames, delayNames;
    juce::String linkedText; // what GhostChords last sent, e.g. "A Minor"

private:
    ghost::TuneEngine engine;
    ghost::FxChain fx;
    juce::AudioBuffer<float> fxBuffer;
    juce::SmoothedValue<float> mixSmooth, gainSmooth;
    std::array<int, 128> heldMidi {};
    std::atomic<bool> midiControlling { false };
    int currentProgram = 1; // defaults = "Tune / Melodic Trap"

    void timerCallback() override;
    juce::int64 linkStamp = 0;
    ghost::TuneSettings readSettings();
    ghost::FxSettings readFx();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GhostTuneProcessor)
};
