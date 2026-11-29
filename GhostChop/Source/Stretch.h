#pragma once
// GhostChop time-stretch + pitch: WSOLA (best for drums / loops), phase vocoder with phase locking (best for
// tonal samples), and high-quality windowed-sinc resampling (vinyl-style repitch, and sample-rate conversion).
#include "Analysis.h"
#include <atomic>

namespace gch
{
/** rate = input samples consumed per output sample (2 = twice as fast, an octave up). */
inline Buf resample (const Buf& in, double rate)
{
    const int inLen = in.getNumSamples();
    const int outLen = std::max (1, (int) std::floor ((double) inLen / rate));
    Buf out (in.getNumChannels(), outLen);
    std::vector<float> padded ((size_t) inLen + 512, 0.0f);
    for (int c = 0; c < in.getNumChannels(); ++c)
    {
        std::copy (in.getReadPointer (c), in.getReadPointer (c) + inLen, padded.begin());
        juce::WindowedSincInterpolator interp;
        interp.reset();
        interp.process (rate, padded.data(), out.getWritePointer (c), outLen);
    }
    return out;
}

/** Waveform-similarity overlap-add. alpha = output length / input length. */
inline Buf wsola (const Buf& in, double alpha, double sr, const std::atomic<bool>* cancel = nullptr)
{
    const int inLen = in.getNumSamples(), chans = in.getNumChannels();
    int N = 1; while (N < (int) (sr * 0.042)) N <<= 1;      // ~46 ms window
    const int Hs = N / 2, tol = N / 4;
    const double Ha = Hs / alpha;
    const int outLen = (int) std::ceil (inLen * alpha);
    Buf out (chans, outLen + N);
    out.clear();
    std::vector<float> win ((size_t) N);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) N);
    const auto mono = monoMix (in);
    auto mx = [&] (long i) { return i >= 0 && i < (long) mono.size() ? mono[(size_t) i] : 0.0f; };
    long prevIn = 0;
    const int frames = outLen / Hs + 2;
    for (int k = 0; k < frames; ++k)
    {
        if (cancel && cancel->load()) break;
        const long nominal = (long) std::llround (k * Ha);
        long best = nominal;
        if (k > 0)
        {
            const long natural = prevIn + Hs; // where the previous grain would naturally continue
            double bestScore = -1e30;
            auto score = [&] (long cand)
            {
                double s = 0;
                for (int i = 0; i < N / 2; i += 2) s += mx (natural + i) * mx (cand + i);
                return s;
            };
            for (long d = -tol; d <= tol; d += 4) { const double s = score (nominal + d); if (s > bestScore) { bestScore = s; best = nominal + d; } }
            const long coarse = best;
            for (long d = -3; d <= 3; ++d) { const double s = score (coarse + d); if (s > bestScore) { bestScore = s; best = coarse + d; } }
        }
        best = std::max (0L, best);
        prevIn = best;
        const int outPos = k * Hs;
        for (int c = 0; c < chans; ++c)
        {
            const float* src = in.getReadPointer (c);
            float* dst = out.getWritePointer (c);
            for (int i = 0; i < N; ++i)
            {
                const long si = best + i;
                if (si >= inLen || outPos + i >= out.getNumSamples()) break;
                dst[outPos + i] += src[si] * win[(size_t) i];
            }
        }
    }
    out.setSize (chans, outLen, true);
    return out;
}

