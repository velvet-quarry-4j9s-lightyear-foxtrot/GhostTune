#pragma once
// GhostSplit AI stem separation: Demucs v4 (Hybrid Transformer, Meta AI) as ONNX graphs, run with ONNX Runtime
// on the CPU using all cores.
//   FAST = htdemucs_6s (one model, 6 stems in one pass)
//   BEST = htdemucs_ft (four fine-tuned specialists, one per stem) + htdemucs_6s for guitar / piano
#include "Spectral.h"
#include <array>
#include <atomic>
#include <functional>

namespace gsp
{
enum StemId { Vocals = 0, Drums, Bass, Guitar, Piano, Other, kStems };
inline const juce::StringArray& stemNames() { static const juce::StringArray n { "Vocals", "Drums", "Bass", "Guitar", "Piano", "Other" }; return n; }

constexpr int kModelRate = 44100;

struct SplitRequest
{
    bool best = false;       // BEST (fine-tuned bag) vs FAST (6-source model)
    int stems = 6;           // 4 (vocals / drums / bass / other) or 6 (+ guitar, piano)
    bool sumToMix = true;    // stems add back up to the original exactly
    float cleanup = 0.0f;    // 0..1 extra bleed removal (spectral masks), still sums to the mix
    int threads = 0;         // 0 = auto
};

struct ModelPaths
{
    juce::File runtime;                 // the ONNX Runtime shared library
    juce::File sixStem;                 // htdemucs_6s
    std::array<juce::File, 4> ft;       // drums, bass, other, vocals (demucs source order)
};

class Separator
{
public:
    using Progress = std::function<void (float fraction, const juce::String& stage)>;

    /** mix must be stereo at 44.1 kHz. Fills `out` / `produced`. Returns an empty string on success, otherwise
        the error ("Cancelled" when cancelled). */
    static juce::String run (const Buf& mix, const SplitRequest& req, const ModelPaths& models, const std::atomic<bool>& cancel,
                             Progress progress, std::array<Buf, kStems>& out, std::array<bool, kStems>& produced);

    /** Stems -> stems that add up to the mix (residual shared out by spectral masks) with optional extra bleed
        clean-up. Works on any set of stems. */
    static void refine (const Buf& mix, std::vector<Buf*> stems, bool sumToMix, float cleanup, const std::atomic<bool>* cancel = nullptr);

    static int defaultThreads();

    /** Runs any Demucs-style ONNX model ("mix" (1,2,N) -> "stems" (1,S,2,N)) over a whole stereo 44.1 kHz mix with
        overlap-add. Exposed for the tests. Throws std::runtime_error, or returns empty on cancel. */
    static std::vector<Buf> runOnnx (const juce::File& runtime, const juce::File& model, const Buf& mix, int threads,
                                     const std::atomic<bool>& cancel, const std::function<void (float)>& progress);

    /** ONNX Runtime version string, or empty if the library can't be loaded. */
    static juce::String runtimeVersion (const juce::File& runtime);
};
} // namespace gsp
