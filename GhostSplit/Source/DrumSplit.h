#pragma once
// GhostSplit drum splitter: drums -> Kick / Snare & Clap / Hi-hats & Cymbals / Toms & Perc.
//
// Method: semi-supervised NMF deconvolution (NMFD, KL divergence) on a log-frequency band spectrogram.
// Every drum class starts from spectro-temporal templates (how that drum's spectrum evolves over ~120 ms after
// it is hit: a kick's pitch drop, a snare's body + noise, a hat's short bright hiss...). Activations are
// initialised from onsets with a matched filter, solved with the templates fixed, then templates adapt to the
// actual kit (pulled back toward the drum shape so classes can't swap). Each class becomes a soft mask
// (Wiener-style) applied to the stereo STFT, so the parts always add back up to the input exactly.
#include "Spectral.h"
#include <atomic>
#include <functional>

namespace gsp
{
enum DrumPart { Kick = 0, Snare, Hats, Perc, kDrumParts };
inline const juce::StringArray& drumPartNames() { static const juce::StringArray n { "Kick", "Snare / Clap", "Hi-Hats / Cymbals", "Toms / Perc" }; return n; }

struct DrumSplitSettings
{
    float strength = 0.3f;     // 0 = soft masks (smooth, more bleed) .. 1 = hard (cleaner, more artifacts)
    float kickMaxHz = 0;       // unused hook for future tuning
    int iterations = 60;
};

class DrumSplitter
{
public:
    using Progress = std::function<void (float)>;

