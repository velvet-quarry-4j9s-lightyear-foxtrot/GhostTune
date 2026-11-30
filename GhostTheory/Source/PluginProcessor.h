#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "Theory.h"
#include "Lesson.h"
#include "Progress.h"
#include "Sound.h"

class GhostSynthProcessor;

/** GhostTheory: a music theory course (beginner to expert) plus lessons for every Ghost plugin,
    with a built-in GhostSynth for the sound design course. */
class GhostTheoryProcessor : public juce::AudioProcessor, private juce::MidiKeyboardState::Listener
{
public:
    GhostTheoryProcessor();
    ~GhostTheoryProcessor() override;

    // ---------------------------------------------------------------- content + progress (message thread)
    gth::Course theory, plugins;
    gth::Progress progress;
    void saveProgress() { progress.save(); }
    static juce::StringArray contentFiles (const juce::String& prefix);
    static juce::MemoryBlock bravuraFont();

    // ---------------------------------------------------------------- sound
    juce::MidiKeyboardState keyboard;          // on-screen keys + host MIDI (so a MIDI keyboard answers quizzes)
    void play (std::shared_ptr<gth::Clip> c) { player.play (std::move (c)); }
    void stopPlaying() { player.stop(); }
    int playingId() const { return player.playingId(); }
    double playPosition() const { return player.position(); }
    std::atomic<bool> labActive { false };     // live notes go to the lab GhostSynth instead of the piano
    GhostSynthProcessor& lab() { return *labSynth; }

    /** Note-ons from any source (host MIDI, on-screen keys), for quizzes. UI thread pops them. */
    struct NoteEvent { int note; bool on; double time; };
    std::vector<NoteEvent> popNoteEvents();

    // ---------------------------------------------------------------- AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "GhostTheory"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    int lastTab = 0;

private:
    void handleNoteOn (juce::MidiKeyboardState*, int, int note, float) override;
    void handleNoteOff (juce::MidiKeyboardState*, int, int note, float) override;

    gth::Keys keys;
    gth::Drums drums;
    gth::ClipPlayer player;
    std::unique_ptr<GhostSynthProcessor> labSynth;
    juce::AudioBuffer<float> labBuf;
    juce::MidiBuffer labMidi, liveMidi;
    double sr = 48000;
    juce::AbstractFifo noteFifo { 256 };
    std::array<NoteEvent, 256> noteBuf;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GhostTheoryProcessor)
};
