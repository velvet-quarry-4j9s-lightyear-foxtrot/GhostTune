#pragma once
// GhostChop analysis: tempo (BPM), musical key and transient (onset) detection, zero-crossing snapping.
#include <juce_dsp/juce_dsp.h>
#include <vector>
#include <cmath>

namespace gch
{
using Buf = juce::AudioBuffer<float>;

inline std::vector<float> monoMix (const Buf& b)
{
    std::vector<float> m ((size_t) b.getNumSamples(), 0.0f);
    for (int c = 0; c < b.getNumChannels(); ++c)
    {
        const float* d = b.getReadPointer (c);
        for (int i = 0; i < b.getNumSamples(); ++i) m[(size_t) i] += d[i] / (float) b.getNumChannels();
    }
    return m;
}

/** Spectral-flux onset strength, one value per `hop` samples. */
inline std::vector<float> onsetEnvelope (const std::vector<float>& x, int hop = 256, int order = 10)
{
    const int n = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> win ((size_t) n), buf ((size_t) n * 2), prev ((size_t) n / 2 + 1, 0.0f), env;
    for (int i = 0; i < n; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) n);
    for (size_t start = 0; start + (size_t) n <= x.size() + (size_t) n / 2; start += (size_t) hop)
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        for (int i = 0; i < n; ++i) { const size_t k = start + (size_t) i; buf[(size_t) i] = k < x.size() ? x[k] * win[(size_t) i] : 0.0f; }
        fft.performFrequencyOnlyForwardTransform (buf.data(), true);
        float flux = 0;
        for (int k = 1; k <= n / 2; ++k)
        {
            const float mag = std::log1p (100.0f * buf[(size_t) k]);
            const float d = mag - prev[(size_t) k];
            if (d > 0) flux += d;
            prev[(size_t) k] = mag;
        }
        env.push_back (flux);
    }
    return env;
}

struct TempoResult { double bpm = 120; float confidence = 0; };

/** Tempo from the onset envelope's autocorrelation; snaps to an exact loop length (1-32 bars) when it's close. */
inline TempoResult detectTempo (const Buf& b, double sr)
{
    TempoResult res;
    const auto x = monoMix (b);
    if (x.size() < (size_t) (sr * 1.0)) return res;
    const int hop = 256;
    auto env = onsetEnvelope (x, hop);
    const double frameRate = sr / hop;
    // remove slow trend, rectify
    std::vector<float> o (env.size());
    const int w = (int) (frameRate * 0.4);
    for (size_t i = 0; i < env.size(); ++i)
    {
        double m = 0; int c = 0;
        for (int k = -w; k <= w; ++k) { const long j = (long) i + k; if (j >= 0 && j < (long) env.size()) { m += env[(size_t) j]; ++c; } }
        o[i] = std::max (0.0f, env[i] - (float) (m / std::max (1, c)));
    }
    auto ac = [&] (double lag)
    {
        const int L = (int) lag; const double fr = lag - L;
        double s = 0;
        for (size_t i = 0; i + (size_t) L + 1 < o.size(); ++i) s += o[i] * (o[i + (size_t) L] * (1 - fr) + o[i + (size_t) L + 1] * fr);
        return s / (double) o.size();
    };
    double best = 0, bestBpm = 120, second = 0;
    for (double bpm = 60; bpm <= 190; bpm += 0.25)
    {
        const double lag = 60.0 / bpm * frameRate;
        double score = ac (lag) + 0.5 * ac (lag * 2) + 0.25 * ac (lag * 4);
        const double oct = std::log2 (bpm / 115.0);
        score *= std::exp (-0.5 * oct * oct / (0.6 * 0.6)); // prefer 80-160
        if (score > best) { second = best; best = score; bestBpm = bpm; }
        else if (score > second) second = score;
    }
    res.bpm = bestBpm;
    res.confidence = best > 0 ? (float) juce::jlimit (0.0, 1.0, (best - second) / best * 8.0 + 0.4) : 0.0f;
    // loops: exact bar counts win if within 4 %
    const double dur = (double) x.size() / sr;
    double snap = 0, snapErr = 1;
    for (int bars : { 1, 2, 4, 8, 16, 32 })
        for (double mul : { 0.5, 1.0, 2.0 })
        {
            const double cand = bars * 4 * 60.0 / dur * mul;
            if (cand < 60 || cand > 190) continue;
            const double err = std::abs (cand / bestBpm - 1.0);
            if (err < 0.04 && err < snapErr) { snapErr = err; snap = cand; }
        }
    if (snap > 0) { res.bpm = snap; res.confidence = std::max (res.confidence, 0.8f); }
    res.bpm = std::round (res.bpm * 100.0) / 100.0;
    return res;
}

struct KeyResult { int tonic = 0; bool minor = false; float confidence = 0; };

