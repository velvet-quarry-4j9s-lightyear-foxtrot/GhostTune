#pragma once
#include "PitchDetector.h"
#include <array>
#include <atomic>
#include <cmath>
#include <vector>
#include <algorithm>

namespace ghost
{
/** Everything the engine needs from the knobs. Read once per analysis hop. */
struct TuneSettings
{
    std::array<bool, 12> allowed { true, true, true, true, true, true, true, true, true, true, true, true };
    float retuneMs = 20.0f;       // 0 = instant (hard tune / T-Pain), 50-200 = natural
    float humanize = 0.0f;        // 0..1 slows correction on sustained notes
    float flex = 0.0f;            // 0..1 lets notes far from the target keep their natural pitch
    float amount = 1.0f;          // 0..1 how much of the correction is applied
    float transpose = 0.0f;       // semitones
    float formant = 0.0f;         // semitones (+ = smaller/brighter voice, - = bigger/darker)
    float vibratoDepth = 0.0f;    // cents
    float vibratoRate = 5.5f;     // Hz
    float minHz = 80.0f, maxHz = 800.0f;
    bool midiActive = false;      // when true, `midiAllowed` replaces the scale
    std::array<bool, 12> midiAllowed {};

    // harmony / octave voices (resynthesised from the same pitch marks)
    struct Harm { float interval = 0.0f; float level = 0.0f; };
    std::array<Harm, 2> harm {};
    bool harmDiatonic = false;    // true = interval counts scale steps, false = semitones
    float harmFormant = 0.0f;     // semitones
};

struct TuneOutput { float wet = 0, h1 = 0, h2 = 0, dry = 0; };

/** Pitch display data, written by the audio thread, read by the editor. */
struct PitchHistory
{
    static constexpr int size = 1024;
    std::array<std::atomic<float>, size> in {}, out {}, target {};
    std::atomic<int> writeIndex { 0 };
    std::atomic<float> currentIn { -1.0f }, currentOut { -1.0f }, currentTarget { -1.0f };

    void push (float i, float o, float t)
    {
        const int w = writeIndex.load (std::memory_order_relaxed);
        in[(size_t) w].store (i, std::memory_order_relaxed);
        out[(size_t) w].store (o, std::memory_order_relaxed);
        target[(size_t) w].store (t, std::memory_order_relaxed);
        writeIndex.store ((w + 1) % size, std::memory_order_release);
        currentIn.store (i); currentOut.store (o); currentTarget.store (t);
    }
};

/** Real-time pitch corrector: YIN detection + scale/MIDI snapping + TD-PSOLA resynthesis
    (pitch-synchronous overlap-add keeps the voice's formants, so it doesn't sound chipmunky). */
class TuneEngine
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        const double k = sr / 48000.0;
        hop = std::max (32, (int) std::lround (128.0 * k));
        int win = 2048;
        while (win < (int) (2048.0 * k)) win *= 2;
        window = win;
        maxPeriod = (int) std::ceil (sr / 60.0);              // lowest note we ever track: 60 Hz
        unvoicedPeriod = (int) std::lround (sr / 200.0);
        latency = std::max (window / 2 + maxPeriod, (int) (2.5 * maxPeriod)) + hop + 8;

        detector.prepare (sr, window);
        ringSize = 1;
        while (ringSize < latency * 4 + window * 2) ringSize <<= 1;
        mask = ringSize - 1;
        inBuf.assign ((size_t) ringSize, 0.0f);
        for (auto& a : acc) a.assign ((size_t) ringSize, 0.0f);
        analysis.assign ((size_t) window, 0.0f);
        reset();
    }

    void reset()
    {
        std::fill (inBuf.begin(), inBuf.end(), 0.0f);
        for (auto& a : acc) std::fill (a.begin(), a.end(), 0.0f);
        w = 0; hopCounter = 0;
        frames.fill ({});
        frameCount = 0;
        lastMark = (double) -maxPeriod * 4;
        marks.fill ({});
        markCount = 0;
        nextSynth.fill (0.0);
        cSmooth = 0.0f; currentTarget = -1; heldTime = 0.0f; vibPhase = 0.0f;
        midiHist.fill (-1.0f);
    }

    int getLatencySamples() const { return latency; }

    void setSettings (const TuneSettings& s) { settings = s; }
    PitchHistory& getHistory() { return history; }

    /** Process one sample: tuned voice, two harmony voices and the matching delayed dry sample. */
    inline void processSample (float x, TuneOutput& o)
    {
        inBuf[(size_t) (w & mask)] = x;
        ++w;
        if (++hopCounter >= hop)
        {
            hopCounter = 0;
            analyse();
            generateMarks();
        }
        const int64_t tOut = w - 1 - latency;
        synthesiseUpTo (tOut);
        const size_t idx = (size_t) (tOut & mask);
        const bool ok = tOut >= 0;
        o.wet = ok ? acc[0][idx] : 0.0f;
        o.h1 = ok ? acc[1][idx] * settings.harm[0].level : 0.0f;
        o.h2 = ok ? acc[2][idx] * settings.harm[1].level : 0.0f;
        acc[0][idx] = acc[1][idx] = acc[2][idx] = 0.0f;
        o.dry = ok ? inBuf[idx] : 0.0f;
    }

