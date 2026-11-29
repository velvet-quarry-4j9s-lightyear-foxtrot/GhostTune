#pragma once
// STFT helpers shared by the drum splitter and the stem post-processing (residual / bleed clean-up).
// sqrt-Hann analysis + synthesis windows at 75% overlap reconstruct the input exactly.
#include <juce_dsp/juce_dsp.h>
#include <complex>
#include <vector>

namespace gsp
{
using Buf = juce::AudioBuffer<float>;
using Cpx = std::complex<float>;

struct Stft
{
    int order = 11, N = 2048, hop = 512, bins = 1025;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> win;

    explicit Stft (int fftOrder = 11)
    {
        order = fftOrder; N = 1 << order; hop = N / 4; bins = N / 2 + 1;
        fft = std::make_unique<juce::dsp::FFT> (order);
        win.resize ((size_t) N);
        for (int i = 0; i < N; ++i) win[(size_t) i] = std::sqrt (0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) N));
    }

    int offset() const { return N - hop; } // pad so every sample (edges included) is covered by 4 frames
    int numFrames (int len) const { return (len + offset()) / hop + 1; }

    /** Spectrogram of one channel: frames x bins (frame-major). Frame t starts at sample t * hop - (N - hop). */
    void forward (const float* x, int len, std::vector<Cpx>& out) const
    {
        const int T = numFrames (len);
        out.assign ((size_t) T * (size_t) bins, Cpx {});
        std::vector<Cpx> buf ((size_t) N), spec ((size_t) N);
        for (int t = 0; t < T; ++t)
        {
            const int start = t * hop - offset();
            for (int i = 0; i < N; ++i)
            {
                const int k = start + i;
                buf[(size_t) i] = Cpx (k >= 0 && k < len ? x[k] * win[(size_t) i] : 0.0f, 0.0f);
            }
            fft->perform (buf.data(), spec.data(), false);
            std::copy (spec.begin(), spec.begin() + bins, out.begin() + (ptrdiff_t) t * bins);
        }
    }

    /** Overlap-add inverse back to `len` samples. */
    void inverse (const std::vector<Cpx>& in, int len, float* y) const
    {
        const int T = (int) (in.size() / (size_t) bins);
        std::vector<float> acc ((size_t) len + (size_t) N * 3, 0.0f);
        std::vector<Cpx> spec ((size_t) N), buf ((size_t) N);
        for (int t = 0; t < T; ++t)
        {
            const Cpx* s = in.data() + (ptrdiff_t) t * bins;
            for (int k = 0; k < bins; ++k) spec[(size_t) k] = s[k];
            for (int k = bins; k < N; ++k) spec[(size_t) k] = std::conj (s[N - k]);
            fft->perform (spec.data(), buf.data(), true); // JUCE inverse already scales by 1/N
            const int start = t * hop; // index into acc, which is shifted by offset()
            for (int i = 0; i < N; ++i) acc[(size_t) (start + i)] += buf[(size_t) i].real() * win[(size_t) i];
        }
        // sqrt-Hann^2 = Hann; Hann at hop N/4 sums to 2
        for (int i = 0; i < len; ++i) y[i] = acc[(size_t) (i + offset())] * 0.5f;
    }
};

/** Mono magnitude (sqrt of the mean channel power) from per-channel spectra. */
inline std::vector<float> monoMagnitude (const std::vector<std::vector<Cpx>>& chans)
{
    std::vector<float> m (chans[0].size());
    const float inv = 1.0f / (float) chans.size();
    for (size_t i = 0; i < m.size(); ++i)
    {
        float p = 0;
        for (auto& c : chans) p += std::norm (c[i]);
        m[i] = std::sqrt (p * inv);
    }
    return m;
}

/** Signal-to-distortion ratio in dB (for tests / the UI's self-check). */
inline double sdr (const Buf& ref, const Buf& est)
{
    double num = 0, den = 0;
    const int n = std::min (ref.getNumSamples(), est.getNumSamples());
    for (int c = 0; c < std::min (ref.getNumChannels(), est.getNumChannels()); ++c)
        for (int i = 0; i < n; ++i) { const double r = ref.getSample (c, i), e = est.getSample (c, i); num += r * r; den += (r - e) * (r - e); }
    return 10.0 * std::log10 ((num + 1e-12) / (den + 1e-12));
}
} // namespace gsp
