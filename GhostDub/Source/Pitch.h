#pragma once
// GhostDub pitch tracking: FFT-accelerated YIN with octave-error protection, tuned for singing / humming.
#include <juce_dsp/juce_dsp.h>
#include <vector>
#include <cmath>

namespace gdb
{
struct PitchFrame
{
    float f0 = 0;        // Hz, 0 = unvoiced
    float midi = -1;     // fractional MIDI note, -1 = unvoiced
    float clarity = 0;   // periodicity 0..1 (1 = perfectly periodic)
    float rmsDb = -100;
    float centroid = 0;  // Hz, brightness / vowel colour
};

class PitchTracker
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        W = 1; while (W < (int) (sr * 0.04)) W <<= 1;          // ~43 ms at 48 kHz
        Wi = W / 2;
        order = 0; while ((1 << order) < 2 * W) ++order;
        fft = std::make_unique<juce::dsp::FFT> (order);
        const int N = 1 << order;
        a.assign ((size_t) N * 2, 0.0f); b.assign ((size_t) N * 2, 0.0f);
        ca.assign ((size_t) N, {}); cb.assign ((size_t) N, {}); cr.assign ((size_t) N, {});
        fa.assign ((size_t) N, {}); fb.assign ((size_t) N, {}); fr.assign ((size_t) N, {});
        d.assign ((size_t) Wi + 1, 0.0f); dn.assign ((size_t) Wi + 1, 1.0f);
        frame.assign ((size_t) W, 0.0f);
        hpX = hpY = 0;
        lastMidi = -1;
    }
    int windowSize() const { return W; }

    void setRange (float lowHz, float highHz) { fLo = lowHz; fHi = highHz; }

    /** Analyse the most recent W samples (oldest first). */
    PitchFrame analyse (const float* x)
    {
        PitchFrame out;
        // DC / rumble removal (1st-order high-pass at ~50 Hz) and energy
        double e = 0;
        const float k = std::exp (-2.0f * juce::MathConstants<float>::pi * 50.0f / (float) sr);
        float px = x[0], py = 0;
        for (int i = 0; i < W; ++i)
        {
            const float y = k * (py + x[i] - px);
            px = x[i]; py = y;
            frame[(size_t) i] = y;
            e += (double) y * y;
        }
        const double rms = std::sqrt (e / W);
        out.rmsDb = (float) juce::Decibels::gainToDecibels (rms, -100.0);
        if (out.rmsDb < -75) { lastMidi = -1; return out; }

        // brightness (zero-crossing based, cheap and robust)
        int zc = 0; for (int i = 1; i < W; ++i) if ((frame[(size_t) i - 1] < 0) != (frame[(size_t) i] < 0)) ++zc;
        out.centroid = (float) (zc * 0.5 * sr / W);

        // Fast onset: when the start of the window is still silence (a note just began), analyse only the voiced
        // tail instead of waiting ~40 ms for the whole window to fill. Results from a short window are only
        // trusted if the octave below could also be checked.
        constexpr int blk = 64;
        float blkE[64] {};
        const int nb = std::min (64, W / blk);
        for (int bI = 0; bI < nb; ++bI) { float e2 = 0; for (int i = 0; i < blk; ++i) { const float v = frame[(size_t) (bI * blk + i)]; e2 += v * v; } blkE[bI] = e2; }
        // the voice starts after the most recent run of >= 3 near-silent blocks (~4 ms, 30 dB under the loudest
        // block). Short dips inside a low glottal cycle never last that long, so a steady note keeps the full window.
        float maxE = 0; for (int bI = 0; bI < nb; ++bI) maxE = std::max (maxE, blkE[bI]);
        int start = 0, quietRun = 0;
        for (int bI = nb - 1; bI >= 0; --bI)
        {
            if (blkE[bI] < maxE * 0.001f) { if (++quietRun >= 3) { start = (bI + quietRun) * blk; break; } }
            else quietRun = 0;
        }
        // Never look further back than the voice range needs (1.5x the longest period): a shorter window
        // follows note changes sooner. Low-voice range uses more of it, whistle range very little.
        const int minLen = std::min (W, (int) std::ceil (1.5 * std::min (Wi - 1, (int) (sr / fLo))) + 8);
        const bool fastOnset = start > 0;
        start = std::max (start, W - std::max (minLen, (int) (sr * 0.02)));
        const int L = W - start;
        const int tauMinG = std::max (2, (int) (sr / fHi)), tauMaxG = std::min (Wi - 1, (int) (sr / fLo));
        const int wi = std::min (Wi, L / 3); // a third integrates, the rest is lag range
        const int tauMax = std::min (tauMaxG, L - wi - 1);
        if (tauMax < tauMinG * 2 + 4) { lastMidi = -1; return out; } // not enough voice yet
        const float* fr0 = frame.data() + start;

        // YIN difference via FFT cross-correlation
        const int N = 1 << order;
        std::fill (ca.begin(), ca.end(), std::complex<float> {});
        std::fill (cb.begin(), cb.end(), std::complex<float> {});
        for (int i = 0; i < wi; ++i) ca[(size_t) i] = fr0[i];
        for (int i = 0; i < L; ++i) cb[(size_t) i] = fr0[i];
        fft->perform (ca.data(), fa.data(), false);
        fft->perform (cb.data(), fb.data(), false);
        for (int i = 0; i < N; ++i) fr[(size_t) i] = std::conj (fa[(size_t) i]) * fb[(size_t) i];
        fft->perform (fr.data(), cr.data(), true);
        double s0 = 0;
        for (int i = 0; i < wi; ++i) s0 += (double) fr0[i] * fr0[i];
        double st = s0;
        const int tauMin = tauMinG;
        d[0] = 0;
        for (int t = 1; t <= tauMax + 1; ++t)
        {
            st += (double) fr0[t + wi - 1] * fr0[t + wi - 1] - (double) fr0[t - 1] * fr0[t - 1];
            d[(size_t) t] = (float) std::max (0.0, s0 + st - 2.0 * cr[(size_t) t].real());
            // gain-invariant version: 1 - normalised correlation^2 (halved so it reads like d / energy near a
            // clean period). A voice that is still swelling up (x(t+T) = g * x(t)) scores as periodic as a steady
            // one, so onsets don't get misread as the octave above.
            const double r = cr[(size_t) t].real();
            dn[(size_t) t] = r > 0 ? (float) (0.5 * std::max (0.0, 1.0 - r * r / std::max (1e-30, s0 * st))) : 0.5f + (float) (-r / std::max (1e-30, std::sqrt (s0 * st))) * 0.5f;
        }
        // Pick the period: the SHORTEST lag that repeats about as well as the best lag anywhere, and whose
        // multiples repeat too (a real period T also repeats at 2T, 3T...).
        // - octave too LOW (plain YIN's habit on hums / high notes, where 2T..7T all look perfect): we take the
        //   shortest good lag, not the deepest.
        // - octave too HIGH (on 'ah' / 'mm' the 2nd or 3rd harmonic dominates): T/2 only half-cancels (the odd
        //   harmonics remain), so its score stays well above the best and it is skipped.
        float dmin = 1e9f; int gbest = -1;
        for (int t = tauMin; t <= tauMax; ++t) if (dn[(size_t) t] < dmin) { dmin = dn[(size_t) t]; gbest = t; }
        dbg = { start, gbest, gbest, tauMax, dmin };
        if (gbest < 0 || dmin > 0.3f) { lastMidi = -1; out.clarity = gbest < 0 ? 0.0f : juce::jlimit (0.0f, 1.0f, 1.0f - 2.0f * dmin); return out; }
        const float dLimit = 2.0f * dmin + 0.015f; // slack: near-perfect dips differ only by noise
        auto dipNear = [&] (int c) { int t = c; for (int j = std::max (tauMin, c - 2); j <= std::min (tauMax, c + 2); ++j) if (dn[(size_t) j] < dn[(size_t) t]) t = j; return t; };
        int tau = gbest;
        for (int t = tauMin; t < gbest; ++t)
        {
            if (dn[(size_t) t] > dLimit || dn[(size_t) t] > dn[(size_t) t - 1] || dn[(size_t) t] > dn[(size_t) t + 1]) continue; // good local dip only
            // its double must repeat too (rules out a lone dip at 2/3 or 3/2 of the period); only the double,
            // because vibrato smears longer lags
            const bool ok = 2 * t > tauMax || dn[(size_t) dipNear (2 * t)] <= dLimit + 0.03f;
            if (ok) { tau = t; break; }
        }
        // In a short (onset) window only trust the answer once every period in the voice range fits: a strong
        // formant harmonic (the 3rd on 'ah' around C4, the 7th on a low A2 'ah') otherwise reads as a much higher note.
        if (fastOnset && tauMax < tauMaxG) { lastMidi = -1; return out; }
        // parabolic interpolation
        double t0 = tau;
        if (tau > tauMin && tau < tauMax)
        {
            const double y0 = dn[(size_t) tau - 1], y1 = dn[(size_t) tau], y2 = dn[(size_t) tau + 1];
            const double den = y0 - 2 * y1 + y2;
            if (std::abs (den) > 1e-12) t0 = tau + juce::jlimit (-1.0, 1.0, 0.5 * (y0 - y2) / den);
        }
        out.clarity = juce::jlimit (0.0f, 1.0f, 1.0f - 2.0f * dn[(size_t) tau]);
        out.f0 = (float) (sr / t0);
        out.midi = 69.0f + 12.0f * std::log2 (out.f0 / 440.0f);
        lastMidi = out.midi;
        return out;
    }

    float threshold = 0.15f;
    struct Debug { int start = 0, gtau = 0, tau = 0, tauMax = 0; float gmin = 0; } dbg; // for the test harness

private:
    double sr = 48000;
    int W = 2048, Wi = 1024, order = 12;
    float fLo = 60, fHi = 1100;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> a, b, d, dn, frame;
    std::vector<std::complex<float>> ca, cb, cr, fa, fb, fr;
    float hpX = 0, hpY = 0, lastMidi = -1;
};
} // namespace gdb
