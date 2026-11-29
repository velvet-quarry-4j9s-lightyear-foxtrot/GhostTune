#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "Separator.h"
#include "DrumSplit.h"
#include "Models.h"

namespace gsp
{
enum Lane { LVocals = 0, LDrums, LBass, LGuitar, LPiano, LOther, LKick, LSnare, LHats, LPerc, kLanes };
inline const juce::StringArray& laneNames()
{
    static const juce::StringArray n { "Vocals", "Drums", "Bass", "Guitar", "Piano", "Other", "Kick", "Snare / Clap", "Hi-Hats / Cymbals", "Toms / Perc" };
    return n;
}
inline juce::String laneFileName (int l) { static const char* n[] = { "Vocals", "Drums", "Bass", "Guitar", "Piano", "Other", "Kick", "Snare", "Hats", "Perc" }; return n[l]; }

/** One finished split: the stems (44.1 kHz stereo), their WAV files, and overview peaks for the UI. */
struct LaneSet
{
    std::array<std::shared_ptr<Buf>, kLanes> audio;
    std::array<juce::File, kLanes> files;
    std::array<std::vector<float>, kLanes> peaks; // max |x| per pixel bucket
    int length = 0;                                // samples at 44.1 kHz
    double bpm = 0; int keyRoot = -1; bool minor = false;
    juce::String title;
    juce::File folder;
    bool drumsSplit = false;
    bool has (int l) const { return audio[(size_t) l] != nullptr; }
};

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
} // namespace gsp

class GhostSplitProcessor : public juce::AudioProcessor, public juce::ChangeBroadcaster, private juce::Thread, private juce::AsyncUpdater
{
public:
    GhostSplitProcessor();
    ~GhostSplitProcessor() override;

    // ---- source + split job (message thread)
    bool loadSource (const juce::File& f);            // just remembers the file and reads its info
    juce::File source() const { return sourceFile; }
    juce::String sourceInfo() const { return sourceText; }
    bool startSplit();                                // false (with a reason in jobStatus) if it can't start
    void cancelSplit() { cancel.store (true); }
    bool busy() const { return isThreadRunning(); }
    float jobProgress() const { return progress.load(); }
    juce::String jobStatus() const { const juce::ScopedLock l (statusLock); return statusText; }
    juce::String jobEta() const;
    bool lastFailed() const { return failed.load(); }
    static bool canRead (const juce::File& f);

    // ---- results
    std::shared_ptr<const gsp::LaneSet> lanes() const { const juce::SpinLock::ScopedLockType l (laneLock); return current; }
    juce::StringArray allLaneFiles() const;
    bool exportTo (const juce::File& folder) const;

    // ---- models
    gsp::ModelDownloader downloader;
    bool modelsReadyFor (bool best, int stems) const { return best ? gsp::bestReady (stems) : gsp::fastReady(); }

    // ---- transport
    void setPreview (bool play) { previewing.store (play); }
    bool previewPlaying() const { return previewing.load(); }
    void seek (double fraction);
    double positionFraction() const;
    double positionSeconds() const { return playPos.load() / gsp::kModelRate; }
    float laneLevel (int l) const { return meters[(size_t) l].load(); }
    bool laneAudible (int l) const;

    juce::AudioProcessorValueTreeState apvts;
    float p (const char* id) const { return apvts.getRawParameterValue (id)->load(); }
    void setParam (const juce::String& id, float v) { if (auto* q = apvts.getParameter (id)) q->setValueNotifyingHost (q->convertTo0to1 (v)); }

    // ---- AudioProcessor
    const juce::String getName() const override { return "GhostSplit"; }
    void prepareToPlay (double sr, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    /** For tests: run the job synchronously on the calling thread. */
    void runJobNow() { run(); handleUpdateNowIfNeeded(); }

private:
    static BusesProperties makeBuses()
    {
        auto b = BusesProperties().withOutput ("Main", juce::AudioChannelSet::stereo(), true);
        for (int i = 0; i < gsp::kLanes; ++i) b = b.withOutput (gsp::laneNames()[i], juce::AudioChannelSet::stereo(), false);
        return b;
    }
    void run() override;                  // the split job
    void handleAsyncUpdate() override;    // job finished -> publish
    void setStatus (const juce::String& s) { const juce::ScopedLock l (statusLock); statusText = s; }
    void publish (std::shared_ptr<gsp::LaneSet> set);
    std::shared_ptr<gsp::LaneSet> loadFromFiles (const juce::File& folder, const juce::String& title, const std::array<bool, gsp::kLanes>& which) const;
    static void makePeaks (gsp::LaneSet& s);

    juce::File sourceFile;
    juce::String sourceText;
    juce::CriticalSection statusLock;
    juce::String statusText { "Drop a song or a drum loop in." };
    std::atomic<float> progress { 0 };
    std::atomic<bool> cancel { false }, failed { false };
    double jobStartMs = 0;

    struct Settings { bool songMode = true, best = false, splitDrums = false, sumMix = true, cleanLoop = true; int stems = 6; float cleanup = 0, drumStrength = 0.3f; };
    Settings jobSettings;
    std::shared_ptr<gsp::LaneSet> finished;     // produced by the job
    juce::String finishedError;

    mutable juce::SpinLock laneLock;
    std::shared_ptr<gsp::LaneSet> current;      // what the UI + audio see
    std::vector<std::shared_ptr<gsp::LaneSet>> retired; // freed later, never on the audio thread

    // audio
    double sampleRate = 44100;
    std::atomic<double> playPos { 0 };          // in 44.1 kHz samples
    std::atomic<bool> previewing { false };
    std::array<std::atomic<float>, gsp::kLanes> meters {};
    std::array<float, gsp::kLanes> smoothGain {}, smoothPanL {}, smoothPanR {};
    std::array<std::atomic<float>*, gsp::kLanes> pVol {}, pPan {}, pMute {}, pSolo {};
    std::atomic<float>* pMaster = nullptr; std::atomic<float>* pFollow = nullptr; std::atomic<float>* pStartBar = nullptr;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GhostSplitProcessor)
};