/** Krumhansl-Schmuckler key finding on a chroma profile. */
inline KeyResult detectKey (const Buf& b, double sr)
{
    KeyResult res;
    const auto x = monoMix (b);
    const int order = 13, n = 1 << order, hop = n / 2;
    if (x.size() < (size_t) n) return res;
    juce::dsp::FFT fft (order);
    std::vector<float> win ((size_t) n), buf ((size_t) n * 2);
    for (int i = 0; i < n; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) n);
    double chroma[12] {};
    for (size_t start = 0; start + (size_t) n <= x.size(); start += (size_t) hop)
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        for (int i = 0; i < n; ++i) buf[(size_t) i] = x[start + (size_t) i] * win[(size_t) i];
        fft.performFrequencyOnlyForwardTransform (buf.data(), true);
        for (int k = 1; k < n / 2; ++k)
        {
            const double f = k * sr / n;
            if (f < 60 || f > 4200) continue;
            // keep spectral peaks only (cleaner chroma)
            if (buf[(size_t) k] < buf[(size_t) k - 1] || buf[(size_t) k] < buf[(size_t) k + 1]) continue;
            const double midi = 69 + 12 * std::log2 (f / 440.0);
            const int pc = (int) std::lround (midi) % 12;
            const double w = f < 200 ? 0.6 : 1.0;
            chroma[(pc + 12) % 12] += w * std::sqrt (buf[(size_t) k]);
        }
    }
    static const double maj[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    static const double mnr[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
    auto corr = [&] (const double* prof, int tonic)
    {
        double mx = 0, my = 0;
        for (int i = 0; i < 12; ++i) { mx += chroma[(i + tonic) % 12]; my += prof[i]; }
        mx /= 12; my /= 12;
        double sxy = 0, sxx = 0, syy = 0;
        for (int i = 0; i < 12; ++i)
        {
            const double a = chroma[(i + tonic) % 12] - mx, b2 = prof[i] - my;
            sxy += a * b2; sxx += a * a; syy += b2 * b2;
        }
        return sxx > 0 ? sxy / std::sqrt (sxx * syy) : 0.0;
    };
    double best = -2, second = -2;
    for (int t = 0; t < 12; ++t)
        for (int m = 0; m < 2; ++m)
        {
            const double c = corr (m ? mnr : maj, t);
            if (c > best) { second = best; best = c; res.tonic = t; res.minor = m == 1; }
            else if (c > second) second = c;
        }
    res.confidence = (float) juce::jlimit (0.0, 1.0, 0.5 + (best - second) * 4.0) * (float) juce::jlimit (0.0, 1.0, best * 1.3);
    return res;
}

/** Onset positions (in samples). sensitivity 0..1, minGap in seconds. */
inline std::vector<int> detectOnsets (const Buf& b, double sr, float sensitivity, double minGap)
{
    const auto x = monoMix (b);
    const int hop = 256;
    auto env = onsetEnvelope (x, hop);
    std::vector<int> out;
    if (env.empty()) return out;
    const int w = 8, gap = std::max (1, (int) (minGap * sr / hop));
    float mx = 0; for (float v : env) mx = std::max (mx, v);
    const float k = 2.2f - 2.0f * sensitivity, delta = mx * (0.12f - 0.11f * sensitivity);
    int last = -gap;
    out.push_back (0);
    for (int i = 1; i + 1 < (int) env.size(); ++i)
    {
        double m = 0; int c = 0;
        for (int j = i - w; j <= i + w; ++j) if (j >= 0 && j < (int) env.size()) { m += env[(size_t) j]; ++c; }
        m /= std::max (1, c);
        const bool peak = env[(size_t) i] >= env[(size_t) i - 1] && env[(size_t) i] > env[(size_t) i + 1];
        if (peak && env[(size_t) i] > m * (1.0 + k) + delta && i - last >= gap)
        {
            const int pos = std::max (0, i * hop - hop / 2);
            if (pos > (int) (minGap * sr * 0.5)) out.push_back (pos);
            last = i;
        }
    }
    return out;
}

inline int snapToZero (const Buf& b, int pos, int range = 512)
{
    const auto n = b.getNumSamples();
    if (pos <= 0 || pos >= n - 1) return juce::jlimit (0, n, pos);
    auto val = [&] (int i) { float s = 0; for (int c = 0; c < b.getNumChannels(); ++c) s += b.getSample (c, i); return s; };
    for (int d = 0; d < range; ++d)
        for (int sgn : { -1, 1 })
        {
            const int i = pos + d * sgn;
            if (i <= 0 || i >= n - 1) continue;
            const float a = val (i - 1), c2 = val (i);
            if ((a <= 0 && c2 > 0) || (a >= 0 && c2 < 0)) return i;
        }
    return pos;
}
} // namespace gch