    /** Splits stereo (or mono) drums at any sample rate. Returns kDrumParts buffers the size of the input. */
    std::vector<Buf> split (const Buf& in, double sr, const DrumSplitSettings& st, const std::atomic<bool>* cancel = nullptr, Progress progress = {})
    {
        const int len = in.getNumSamples(), chans = juce::jmax (1, in.getNumChannels());
        std::vector<Buf> out ((size_t) kDrumParts);
        for (auto& b : out) { b.setSize (in.getNumChannels(), len); b.clear(); }
        if (len < 2048) { out[Kick].makeCopyOf (in); return out; }

        // FFT size ~46 ms whatever the sample rate
        int order = 11; while ((1 << order) < (int) (sr * 0.046)) ++order; while (order > 9 && (1 << order) > (int) (sr * 0.092)) --order;
        Stft stft (order);
        std::vector<std::vector<Cpx>> spec ((size_t) chans);
        for (int c = 0; c < chans; ++c) stft.forward (in.getReadPointer (c), len, spec[(size_t) c]);
        const int T = (int) (spec[0].size() / (size_t) stft.bins), F = stft.bins;
        auto mag = monoMagnitude (spec);
        if (progress) progress (0.05f);

        // ---- log-frequency bands
        buildBands (F, sr, stft.N);
        const int B = (int) bandLo.size();
        std::vector<float> V ((size_t) T * B);
        for (int t = 0; t < T; ++t)
            for (int b = 0; b < B; ++b)
            {
                double p = 0;
                for (int k = bandLo[(size_t) b]; k < bandHi[(size_t) b]; ++k) p += (double) mag[(size_t) t * F + k] * mag[(size_t) t * F + k];
                V[(size_t) t * B + b] = (float) std::sqrt (p) + 1e-9f;
            }

        // ---- templates
        const double frameSec = (double) stft.hop / sr;
        Tp = juce::jlimit (8, 40, (int) std::round (0.30 / frameSec)); // templates span 300 ms of each hit
        initTemplates (B, frameSec);
        const int K = (int) comp.size();
        W0 = W;

        // ---- activations: matched filter, gated by onset strength
        std::vector<float> flux ((size_t) T, 0.0f);
        for (int t = 1; t < T; ++t)
        {
            float f = 0;
            for (int b = 0; b < B; ++b) f += std::max (0.0f, std::log1p (100.0f * V[(size_t) t * B + b]) - std::log1p (100.0f * V[(size_t) (t - 1) * B + b]));
            flux[(size_t) t] = f;
        }
        float fmax = 1e-9f; for (float f : flux) fmax = std::max (fmax, f);
        // onsets: local flux peaks over an adaptive threshold. Drum hits can only START at an onset (+-1 frame),
        // which stops one drum's tail being explained as a stream of quiet hits of another drum.
        std::vector<char> allowed ((size_t) T, 0);
        {
            std::vector<float> sorted (flux); std::nth_element (sorted.begin(), sorted.begin() + T / 2, sorted.end());
            const float med = sorted[(size_t) T / 2];
            for (int t = 1; t < T - 1; ++t)
            {
                bool peak = flux[(size_t) t] >= flux[(size_t) t - 1] && flux[(size_t) t] >= flux[(size_t) t + 1];
                for (int d = -2; d <= 2 && peak; ++d) if (t + d >= 0 && t + d < T && flux[(size_t) (t + d)] > flux[(size_t) t]) peak = false;
                if (peak && flux[(size_t) t] > med * 1.5f + fmax * 0.02f)
                    for (int d = -1; d <= 1; ++d) if (t + d >= 0 && t + d < T) allowed[(size_t) (t + d)] = 1;
            }
            allowed[0] = 1;
        }
        H.assign ((size_t) K * T, 0.0f);
        hitPart.clear();
        for (int k = 0; k < K; ++k)
            for (int t = 0; t < T; ++t)
            {
                double acc = 0, wn = 0;
                for (int tau = 0; tau < Tp && t + tau < T; ++tau)
                    for (int b = 0; b < B; ++b) { const float w = W[idx (k, tau, b, B)]; acc += w * V[(size_t) (t + tau) * B + b]; wn += w * w; }
                H[(size_t) k * T + t] = allowed[(size_t) t] ? (float) (acc / (wn + 1e-12)) : 0.0f;
            }

        // ---- NMFD iterations
        std::vector<float> Lam ((size_t) T * B), R ((size_t) T * B);
        std::vector<double> numW ((size_t) B);
        const int iters = juce::jmax (10, st.iterations), fixedIters = (int) (iters * fixedFrac);
        double vsum = 0; for (float v : V) vsum += v;
        const float sparsity = (float) (vsum / ((double) T * K) * 0.02); // L1 on activations keeps hits crisp
        for (int it = 0; it < iters; ++it)
        {
            if (cancel != nullptr && cancel->load()) return out;
            reconstruct (Lam, T, B, -1);
            for (size_t i = 0; i < R.size(); ++i) R[i] = V[i] / (Lam[i] + 1e-12f);
            // H update
            for (int k = 0; k < K; ++k)
            {
                for (int t = 0; t < T; ++t)
                {
                    double num = 0, den = 0;
                    for (int tau = 0; tau < Tp && t + tau < T; ++tau)
                    {
                        const float* w = &W[idx (k, tau, 0, B)];
                        const float* r = &R[(size_t) (t + tau) * B];
                        for (int b = 0; b < B; ++b) { num += w[b] * r[b]; den += w[b]; }
                    }
                    float& h = H[(size_t) k * T + t];
                    h *= (float) (num / (den + sparsity + 1e-12));
                }
            }
            // W update (after the fixed phase), regularised toward the drum's template
            if (it >= fixedIters)
            {
                reconstruct (Lam, T, B, -1);
                for (size_t i = 0; i < R.size(); ++i) R[i] = V[i] / (Lam[i] + 1e-12f);
                const float pull = pullAmt;
                for (int k = 0; k < K; ++k)
                {
                    for (int tau = 0; tau < Tp; ++tau)
                    {
                        double hs = 0;
                        std::fill (numW.begin(), numW.end(), 0.0);
                        for (int t = 0; t + tau < T; ++t)
                        {
                            const float h = H[(size_t) k * T + t];
                            if (h <= 0) continue;
                            hs += h;
                            const float* r = &R[(size_t) (t + tau) * B];
                            for (int b = 0; b < B; ++b) numW[(size_t) b] += r[b] * h;
                        }
                        for (int b = 0; b < B; ++b)
                        {
                            float& w = W[idx (k, tau, b, B)];
                            w *= (float) (numW[(size_t) b] / (hs + 1e-12));
                            w = (1.0f - pull) * w + pull * W0[idx (k, tau, b, B)] * normOf (k, B);
                        }
                    }
                    renormalise (k, B);
                }
            }
            if (progress) progress (0.05f + 0.8f * (float) (it + 1) / (float) iters);
        }

        // ---- hit-level labels. A distorted kick's harmonics (100-300 Hz) look just like a tom, so a tom/perc
        // activation that lands on the same onset as a strong kick is counted as part of that kick.
        hitPart.assign ((size_t) K * T, 0);
        for (int k = 0; k < K; ++k) for (int t = 0; t < T; ++t) hitPart[(size_t) k * T + t] = (signed char) comp[(size_t) k].part;
        // ...and the reverse: a "kick" hit with no sub (< 75 Hz) under it is a tom.
        std::vector<float> subRatio ((size_t) T, 0.0f);
        for (int t = 0; t < T; ++t)
        {
            double sub = 0, low = 0;
            for (int u = t; u < std::min (T, t + subFrames); ++u)
                for (int b = 0; b < B; ++b)
                {
                    const double v = (double) V[(size_t) u * B + b] * V[(size_t) u * B + b];
                    if (bandHz[(size_t) b] < 75.0f) sub += v; else if (bandHz[(size_t) b] < 350.0f) low += v;
                }
            subRatio[(size_t) t] = (float) (sub / (low + 1e-12));
        }
        for (int t = 0; t < T; ++t)
        {
            float kickAct = 0, percAct = 0;
            for (int k = 0; k < K; ++k)
            {
                float m = 0;
                for (int d = -1; d <= 1; ++d) if (t + d >= 0 && t + d < T) m = std::max (m, H[(size_t) k * T + t + d]);
                if (comp[(size_t) k].part == Kick) kickAct += m;
            }
            for (int k = 0; k < K; ++k) if (comp[(size_t) k].part == Perc) percAct += H[(size_t) k * T + t];
            const bool hasSub = subRatio[(size_t) t] > subThresh;
            if (hasSub && percAct > 0 && kickAct > 0.6f * percAct)
                for (int k = 0; k < K; ++k) if (comp[(size_t) k].part == Perc) hitPart[(size_t) k * T + t] = Kick;
            if (! hasSub)
                for (int k = 0; k < K; ++k) if (comp[(size_t) k].part == Kick && H[(size_t) k * T + t] > 0) hitPart[(size_t) k * T + t] = Perc;
            // a snare's long noise tail gets grabbed by the open-hat shape: an "open hat" that starts on a much
            // louder snare hit is that snare's sizzle
            {
                float snareAct = 0;
                for (int k = 0; k < K; ++k) if (comp[(size_t) k].part == Snare) for (int d = -1; d <= 1; ++d) if (t + d >= 0 && t + d < T) snareAct = std::max (snareAct, H[(size_t) k * T + t + d]);
                const float open = H[(size_t) 5 * T + t];
                if (open > 0 && snareAct > openRatio * open) hitPart[(size_t) 5 * T + t] = Snare;
            }
        }

        // ---- masks per part, in band domain, then interpolated to bins
        std::vector<std::vector<float>> partLam ((size_t) kDrumParts, std::vector<float> ((size_t) T * B));
        for (int p = 0; p < kDrumParts; ++p) reconstruct (partLam[(size_t) p], T, B, p);
        const float power = 1.0f + 3.0f * juce::jlimit (0.0f, 1.0f, st.strength); // 1 (soft) .. 4 (hard)
        std::vector<float> maskB ((size_t) kDrumParts * B), maskF ((size_t) kDrumParts * F);
        std::vector<std::vector<Cpx>> outSpec ((size_t) kDrumParts * chans);
        for (auto& s : outSpec) s.assign (spec[0].size(), Cpx {});
        for (int t = 0; t < T; ++t)
        {
            for (int b = 0; b < B; ++b)
            {
                double tot = 0;
                float v[kDrumParts];
                for (int p = 0; p < kDrumParts; ++p) { v[p] = std::pow (partLam[(size_t) p][(size_t) t * B + b] + 1e-12f, power); tot += v[p]; }
                for (int p = 0; p < kDrumParts; ++p) maskB[(size_t) p * B + b] = (float) (v[p] / tot);
            }
            for (int p = 0; p < kDrumParts; ++p)
                for (int k = 0; k < F; ++k)
                {
                    const float pos = binPos[(size_t) k];
                    const int b0 = (int) pos; const int b1 = std::min (B - 1, b0 + 1); const float fr = pos - (float) b0;
                    maskF[(size_t) p * F + k] = maskB[(size_t) p * B + b0] * (1 - fr) + maskB[(size_t) p * B + b1] * fr;
                }
            // renormalise interpolated masks so the parts still sum to exactly 1
            for (int k = 0; k < F; ++k)
            {
                float s = 0; for (int p = 0; p < kDrumParts; ++p) s += maskF[(size_t) p * F + k];
                for (int p = 0; p < kDrumParts; ++p) maskF[(size_t) p * F + k] /= std::max (1e-9f, s);
            }
            for (int p = 0; p < kDrumParts; ++p)
                for (int c = 0; c < chans; ++c)
                {
                    const Cpx* src = spec[(size_t) c].data() + (size_t) t * F;
                    Cpx* dst = outSpec[(size_t) (p * chans + c)].data() + (size_t) t * F;
                    for (int k = 0; k < F; ++k) dst[k] = src[k] * maskF[(size_t) p * F + k];
                }
        }
        for (int p = 0; p < kDrumParts; ++p)
            for (int c = 0; c < in.getNumChannels(); ++c)
                stft.inverse (outSpec[(size_t) (p * chans + c)], len, out[(size_t) p].getWritePointer (c));
        if (progress) progress (1.0f);
        return out;
    }

private:
    struct Comp { int part; };
    std::vector<Comp> comp;
    std::vector<float> W, W0, H, norms;
    std::vector<signed char> hitPart;
    std::vector<int> bandLo, bandHi;
    std::vector<float> bandHz, binPos;
    int Tp = 10;
public:
    float fixedFrac = 0.1f, pullAmt = 0.02f, subThresh = 0.15f, openRatio = 2.0f; int subFrames = 15;
private:

