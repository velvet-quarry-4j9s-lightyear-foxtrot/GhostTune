#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Pattern.h"
#include "Kit.h"
#include "../../Shared/GhostLink.h"

/** GhostDrums: genre drum pattern generator with a built-in kit. Lanes drag into FL as MIDI. */
class GhostDrumsProcessor : public juce::AudioProcessor, public juce::ChangeBroadcaster, private juce::Timer
{
public:
    GhostDrumsProcessor();
    ~GhostDrumsProcessor() override = default;

    struct Model
    {
        gd::Pattern pattern;
        gd::GenOptions gen;
        float swing = 0;
        int kit = 0;
        float decay808 = 0.5f;
        int keyRoot = 9;          // 808 key (A)
        int octave808 = 0;        // 0 = FL sampler (C4-B4), 1 = mid (C3-B3), 2 = low synth (C2-B2)
        bool link808 = true;      // follow GhostChords chord changes
        bool followHost = true;
        double standaloneBpm = 145;
        std::array<bool, gd::kLanes> mute {};
    };
    const Model& model() const { return m; }
    void update (const std::function<void (Model&)>& fn);
    void generateAll (bool newSeed);
    void generateLane (int lane);
    void setStyle (int style);

    std::vector<gd::DNote> notes() const { const juce::ScopedLock sl (noteLock); return generated; }
    gd::ExportOptions exportOptions() const;
    juce::File makeMidiFile (int laneMask, bool gm, const juce::String& label) const;
    juce::String fileBaseName() const;
    juce::String linkStatus() const { return linkText; }
    bool linkActive() const { return m.link808 && linkState.valid && ! linkState.chordRoots.empty(); }

    void audition (int lane);
    void setPlaying (bool p) { playing = p; if (! p) stopAll = true; }
    bool isPlaying() const { return playing; }
    double playheadBeat() const { return playhead.load(); }
    double currentBpm() const { return bpmNow.load(); }
    bool isStandalone() const { return wrapperType == wrapperType_Standalone; }

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "GhostDrums"; }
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
    void timerCallback() override;
    void regenerate();

    Model m;
    ghostlink::State linkState;
    juce::int64 linkStamp = 0;
    juce::String linkText;

    juce::CriticalSection noteLock;
    std::vector<gd::DNote> generated;
    juce::SpinLock swapLock;
    std::vector<gd::DNote> pending; bool pendingDirty = false; double pendingTotal = 32;
    std::vector<gd::DNote> playNotes;
    double playTotal = 32;
    struct Ev { int offset; int type; int lane; int pitch; int vel; bool glide; double start; }; // type 0 on, 1 808 off
    std::vector<Ev> events;
    struct Off { double at; int lane, pitch; double start; };
    std::vector<Off> offs;
    double last808Start = -1;

    std::atomic<bool> playing { false }, stopAll { false }, follow { true };
    std::atomic<double> playhead { -1.0 }, bpmNow { 145.0 }, standaloneBpm { 145.0 };
    double pos = 0, sr = 44100;
    bool wasHostPlaying = false;

    juce::AbstractFifo audFifo { 64 };
    std::array<int, 64> audBuf {};

    gd::Kit kit;
    std::atomic<int> kitType { 0 };
    std::atomic<float> decay808 { 0.5f };
    std::array<std::atomic<bool>, gd::kLanes> muteA {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GhostDrumsProcessor)
};