private:
    struct Frame { int64_t centre = INT64_MIN; bool voiced = false; float period = 0; float ratio = 1; float formant = 1;
                   std::array<float, 2> ratioH { 1.0f, 1.0f }; float formantH = 1.0f; };
    struct Mark  { double pos = 0; float period = 0; };

    // -------------------------------------------------------------- analysis
    void analyse()
    {
        const int64_t start = w - window;
        for (int i = 0; i < window; ++i)
            analysis[(size_t) i] = start + i >= 0 ? inBuf[(size_t) ((start + i) & mask)] : 0.0f;

        const auto s = settings;
        auto res = detector.detect (analysis.data(), s.minHz, s.maxHz);
        const bool voiced = res.hz > 0.0f;

        Frame f;
        f.centre = w - window / 2;
        f.formant = std::pow (2.0f, s.formant / 12.0f);
        float inMidi = -1.0f, outMidi = -1.0f;

        if (voiced)
        {
            float m = 69.0f + 12.0f * std::log2 (res.hz / 440.0f);
            // 3-point median kills single-frame octave glitches
            midiHist[2] = midiHist[1]; midiHist[1] = midiHist[0]; midiHist[0] = m;
            if (midiHist[1] > 0 && midiHist[2] > 0)
            {
                float a = midiHist[0], b = midiHist[1], c = midiHist[2];
                m = std::max (std::min (a, b), std::min (std::max (a, b), c));
            }
            inMidi = m;
            const float hz = 440.0f * std::pow (2.0f, (m - 69.0f) / 12.0f);
            f.period = (float) (sr / hz);

            const int tgt = chooseTarget (m, s);
            if (tgt != currentTarget) { currentTarget = tgt; heldTime = 0.0f; }
            else heldTime += (float) hop / (float) sr;

            float c = (float) tgt - m;
            // Flex: only correct when the singer is near the note
            if (s.flex > 0.001f)
            {
                const float zone = 50.0f * (1.0f - s.flex) + 5.0f;           // cents
                const float dev = std::abs (c) * 100.0f;
                c *= juce::jlimit (0.0f, 1.0f, 1.0f - (dev - zone) / zone);
            }
            c *= s.amount;

            // Retune speed (+ humanize slows it down on held notes)
            const float ramp = juce::jlimit (0.0f, 1.0f, (heldTime - 0.1f) / 0.3f);
            const float tau = s.retuneMs / 1000.0f + s.humanize * 0.25f * ramp;
            const float hopSec = (float) hop / (float) sr;
            const float coef = tau <= 0.0005f ? 1.0f : 1.0f - std::exp (-hopSec / tau);
            if (wasUnvoiced && s.retuneMs <= 1.0f) cSmooth = c;
            cSmooth += (c - cSmooth) * coef;

            float vib = 0.0f;
            if (s.vibratoDepth > 0.0f)
            {
                vibPhase += juce::MathConstants<float>::twoPi * s.vibratoRate * hopSec;
                if (vibPhase > juce::MathConstants<float>::twoPi) vibPhase -= juce::MathConstants<float>::twoPi;
                const float fade = juce::jlimit (0.0f, 1.0f, (heldTime - 0.15f) / 0.3f);
                vib = s.vibratoDepth / 100.0f * std::sin (vibPhase) * fade;
            }
            outMidi = m + cSmooth + vib + s.transpose;
            f.voiced = true;
            f.ratio = juce::jlimit (0.25f, 4.0f, std::pow (2.0f, (outMidi - m) / 12.0f));
            f.formantH = std::pow (2.0f, s.harmFormant / 12.0f);
            for (size_t v = 0; v < 2; ++v)
            {
                const float off = s.harmDiatonic ? (float) diatonicOffset (tgt, (int) std::lround (s.harm[v].interval), s)
                                                 : s.harm[v].interval;
                f.ratioH[v] = juce::jlimit (0.2f, 5.0f, std::pow (2.0f, (outMidi + off - m) / 12.0f));
            }
            wasUnvoiced = false;
        }
        else
        {
            midiHist.fill (-1.0f);
            f.voiced = false;
            f.period = (float) unvoicedPeriod;
            f.ratio = 1.0f;
            heldTime = 0.0f;
            wasUnvoiced = true;
        }
        frames[(size_t) (frameCount % frames.size())] = f;
        ++frameCount;
        history.push (inMidi, outMidi, voiced ? (float) currentTarget + s.transpose : -1.0f);
    }

    static int diatonicOffset (int tgt, int steps, const TuneSettings& s)
    {
        const auto& allowed = s.midiActive ? s.midiAllowed : s.allowed;
        int count = 0, n = tgt, guard = 0;
        const int dir = steps > 0 ? 1 : -1;
        bool any = false;
        for (bool b : allowed) any |= b;
        if (! any || steps == 0) return steps;
        while (count < std::abs (steps) && guard++ < 60)
        {
            n += dir;
            if (allowed[(size_t) ((n % 12 + 12) % 12)]) ++count;
        }
        return n - tgt;
    }

    int chooseTarget (float m, const TuneSettings& s)
    {
        const auto& allowed = s.midiActive ? s.midiAllowed : s.allowed;
        bool any = false;
        for (bool b : allowed) any |= b;
        if (! any) return (int) std::lround (m);

        int best = -1; float bestD = 1e9f;
        const int base = (int) std::floor (m);
        for (int n = base - 12; n <= base + 12; ++n)
        {
            if (! allowed[(size_t) ((n % 12 + 12) % 12)]) continue;
            const float d = std::abs (m - (float) n);
            if (d < bestD) { bestD = d; best = n; }
        }
        // hysteresis: keep the current note unless another is clearly closer
        if (currentTarget >= 0 && allowed[(size_t) (currentTarget % 12)]
            && std::abs (m - (float) currentTarget) < bestD + 0.15f && std::abs (m - (float) currentTarget) < 1.0f)
            return currentTarget;
        return best;
    }

    const Frame& frameAt (double t) const
    {
        // newest frame whose centre <= t (falls back to newest)
        const int64_t n = std::min<int64_t> (frameCount, (int64_t) frames.size());
        for (int64_t i = 0; i < n; ++i)
        {
            const auto& f = frames[(size_t) ((frameCount - 1 - i) % frames.size())];
            if ((double) f.centre <= t) return f;
        }
        return frames[(size_t) ((frameCount - 1 + (int64_t) frames.size()) % frames.size())];
    }

    // ------------------------------------------------------ pitch marks (input)
    void generateMarks()
    {
        if (frameCount == 0) return;
        const double limit = (double) w - 1.5 * maxPeriod;
        for (;;)
        {
            const auto& f = frameAt (lastMark);
            const float P = f.period > 0 ? f.period : (float) unvoicedPeriod;
            double next = lastMark + P;
            if (next < (double) (w - ringSize / 2)) next = (double) w - ringSize / 2; // after silence/reset
            if (next > limit) break;
            if (f.voiced)
            {
                // nudge the mark onto the local waveform peak (glottal pulse) for cleaner grains
                const int r = std::max (1, (int) (P * 0.2f));
                const int64_t c = (int64_t) std::lround (next);
                int64_t bestI = c; float bestV = -1.0f;
                for (int64_t i = c - r; i <= c + r; ++i)
                {
                    const float v = std::abs (inBuf[(size_t) (i & mask)]);
                    if (v > bestV) { bestV = v; bestI = i; }
                }
                // keep spacing sane (between 0.75 and 1.25 periods)
                next = juce::jlimit (lastMark + 0.75 * P, lastMark + 1.25 * P, (double) bestI);
            }
            lastMark = next;
            marks[(size_t) (markCount % marks.size())] = { next, P };
            ++markCount;
        }
    }

    const Mark* nearestMark (double t) const
    {
        const int64_t n = std::min<int64_t> (markCount, (int64_t) marks.size());
        const Mark* best = nullptr; double bestD = 1e18;
        for (int64_t i = 0; i < n; ++i)
        {
            const auto& m = marks[(size_t) ((markCount - 1 - i) % marks.size())];
            const double d = std::abs (m.pos - t);
            if (d < bestD) { bestD = d; best = &m; }
            if (m.pos < t - 4.0 * maxPeriod) break;
        }
        return best;
    }

    // ---------------------------------------------------- synthesis (output)
    void synthesiseUpTo (int64_t tOut)
    {
        if (markCount == 0) return;
        for (int v = 0; v < 3; ++v)
        {
            auto& ns = nextSynth[(size_t) v];
            if (v > 0 && settings.harm[(size_t) v - 1].level <= 0.0f) { ns = (double) tOut; continue; }
            if (ns < (double) tOut) ns = (double) tOut; // catch up after start
            while (ns - maxPeriod <= (double) tOut)
            {
                const auto& f = frameAt (ns);
                const Mark* mk = nearestMark (ns);
                if (mk == nullptr) break;
                const float P = mk->period > 0 ? mk->period : (float) unvoicedPeriod;
                if (v == 0)
                {
                    const float ratio = f.voiced ? f.ratio : 1.0f;
                    const float fr = f.voiced ? f.formant : 1.0f;
                    addGrain (acc[0], mk->pos, ns, P, fr, fr / ratio);
                    ns += std::max (8.0, (double) (P / ratio));
                }
                else
                {
                    // harmony voices only sing voiced parts (no doubled breaths / S sounds)
                    const float ratio = f.voiced ? f.ratioH[(size_t) v - 1] : 1.0f;
                    if (f.voiced)
                        addGrain (acc[(size_t) v], mk->pos, ns, P, f.formantH, f.formantH / ratio);
                    ns += std::max (8.0, (double) (P / ratio));
                }
            }
        }
    }

    void addGrain (std::vector<float>& dst, double inCentre, double outCentre, float P, float fr, float gain)
    {
        const float halfOut = P / fr;
        const int n = (int) std::ceil (halfOut);
        const int64_t oc = (int64_t) std::lround (outCentre);
        const double frac = outCentre - (double) oc;
        for (int j = -n; j <= n; ++j)
        {
            const double jo = (double) j - frac;              // position relative to exact centre
            const double u = jo / halfOut;
            if (u <= -1.0 || u >= 1.0) continue;
            const float win = 0.5f * (1.0f + std::cos ((float) (juce::MathConstants<double>::pi * u)));
            const double ip = inCentre + jo * fr;
            const int64_t i0 = (int64_t) std::floor (ip);
            const float a = (float) (ip - (double) i0);
            const float s = inBuf[(size_t) (i0 & mask)] * (1.0f - a) + inBuf[(size_t) ((i0 + 1) & mask)] * a;
            dst[(size_t) ((oc + j) & mask)] += s * win * gain;
        }
    }

    double sr = 48000.0;
    int hop = 128, window = 2048, maxPeriod = 800, unvoicedPeriod = 240, latency = 2048;
    int ringSize = 1 << 16; int64_t mask = (1 << 16) - 1;
    std::vector<float> inBuf, analysis;
    std::array<std::vector<float>, 3> acc;
    int64_t w = 0; int hopCounter = 0;

    std::array<Frame, 512> frames {}; int64_t frameCount = 0;
    std::array<Mark, 1024> marks {}; int64_t markCount = 0; double lastMark = 0;
    std::array<double, 3> nextSynth {};

    PitchDetector detector;
    TuneSettings settings;
    PitchHistory history;
    float cSmooth = 0.0f, heldTime = 0.0f, vibPhase = 0.0f;
    int currentTarget = -1;
    bool wasUnvoiced = true;
    std::array<float, 3> midiHist { -1.0f, -1.0f, -1.0f };
};
} // namespace ghost
