#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "Engine.h"
#include "Params.h"
#include "Pattern.h"
#include "Presets.h"
#include "../../Shared/GhostLink.h"
#include <unordered_map>
#include <string>

/** GhostChop: load a sample, match it to the project's BPM + key, chop it, play the chops on pads / MIDI,
    perform turntable moves, run it through the FX rack and drag the results into FL. */
class GhostChopProcessor : public juce::AudioProcessor, public juce::ChangeBroadcaster, private juce::Timer
{
public:
    GhostChopProcessor();
    ~GhostChopProcessor() override;

    juce::AudioProcessorValueTreeState apvts;

    // ---------------------------------------------------------------- sample
    bool loadFile (const juce::File& f, juce::String& error);
    bool loadBuffer (const gch::Buf& b, double sr, const juce::String& name, bool analyse = true);
    bool hasSample() const { return source != nullptr; }
    juce::String sampleName, samplePath;
    double sourceSR = 44100;
    double detectedBpm = 0, sampleBpm = 120;   // sampleBpm = what we use (you can halve / double / type it)
    gch::KeyResult key;                        // detected key of the sample
    void setSampleBpm (double bpm);

    // ---------------------------------------------------------------- key matching
    int targetKey = -1;                        // -1 = follow GhostChords, 0..11 major, 12..23 minor
    juce::String targetKeyName() const;
    bool targetKeyKnown() const;
    int keyShiftFor() const;                   // semitones to move the sample into the target key
    bool matchKey (juce::String& message);
    juce::String sampleKeyName() const;
    juce::String resultingKeyName() const;
    static juce::String keyLabel (int tonic, bool minor) { return gch::keyNames[(tonic % 12 + 12) % 12] + (minor ? " min" : " maj"); }

    // ---------------------------------------------------------------- slices
    std::array<gch::SliceSet, gch::kMaxSlices> slices {};
    std::vector<float> manual;                 // manual markers (0..1 of the prepared sample)
    int selected = 0;
    void editSlice (int i, const std::function<void (gch::SliceSet&)>& fn);
    void applyToAll (const gch::SliceSet& s);
    void applySliceOp (int op);
    void setManualMarkers (const std::vector<float>& m);  // switches to Manual mode
    std::shared_ptr<const gch::PlayData> playData() const { const juce::ScopedLock sl (dataLock); return current; }
    int numSlices() const { auto d = playData(); return d ? d->numSlices() : 0; }

    // ---------------------------------------------------------------- pattern
    int patternStyle = 1, patternBars = 2; juce::uint32 patternSeed = 1; float swing = 0;
    std::vector<gch::PEvent> pattern() const { const juce::ScopedLock sl (dataLock); return patternEvents; }
    void rebuildPattern();
    void setPlaying (bool p) { playing = p; if (! p) stopAll = true; }
    bool isPlaying() const { return playing; }
    bool followHost = true;
    double playheadBeat() const { return playhead.load(); }

    // ---------------------------------------------------------------- pads / perform
    void trigger (int slice, bool on, float vel = 0.85f);
    std::atomic<bool> scratching { false };
    std::atomic<float> scratchSpeed { 0 };
    float globalSpeed() const { return speedNow.load(); }
    int playheads (float* out, int max) const;
    int lastSlicePlayed() const { return lastSlice.load(); }

    // ---------------------------------------------------------------- presets
    void loadPreset (int i);
    int presetIndex = 0;

    // ---------------------------------------------------------------- export (files land in a temp folder)
    juce::File exportSliceWav (int slice);
    juce::File exportPatternWav();
    juce::File exportFullWav();
    juce::File exportPatternMidi();
    int saveAllSlices (const juce::File& folder);

    // ---------------------------------------------------------------- status
    bool isRendering() const { return rendering.load(); }
    double hostBpm() const { return bpmNow.load(); }
    juce::String status;
    void service();                            // timer work (re-render, re-slice, link); public for tests
    void waitForRender (int timeoutMs = 30000);

    // ---------------------------------------------------------------- AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "GhostChop"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }
    int getNumPrograms() override { return (int) gch::chopPresets().size(); }
    int getCurrentProgram() override { return presetIndex; }
    void setCurrentProgram (int i) override { loadPreset (i); }
    const juce::String getProgramName (int i) override { return juce::isPositiveAndBelow (i, getNumPrograms()) ? juce::String (gch::chopPresets()[(size_t) i].name) : juce::String(); }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    float p (const std::string& id) const { auto it = params.find (id); return it != params.end() ? it->second->load() : 0.0f; }
    void setParam (const juce::String& id, float realValue);

private:
    struct RenderRequest
    {
        std::shared_ptr<const gch::Buf> src; double srcSR = 44100, hostSR = 44100;
        float trimS = 0, trimE = 1; bool reverse = false; int mode = 0;
        double sampleBpm = 120, hostBpm = 120; bool match = true; double speed = 1, semis = 0;
    };
    class Renderer;
    void timerCallback() override { service(); }
    juce::String renderSignature() const;
    RenderRequest makeRequest() const;
    void requestRender();
    void rebuildSlices();
    void publish (std::shared_ptr<gch::PlayData> d);
    gch::Buf regionBuffer() const;
    gch::PerfSettings readPerf() const;
    gch::FxSettings readFx() const;
    std::vector<double> sliceBeats() const;
    gch::Buf renderOffline (const std::vector<gch::PEvent>& ev, double lengthBeats, double tailSec);
    juce::File tempFile (const juce::String& name) const;

    std::unordered_map<std::string, std::atomic<float>*> params;
    std::shared_ptr<const gch::Buf> source;
    std::shared_ptr<const gch::Buf> prepared;
    double preparedRegionLen = 1;
    juce::String lastRenderSig, lastSliceSig;
    std::unique_ptr<Renderer> renderer;
    std::atomic<bool> rendering { false };
    double sr = 44100;

    mutable juce::CriticalSection dataLock;
    std::shared_ptr<gch::PlayData> current;
    std::vector<gch::PEvent> patternEvents;
    double patternTotal = 8;

    // audio thread side
    juce::SpinLock swapLock;
    std::shared_ptr<gch::PlayData> pendingPlay, audioPlay;
    std::vector<std::shared_ptr<gch::PlayData>> retired;
    std::vector<gch::PEvent> pendingPattern, audioPattern; bool patternDirty = false; double pendingTotal = 8, audioTotal = 8;
    gch::ChopEngine engine;
    struct AE { int at; int slice; bool on; float vel; };
    std::vector<AE> aev;
    struct Off { double at; int slice; };
    std::vector<Off> offs;
    juce::AbstractFifo trigFifo { 128 };
    struct Trig { int slice; bool on; float vel; };
    std::array<Trig, 128> trigBuf {};
    std::atomic<bool> playing { false }, stopAll { false };
    std::atomic<double> playhead { -1 }, bpmNow { 120 };
    std::atomic<float> speedNow { 1 };
    std::atomic<int> lastSlice { -1 };
    std::array<std::atomic<float>, 4> heads {};
    std::atomic<int> numHeads { 0 };
    double pos = 0; bool wasHostPlaying = false;

    ghostlink::State link; juce::int64 linkStamp = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GhostChopProcessor)
};