    size_t idx (int k, int tau, int b, int B) const { return ((size_t) k * (size_t) Tp + (size_t) tau) * (size_t) B + (size_t) b; }
    float normOf (int k, int) const { return norms.empty() ? 1.0f : norms[(size_t) k]; }

    void buildBands (int F, double sr, int N)
    {
        bandLo.clear(); bandHi.clear(); bandHz.clear();
        const double binHz = sr / N;
        // ~1/8-octave bands above ~250 Hz, single bins below
        int k = 1;
        while (k < F)
        {
            const double f = k * binHz;
            const int width = juce::jmax (1, (int) std::round (f * (std::pow (2.0, 1.0 / 8.0) - 1.0) / binHz));
            const int hi = std::min (F, k + width);
            bandLo.push_back (k); bandHi.push_back (hi);
            bandHz.push_back ((float) (0.5 * (k + hi - 1) * binHz));
            k = hi;
        }
        // DC goes with the first band
        bandLo[0] = 0;
        binPos.assign ((size_t) F, 0.0f);
        const int B = (int) bandLo.size();
        for (int bin = 0; bin < F; ++bin)
        {
            const float f = (float) (bin * binHz);
            if (f <= bandHz[0]) { binPos[(size_t) bin] = 0; continue; }
            if (f >= bandHz[(size_t) B - 1]) { binPos[(size_t) bin] = (float) (B - 1); continue; }
            int b = 0; while (b < B - 1 && bandHz[(size_t) b + 1] < f) ++b;
            binPos[(size_t) bin] = (float) b + (f - bandHz[(size_t) b]) / (bandHz[(size_t) b + 1] - bandHz[(size_t) b]);
        }
    }

