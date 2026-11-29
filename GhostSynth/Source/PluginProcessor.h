#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"
#include "Fx.h"
#include "Presets.h"
#include <unordered_map>
#include <string>

/** GhostSynth: wavetable synth with macros, mod matrix, FX and a preset library. */
class GhostSynthProcessor : public juce::AudioProcessor, public juce::ChangeBroadcaster
{
public:
    GhostSynthProcessor();
    ~GhostSynthProcessor() override = default;

    juce::AudioProcessorValueTreeState apvts;
    juce::MidiKeyboardState keyboard;

    // presets
    void loadFactoryPreset (int index);
    bool loadUserPreset (const juce::File& f);
    bool saveUserPreset (const juce::String& name);
    static juce::File userPresetDir();
    juce::Array<juce::File> userPresets() const;
    juce::String presetName = "Init", presetCategory = "Init";
    juce::StringArray macroNames { "Tone", "Shape", "Space", "Grit" };
    int factoryIndex = 0;

    // wavetables
    const gs::Wavetable* tableFor (int osc) const; // message thread (for drawing)
    bool importWavetable (int osc, const juce::File& f, juce::String& error);
    juce::String importedName (int osc) const { const juce::ScopedLock sl (tableLock); return imported[osc] ? imported[osc]->name : juce::String(); }

    int activeVoices() const { return voicesNow.load(); }
    float outputPeak() { return peak.exchange (0.0f); }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "GhostSynth"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 4.0; }
    int getNumPrograms() override { return (int) gs::presets().size(); }
    int getCurrentProgram() override { return factoryIndex; }
    void setCurrentProgram (int i) override { loadFactoryPreset (i); }
    const juce::String getProgramName (int i) override { return juce::isPositiveAndBelow (i, (int) gs::presets().size()) ? gs::presets()[(size_t) i].name : juce::String(); }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

private:
    gs::Patch readPatch (double bpm);
    gs::FxP readFx (const gs::Engine& e);
    std::unique_ptr<juce::XmlElement> stateXml();
    void restoreXml (const juce::XmlElement&);
    float v (const std::string& id) const { auto it = params.find (id); return it != params.end() ? it->second->load() : 0.0f; }

    std::unordered_map<std::string, std::atomic<float>*> params; // std::string keys: short ids stay allocation-free on the audio thread
    gs::Engine engine;
    gs::Fx fx;
    std::shared_ptr<const std::vector<gs::Wavetable>> builtin;
    juce::CriticalSection tableLock;
    std::shared_ptr<gs::Wavetable> imported[2];
    juce::SpinLock audioTableLock;
    std::shared_ptr<gs::Wavetable> audioImported[2];
    std::atomic<int> voicesNow { 0 };
    std::atomic<float> peak { 0 };
    double sr = 44100;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GhostSynthProcessor)
};
