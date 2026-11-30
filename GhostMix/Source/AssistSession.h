#pragma once
// The master GhostMix's ASSIST engine: captures every linked GhostMix, analyses on a background thread,
// then applies the proposals you tick (with undo and before/after).
#include <juce_audio_processors/juce_audio_processors.h>
#include "Assist.h"
#include <map>

class GhostMixProcessor;

namespace gm
{
class AssistSession : private juce::Thread
{
public:
    explicit AssistSession (GhostMixProcessor& owner);
    ~AssistSession() override;

    // ---------------------------------------------------------------- references (up to 3)
    static constexpr int maxRefs = 3;
    /** Loads + analyses a reference song on a background thread. slot 0..2. */
    void loadReference (int slot, const juce::File& file);
    void clearReference (int slot);
    std::vector<assist::Reference> getReferences() const;
    std::atomic<int> refsVersion { 0 };
    std::atomic<int> refLoading { -1 };   // slot being analysed, -1 none

    // ---------------------------------------------------------------- analysis
    enum Phase { idle = 0, waiting = 1, recording = 2, analysing = 3, done = 4, failed = 5 };
    /** Message thread. seconds = loop length to capture (all tracks at once while the song plays). */
    void startAnalyze (double seconds = 12.0);
    void cancelAnalyze();
    std::atomic<int> phase { idle };
    std::atomic<float> progress { 0 };
    std::atomic<int> linkedCount { 0 };
    juce::String getStatus() const;

    std::atomic<int> reportVersion { 0 };
    assist::Report getReport() const;
    void setSelected (int index, bool selected);

    // ---------------------------------------------------------------- apply / undo
    /** Message thread. Applies the ticked proposals. Returns how many knob changes were made. */
    int applySelected();
    bool canUndo() const { return ! before.empty(); }
    void undo();
    /** Flip between the mix before and after the last apply (to hear the difference). */
    void toggleBeforeAfter();
    bool isShowingBefore() const { return showingBefore; }
    bool hasApplied() const { return appliedOnce; }

    // ---------------------------------------------------------------- state
    void saveState (juce::ValueTree& state) const;
    void loadState (juce::ValueTree& state);

    /** Test hook: run the analysis synchronously on already-captured slots. */
    void analyseNowForTests() { analyseCaptured(); }

private:
    void run() override;
    void analyseCaptured();
    GhostMixProcessor* findOwner (int slot) const;
    void setStatus (const juce::String& s) { const juce::ScopedLock l (lock); status = s; }

    GhostMixProcessor& owner;
    juce::CriticalSection lock;
    std::vector<assist::Reference> refs;       // size maxRefs; ok=false means empty
    assist::Report report;
    juce::String status;
    double captureSeconds = 12.0;
    std::vector<assist::Track> snapshot;       // track info taken when ANALYZE was pressed
    std::map<int, std::map<juce::String, float>> before, applied;
    bool showingBefore = false, appliedOnce = false;
    juce::ThreadPool refPool { 1 };
};
} // namespace gm