    static float gauss (float f, float centre, float oct) { const float d = std::log2 (std::max (1.0f, f) / centre) / oct; return std::exp (-0.5f * d * d); }
    static float highpass (float f, float cut, float slope) { return 1.0f / (1.0f + std::pow (cut / std::max (1.0f, f), slope)); }
    static float lowpass (float f, float cut, float slope) { return 1.0f / (1.0f + std::pow (std::max (1.0f, f) / cut, slope)); }

    void initTemplates (int B, double frameSec)
    {
        comp = { { Kick }, { Kick }, { Snare }, { Snare }, { Hats }, { Hats }, { Perc }, { Perc } };
        const int K = (int) comp.size();
        W.assign ((size_t) K * Tp * B, 0.0f);
        const float ms = (float) (frameSec * 1000.0);
        for (int k = 0; k < K; ++k)
            for (int tau = 0; tau < Tp; ++tau)
            {
                const float tm = tau * ms; // ms after the hit
                for (int b = 0; b < B; ++b)
                {
                    const float f = bandHz[(size_t) b];
                    float w = 0;
                    switch (k)
                    {
                        case 0: { // kick: low thump with a fast pitch drop + a beater click
                            const float c = 52.0f + 110.0f * std::exp (-tm / 14.0f);
                            w = std::exp (-tm / 70.0f) * gauss (f, c, 0.42f) + (tm < ms * 1.5f ? 0.12f * gauss (f, 2500.0f, 1.2f) : 0.0f);
                            break; }
                        case 1: // long/boomy kick (808-style tail)
                            w = std::exp (-tm / 140.0f) * gauss (f, 55.0f, 0.35f) + 0.4f * std::exp (-tm / 20.0f) * gauss (f, 110.0f, 0.5f);
                            break;
                        case 2: // snare: 180-250 Hz body + a noise burst
                            w = 0.7f * std::exp (-tm / 35.0f) * gauss (f, 210.0f, 0.4f) + std::exp (-tm / 55.0f) * gauss (f, 3500.0f, 1.25f) * highpass (f, 700.0f, 3.0f);
                            break;
                        case 3: // clap / rimshot: mid-heavy noise, a little longer
                            w = std::exp (-tm / 70.0f) * gauss (f, 1600.0f, 1.0f) + 0.3f * std::exp (-tm / 40.0f) * gauss (f, 5000.0f, 1.0f);
                            break;
                        case 4: // closed hat: very bright, very short
                            w = std::exp (-tm / 22.0f) * highpass (f, 6500.0f, 5.0f) * lowpass (f, 17000.0f, 3.0f);
                            break;
                        case 5: // open hat / cymbal: bright, long
                            w = std::exp (-tm / 220.0f) * highpass (f, 4200.0f, 4.0f) * lowpass (f, 16000.0f, 2.0f);
                            break;
                        case 6: // tom / low perc: tonal, 90-300 Hz, ringing
                            w = std::exp (-tm / 110.0f) * gauss (f, 150.0f, 0.55f) + 0.2f * std::exp (-tm / 15.0f) * gauss (f, 1500.0f, 1.0f);
                            break;
                        default: // mid perc: congas, rims, shakers, cowbell
                            w = std::exp (-tm / 45.0f) * gauss (f, 900.0f, 0.7f);
                            break;
                    }
                    W[idx (k, tau, b, B)] = (w + 1e-6f) * support (k, f, tm);
                }
            }
        norms.assign ((size_t) K, 1.0f);
        for (int k = 0; k < K; ++k) renormalise (k, B);
    }

