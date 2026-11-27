#pragma once
#include <juce_dsp/juce_dsp.h>
#include <vector>
#include <cmath>

namespace ghost
{
/** YIN pitch detector (de Cheveigné & Kawahara 2002) with an FFT-based
    difference function so it is cheap enough to run every 128 samples. */
class PitchDetector
{
public:
    void prepare (double sampleRate, int windowSize)
    {
        sr = sampleRate;
        W = windowSize;
        int order = 1;
        while ((1 << order) < 2 * W) ++order;
        fftSize = 1 << order;
        fft = std::make_unique<juce::dsp::FFT> (order);
        fftData.assign ((size_t) fftSize * 2, 0.0f);
        diff.assign ((size_t) W / 2 + 2, 0.0f);
        cmnd.assign ((size_t) W / 2 + 2, 0.0f);
        prefix.assign ((size_t) W + 1, 0.0);
    }

    struct Result { float hz = 0.0f; float clarity = 0.0f; float rmsDb = -120.0f; };

    /** x must point at W contiguous samples (oldest first). */
    Result detect (const float* x, float minHz, float maxHz, float threshold = 0.15f)
    {
        Result r;
        double e = 0.0;
        prefix[0] = 0.0;
        for (int i = 0; i < W; ++i)
        {
            e += (double) x[i] * x[i];
            prefix[(size_t) i + 1] = e;
        }
        r.rmsDb = (float) (10.0 * std::log10 (e / W + 1e-20));
        if (r.rmsDb < -55.0f)
            return r;

        const int tauMax = std::min (W / 2, (int) std::ceil (sr / minHz));
        const int tauMin = std::max (2, (int) std::floor (sr / maxHz));
        if (tauMax <= tauMin + 2)
            return r;

        // autocorrelation via FFT
        std::fill (fftData.begin(), fftData.end(), 0.0f);
        std::copy (x, x + W, fftData.begin());
        fft->performRealOnlyForwardTransform (fftData.data());
        for (int k = 0; k < fftSize; ++k)
        {
            const float re = fftData[(size_t) 2 * k], im = fftData[(size_t) 2 * k + 1];
            fftData[(size_t) 2 * k] = re * re + im * im;
            fftData[(size_t) 2 * k + 1] = 0.0f;
        }
        fft->performRealOnlyInverseTransform (fftData.data());
        const double r0 = fftData[0];
        const double scale = r0 > 0.0 ? e / r0 : 0.0; // calibrate FFT scaling

        // YIN difference: d(tau) = E[0..W-tau) + E[tau..W) - 2 r(tau)
        diff[0] = 0.0f;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            const double e1 = prefix[(size_t) (W - tau)];
            const double e2 = prefix[(size_t) W] - prefix[(size_t) tau];
            const double d = e1 + e2 - 2.0 * fftData[(size_t) tau] * scale;
            diff[(size_t) tau] = (float) std::max (0.0, d);
        }
        // cumulative mean normalised difference
        cmnd[0] = 1.0f;
        double running = 0.0;
        for (int tau = 1; tau <= tauMax; ++tau)
        {
            running += diff[(size_t) tau];
            cmnd[(size_t) tau] = running > 0.0 ? (float) (diff[(size_t) tau] * tau / running) : 1.0f;
        }

        int best = -1;
        for (int tau = tauMin; tau <= tauMax; ++tau)
        {
            if (cmnd[(size_t) tau] < threshold)
            {
                while (tau + 1 <= tauMax && cmnd[(size_t) tau + 1] < cmnd[(size_t) tau])
                    ++tau;
                best = tau;
                break;
            }
        }
        if (best < 0)
        {
            float mn = 1e9f;
            for (int tau = tauMin; tau <= tauMax; ++tau)
                if (cmnd[(size_t) tau] < mn) { mn = cmnd[(size_t) tau]; best = tau; }
            if (mn > 0.35f)
                return r; // too noisy / unvoiced
        }

        // parabolic interpolation
        double t = best;
        if (best > tauMin && best < tauMax)
        {
            const double a = cmnd[(size_t) best - 1], b = cmnd[(size_t) best], c = cmnd[(size_t) best + 1];
            const double den = a - 2.0 * b + c;
            if (std::abs (den) > 1e-12)
                t = best + 0.5 * (a - c) / den;
        }
        r.hz = (float) (sr / t);
        r.clarity = 1.0f - cmnd[(size_t) best];
        return r;
    }

    int getWindowSize() const { return W; }

private:
    double sr = 48000.0;
    int W = 2048, fftSize = 4096;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> fftData, diff, cmnd;
    std::vector<double> prefix;
};
} // namespace ghost
