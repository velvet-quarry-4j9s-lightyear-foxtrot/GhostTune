#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "Params.h"
#include "../../GhostChords/Source/Synth.h"
#include "../../GhostDrums/Source/Kit.h"
#include "../../Shared/GhostLink.h"
#include <unordered_map>
#include <string>

/** GhostDub: sing / hum / beatbox into the mic -> MIDI notes, chords or drum triggers (Dubler-style). */
class GhostDubProcessor : public juce::AudioProcessor, public juce::ChangeBroadcaster, private juce::Timer
{
public:
    GhostDubProcessor();
    ~GhostDubProcessor() override = default;

    juce::AudioProcessorValueTreeState apvts;
    float p (const std::string& id) const { auto it = params.find (id); return it != params.end() ? it->second->load() : 0.0f; }
    void setParam (const juce::String& id, float v) { if (auto* rp = apvts.getParameter (id)) rp->setValueNotifyingHost (rp->convertTo0to1 (v)); }

    // live view data (audio -> UI)
    struct UiFrame { float midi, clarity, rmsDb; short outNote; short trigger; };
    int readUiFrames (UiFrame* dest, int max);
    float inputDb() const { return inDb.load(); }
    int currentNote() const { return curNote.load(); }
    std::vector<int> currentChord() const { const juce::SpinLock::ScopedLockType l (chordLock); return chordUi; }

    // calibration + key finder
    void calibrate() { calibCount = 0; calibrating = true; }
    bool isCalibrating() const { return calibrating.load(); }
    gdb::KeyFinder::Result keyGuess() const { return keyFinder.find(); }
    double keySeconds() const { return keyFinder.seconds(); }
    void applyKeyGuess();
    void resetKeyFinder() { keyFinder.clear(); }
    juce::String linkText() const { return linkName; }

    // beatbox training
    void trainSlot (int slot, int hits = 8);
    void clearSlot (int slot);
    int trainCount (int slot) const;
    int armedSlot() const { return bb.arm; }
    int lastTrigger() const { return lastTrig.load(); }

    // take recording
    struct TakeNote { int note; double start, len; int vel; };
    struct TakeBend { double at; int value; };
    void setRecording (bool r);
    bool isRecording() const { return recording.load(); }
    void clearTake();
    std::vector<TakeNote> take() const { const juce::ScopedLock sl (takeLock); return takeNotes; }
    juce::File exportTake();
    double takeLength() const;

    void service(); // timer work, public for tests

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "GhostDub"; }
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
    void timerCallback() override { service(); }
    void doHop (int offset);
    void emit (int offset, int type, int note, int value, int late = 0);
    void chordOn (int offset, int sung, int vel, int late = 0);
    void chordOff (int offset, int late = 0);
    gdb::NoteParams noteParams() const;
    gdb::ChordParams chordParams() const;

    std::unordered_map<std::string, std::atomic<float>*> params;
    double sr = 48000;
    int hopLen = 192;
    gdb::PitchTracker tracker;
    gdb::NoteTracker notes;
    gdb::Beatbox bb;
    mutable juce::SpinLock bbLock;
    gdb::KeyFinder keyFinder;

    std::vector<float> ring; std::int64_t abs = 0, blockStart = 0; int hopCount = 0;
    std::vector<float> frameTmp, monoIn;
    std::vector<gdb::Ev> ev;
    struct Sched { std::int64_t at; int type, note, value; };
    std::vector<Sched> sched;
    std::vector<int> chordNotes, prevVoicing;
    mutable juce::SpinLock chordLock; std::vector<int> chordUi;
    int lastMode = -1, ccExprLast = -1, ccVowelLast = -1, hopIndex = 0;

    juce::AbstractFifo uiFifo { 4096 };
    std::vector<UiFrame> uiBuf;
    std::atomic<float> inDb { -100 };
    std::atomic<int> curNote { -1 }, lastTrig { -1 };

    std::atomic<bool> calibrating { false };
    std::array<float, 512> calib {}; std::atomic<int> calibCount { 0 };

    // recording
    struct RecEv { int type, note, value; double beat; };
    juce::AbstractFifo recFifo { 8192 };
    std::vector<RecEv> recBuf;
    std::atomic<bool> recording { false };
    std::atomic<bool> recStartPending { false };
    double recFree = 0; bool hostPlayingNow = false; double ppqNow = 0, bpmNow = 120;
    mutable juce::CriticalSection takeLock;
    std::vector<TakeNote> takeNotes; std::vector<TakeBend> takeBends;
    std::map<int, std::pair<double, int>> openNotes;
    double takeBase = -1;

    // monitor
    juce::Synthesiser synth;
    std::atomic<int> soundType { 0 };
    gd::Kit kit;
    juce::MidiBuffer synthMidi;

    ghostlink::State link; juce::int64 linkStamp = 0; juce::String linkName;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GhostDubProcessor)
};
