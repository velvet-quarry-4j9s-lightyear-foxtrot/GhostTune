#pragma once
// GhostDub beatbox triggers: onset detection + a trainable nearest-neighbour classifier on your own sounds.
#include "Notes.h"
#include <functional>

namespace gdb
{
constexpr int kSlots = 6, kFeat = 20, kMaxTrain = 16;
inline const juce::StringArray& slotNames() { static const juce::StringArray n { "KICK", "SNARE", "HI-HAT", "OPEN HAT", "CLAP", "PERC" }; return n; }
inline int slotDefaultNote (int s) { static const int n[] = { 36, 38, 42, 46, 39, 37 }; return n[s]; }

using Feature = std::array<float, kFeat>;

class Beatbox
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        featLen = 1; while (featLen < (int) (sr * 0.02)) featLen <<= 1; // ~21 ms
        order = 0; while ((1 << order) < featLen) ++order;
        fft = std::make_unique<juce::dsp::FFT> (order);
        buf.assign ((size_t) featLen * 2, 0.0f);
        recent.fill (-100.0f); lastOnset = -1000000; pending = -1;
    }

    std::array<std::vector<Feature>, kSlots> train;
    int arm = -1;          // slot being trained (-1 = none)
    int armLeft = 0;
    float sensitivity = 0.5f;
    float gateDb = -45;
    std::function<void (int slot)> onTrained; // called (audio thread) each time a training hit is captured

    /** Called once per analysis hop. get(i) returns input sample at absolute index i. Returns a slot (and fills
        vel + late) when a hit is recognised, else -1. */
    int hop (std::int64_t absNow, int hopLen, const std::function<float (std::int64_t)>& get, int& vel, int& lateSamples, int& trainedSlot)
    {
        trainedSlot = -1;
        // energy over the last ~10 ms (a single 4 ms hop is shorter than one cycle of a low kick, which made
        // the level flicker and double-trigger)
        const int win = std::max (hopLen, (int) (sr * 0.01));
        double e = 0;
        for (int i = 0; i < win; ++i) { const float s = get (absNow - win + i); e += (double) s * s; }
        const float db = (float) juce::Decibels::gainToDecibels (std::sqrt (e / win), -100.0);
        // onset = a fast rise over the quietest level of the last ~30 ms, above the gate, not too soon after the last hit
        const float rise = 6.0f + (1.0f - sensitivity) * 12.0f;
        float floorDb = db; for (float h : recent) floorDb = std::min (floorDb, h);
        const bool onset = db > gateDb && db - floorDb > rise && absNow - lastOnset > (std::int64_t) (sr * 0.07)
                           && (pending < 0);
        recent[(size_t) (recentPos++ % recent.size())] = db;
        if (onset) { pending = absNow - hopLen; lastOnset = pending; peakDb = db; }
        if (pending >= 0) peakDb = std::max (peakDb, db);
        if (pending >= 0 && absNow >= pending + featLen)
        {
            Feature f = features (pending, get);
            lateSamples = (int) (absNow - pending);
            const float over = juce::jlimit (0.0f, 1.0f, (peakDb - gateDb) / 36.0f);
            vel = juce::jlimit (1, 127, (int) (40 + 87 * over));
            pending = -1;
            if (arm >= 0 && armLeft > 0)
            {
                if ((int) train[(size_t) arm].size() >= kMaxTrain) train[(size_t) arm].erase (train[(size_t) arm].begin());
                train[(size_t) arm].push_back (f);
                trainedSlot = arm;
                if (--armLeft <= 0) arm = -1;
                return -1; // training hits don't fire notes
            }
            return classify (f);
        }
        return -1;
    }

    int classify (const Feature& f) const
    {
        int trained = 0, total = 0;
        for (auto& t : train) { trained += ! t.empty(); total += (int) t.size(); }
        if (trained == 0) return heuristic (f);
        // z-score with stats over all training examples
        Feature mean {}, sd {};
        for (auto& t : train) for (auto& x : t) for (int k = 0; k < kFeat; ++k) mean[(size_t) k] += x[(size_t) k] / (float) total;
        for (auto& t : train) for (auto& x : t) for (int k = 0; k < kFeat; ++k) { const float dd = x[(size_t) k] - mean[(size_t) k]; sd[(size_t) k] += dd * dd / (float) total; }
        for (auto& s : sd) s = std::sqrt (s) + 1e-3f;
        struct C { float d; int s; };
        std::vector<C> all;
        for (int s = 0; s < kSlots; ++s)
            for (auto& x : train[(size_t) s])
            {
                float dd = 0;
                for (int k = 0; k < kFeat; ++k) { const float z = (f[(size_t) k] - x[(size_t) k]) / sd[(size_t) k]; dd += z * z; }
                all.push_back ({ dd, s });
            }
        std::sort (all.begin(), all.end(), [] (const C& a, const C& b) { return a.d < b.d; });
        float votes[kSlots] {};
        for (size_t i = 0; i < std::min<size_t> (3, all.size()); ++i) votes[all[i].s] += 1.0f / (0.5f + std::sqrt (all[i].d));
        int best = 0; for (int s = 1; s < kSlots; ++s) if (votes[s] > votes[best]) best = s;
        return best;
    }

    /** Untrained fallback: low = kick, bright + noisy = hat (long = open hat), everything else = snare. */
    static int heuristic (const Feature& f)
    {
        const float centroid = std::exp (f[16]);
        const float flat = f[17], decay = f[19];
        if (centroid < 450) return 0;
        if (centroid > 3800 && flat > 0.25f) return decay > 0.6f ? 3 : 2;
        return 1;
    }

    Feature features (std::int64_t start, const std::function<float (std::int64_t)>& get)
    {
        Feature f {};
        const int n = featLen;
        std::fill (buf.begin(), buf.end(), 0.0f);
        double e1 = 0, e2 = 0; int zc = 0; float prev = 0;
        for (int i = 0; i < n; ++i)
        {
            const float s = get (start + i);
            const float w = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) n);
            buf[(size_t) i] = s * w;
            if (i < n / 2) e1 += s * s; else e2 += s * s;
            if (i > 0 && (prev < 0) != (s < 0)) ++zc;
            prev = s;
        }
        fft->performFrequencyOnlyForwardTransform (buf.data(), true);
        const int bins = n / 2;
        double total = 1e-12, cen = 0, logSum = 0, lin = 0;
        for (int k = 1; k < bins; ++k) { const double m = buf[(size_t) k]; total += m * m; cen += m * m * k * sr / n; logSum += std::log (m + 1e-9); lin += m; }
        // 16 log-spaced bands 60 Hz .. 16 kHz
        for (int b = 0; b < 16; ++b)
        {
            const double lo = 60.0 * std::pow (16000.0 / 60.0, b / 16.0), hi = 60.0 * std::pow (16000.0 / 60.0, (b + 1) / 16.0);
            double be = 0;
            for (int k = std::max (1, (int) (lo * n / sr)); k <= std::min (bins - 1, (int) (hi * n / sr)); ++k) be += (double) buf[(size_t) k] * buf[(size_t) k];
            f[(size_t) b] = (float) std::log10 (be / total + 1e-6);
        }
        f[16] = (float) std::log (cen / total + 1.0);
        f[17] = (float) (std::exp (logSum / (bins - 1)) / (lin / (bins - 1) + 1e-12)); // spectral flatness
        f[18] = (float) zc / (float) n * 10.0f;
        f[19] = (float) (e2 / (e1 + 1e-12));
        return f;
    }

private:
    double sr = 48000;
    int featLen = 1024, order = 10;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> buf;
    float peakDb = -100;
    std::array<float, 8> recent {}; unsigned recentPos = 0;
    std::int64_t lastOnset = -1000000, pending = -1;
};
} // namespace gdb