    /** Where each drum may have energy. Multiplicative updates keep zeros at zero, so these regions hold for
        the whole solve: a kick can't grow hi-hat sizzle, a tom can't take the kick's sub, a hat stays bright. */
    static float support (int k, float f, float tm)
    {
        switch (k)
        {
            case 0: case 1: return f < 350.0f ? 1.0f : (tm < 25.0f && f > 1000.0f && f < 8000.0f ? 0.5f : 0.0f);   // kick (+ click)
            case 2: case 3: return f > 120.0f ? 1.0f : 0.0f;                                                       // snare / clap
            case 4: case 5: return f > 2500.0f ? 1.0f : 0.0f;                                                      // hats / cymbals
            case 6: return (f > 70.0f && f < 2500.0f) ? 1.0f : 0.0f;                                               // toms
            default: return (f > 250.0f && f < 8000.0f) ? 1.0f : 0.0f;                                             // mid perc
        }
    }

    void renormalise (int k, int B)
    {
        double s = 0;
        for (int tau = 0; tau < Tp; ++tau) for (int b = 0; b < B; ++b) s += W[idx (k, tau, b, B)];
        const float g = (float) (1.0 / std::max (1e-12, s));
        for (int tau = 0; tau < Tp; ++tau) for (int b = 0; b < B; ++b) W[idx (k, tau, b, B)] *= g;
        if (! H.empty()) { const int T = (int) (H.size() / comp.size()); for (int t = 0; t < T; ++t) H[(size_t) k * T + t] /= g; }
        norms[(size_t) k] = 1.0f; // templates are kept at unit sum, so the prior blends at the same scale
    }

    /** Lam = sum over components (of `part`, or all if part < 0) of W conv H. */
    void reconstruct (std::vector<float>& Lam, int T, int B, int part) const
    {
        std::fill (Lam.begin(), Lam.end(), 1e-9f);
        const int K = (int) comp.size();
        for (int k = 0; k < K; ++k)
        {
            const float* h = &H[(size_t) k * T];
            const signed char* lab = hitPart.empty() ? nullptr : &hitPart[(size_t) k * T];
            if (part >= 0 && lab == nullptr && comp[(size_t) k].part != part) continue;
            for (int tau = 0; tau < Tp; ++tau)
            {
                const float* w = &W[idx (k, tau, 0, B)];
                for (int t = 0; t + tau < T; ++t)
                {
                    const float a = h[t];
                    if (a <= 0) continue;
                    if (part >= 0 && lab != nullptr && lab[t] != part) continue;
                    float* l = &Lam[(size_t) (t + tau) * B];
                    for (int b = 0; b < B; ++b) l[b] += w[b] * a;
                }
            }
        }
    }
};
} // namespace gsp
