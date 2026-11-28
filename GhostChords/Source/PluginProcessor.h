#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "Generate.h"
#include "Synth.h"
#include "../../Shared/GhostLink.h"

/** GhostChords: mood-based chord palette + next-chord builder + bass/top-line generator.
    Progressions play through a built-in preview synth (and out as MIDI) and are dragged into FL as .mid files. */
class GhostChordsProcessor : public juce::AudioProcessor, public juce::ChangeBroadcaster
{
public:
    GhostChordsProcessor();
    ~GhostChordsProcessor() override = default;

    // ---- model (message thread). Every setter regenerates the notes and broadcasts a change.
    struct Model
    {
        int mood = 0;               // index into gc::moods(), or -1 = ALL CHORDS tab
        int allRoot = 0;            // root shown on the ALL CHORDS tab (relative to key)
        gc::Options opt;
        std::vector<gc::Slot> slots;
        int selected = -1;          // selected progression slot
        int sound = 0;              // preview sound for chords
        bool followHost = true;
        bool muteChords = false, muteBass = false, muteMelody = false;
        double standaloneBpm = 140;
        bool sendLink = true;       // share key + chords with GhostTune / GhostDrums
    };
    const Model& model() const { return m; }
    void update (const std::function<void (Model&)>& fn, bool regenerate = true);
    void setMood (int mood, bool applyDefaults);
    void setKey (int root, int scale);
    void addChord (const gc::Chord& c, bool replaceSelected);
    void removeSlot (int i);
    void loadProgression (const std::vector<gc::Slot>& s);
    std::vector<gc::Note> notes() const { const juce::ScopedLock sl (noteLock); return generated; }

    /** writes a temp .mid for dragging. part mask: 1 chords, 2 bass, 4 melody */
    juce::File makeMidiFile (int partMask, const juce::String& label) const;
    juce::String fileBaseName() const;

    // ---- preview
    void audition (const std::vector<int>& pitches, bool on);
    void auditionChord (const gc::Chord& c, bool on);
    void setPlaying (bool p) { playing = p; if (! p) stopAll = true; }
    bool isPlaying() const { return playing; }
    double playheadBeat() const { return playhead.load(); }
    double currentBpm() const { return bpmNow.load(); }
    bool hostIsPlaying() const { return hostPlaying.load(); }
    bool isStandalone() const { return wrapperType == wrapperType_Standalone; }

    // ---- AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "GhostChords"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 1.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

private:
    void regenerate();
    void publishLink();
    juce::String lastLinkSig;
    void renderTimeline (juce::MidiBuffer& out, double startBeat, double beats, int numSamples, double total);

    Model m;
    juce::CriticalSection noteLock;
    std::vector<gc::Note> generated;

    // audio thread copy
    juce::SpinLock swapLock;
    std::vector<gc::Note> pending; bool pendingDirty = false; double pendingTotal = 0;
    std::vector<gc::Note> playNotes;
    double playTotal = 0;
    struct Active { int pitch, part; double off; };
    std::vector<Active> active;

    std::atomic<bool> playing { false }, stopAll { false }, hostPlaying { false };
    std::atomic<double> playhead { -1.0 }, bpmNow { 140.0 };
    std::atomic<int> soundType { 0 };
    std::atomic<bool> follow { true }, muteC { false }, muteB { false }, muteM { false };
    std::atomic<double> standaloneBpm { 140.0 };
    double pos = 0, sr = 44100;
    bool wasHostPlaying = false;

    struct AudEvent { int pitch; bool on; };
    juce::AbstractFifo audFifo { 256 };
    std::array<AudEvent, 256> audBuf {};
    std::vector<int> auditioning;

    juce::Synthesiser keys, bass, lead;
    juce::Reverb reverb;
    juce::AudioBuffer<float> partBuf;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GhostChordsProcessor)
};