/** Phase vocoder with identity phase locking (Laroche & Dolson). alpha = output length / input length. */
inline Buf phaseVocoder (const Buf& in, double alpha, double sr, const std::atomic<bool>* cancel = nullptr)
{
    const int order = sr > 60000 ? 13 : 12, N = 1 << order, Hs = N / 4;
    const double Ha = Hs / alpha;
    const int inLen = in.getNumSamples(), chans = in.getNumChannels();
    const int outLen = (int) std::ceil (inLen * alpha);
    Buf out (chans, outLen + N);
    out.clear();
    juce::dsp::FFT fft (order);
    std::vector<float> win ((size_t) N);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) N);
    const float norm = 1.0f / 1.5f; // Hann^2 at 75 % overlap sums to 1.5
    const int bins = N / 2 + 1;
    const int frames = outLen / Hs + 2;
    std::vector<std::complex<float>> tin ((size_t) N), spec ((size_t) N), tout ((size_t) N);
    std::vector<float> mag ((size_t) bins), ph ((size_t) bins), prevPh ((size_t) bins), synPh ((size_t) bins), trueF ((size_t) bins);
    std::vector<int> peaks;
    for (int c = 0; c < chans; ++c)
    {
        const float* src = in.getReadPointer (c);
        float* dst = out.getWritePointer (c);
        for (int k = 0; k < frames; ++k)
        {
            if (cancel && cancel->load()) break;
            const double pos = k * Ha;
            const long p0 = (long) pos;
            for (int i = 0; i < N; ++i)
            {
                const long si = p0 + i - N / 2;
                tin[(size_t) i] = { si >= 0 && si < inLen ? src[si] * win[(size_t) i] : 0.0f, 0.0f };
            }
            fft.perform (tin.data(), spec.data(), false);
            for (int b = 0; b < bins; ++b) { mag[(size_t) b] = std::abs (spec[(size_t) b]); ph[(size_t) b] = std::arg (spec[(size_t) b]); }
            if (k == 0) synPh = ph;
            else
            {
                const double hopIn = Ha;
                for (int b = 0; b < bins; ++b)
                {
                    const double omega = juce::MathConstants<double>::twoPi * b / N;
                    double d = ph[(size_t) b] - prevPh[(size_t) b] - omega * hopIn;
                    d -= juce::MathConstants<double>::twoPi * std::round (d / juce::MathConstants<double>::twoPi);
                    trueF[(size_t) b] = (float) (omega + d / hopIn);
                }
                peaks.clear();
                for (int b = 2; b < bins - 2; ++b)
                    if (mag[(size_t) b] > mag[(size_t) b - 1] && mag[(size_t) b] >= mag[(size_t) b + 1] && mag[(size_t) b] > mag[(size_t) b - 2] && mag[(size_t) b] >= mag[(size_t) b + 2])
                        peaks.push_back (b);
                std::vector<float> newPh ((size_t) bins);
                if (peaks.empty())
                    for (int b = 0; b < bins; ++b) newPh[(size_t) b] = synPh[(size_t) b] + trueF[(size_t) b] * (float) Hs;
                else
                {
                    for (int pk : peaks) newPh[(size_t) pk] = synPh[(size_t) pk] + trueF[(size_t) pk] * (float) Hs;
                    // lock every other bin to the peak whose region it belongs to
                    size_t pi = 0;
                    for (int b = 0; b < bins; ++b)
                    {
                        while (pi + 1 < peaks.size() && std::abs (peaks[pi + 1] - b) < std::abs (peaks[pi] - b)) ++pi;
                        const int pk = peaks[pi];
                        if (b != pk) newPh[(size_t) b] = newPh[(size_t) pk] + (ph[(size_t) b] - ph[(size_t) pk]);
                    }
                }
                synPh = newPh;
            }
            prevPh = ph;
            for (int b = 0; b < bins; ++b) spec[(size_t) b] = std::polar (mag[(size_t) b], synPh[(size_t) b]);
            for (int b = 1; b < N / 2; ++b) spec[(size_t) (N - b)] = std::conj (spec[(size_t) b]);
            fft.perform (spec.data(), tout.data(), true);
            const int outPos = k * Hs - N / 2;
            for (int i = 0; i < N; ++i)
            {
                const int oi = outPos + i;
                if (oi < 0 || oi >= out.getNumSamples()) continue;
                dst[oi] += tout[(size_t) i].real() * win[(size_t) i] * norm;
            }
        }
    }
    out.setSize (chans, outLen, true);
    return out;
}
} // namespace gch
