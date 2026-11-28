#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cmath>
#include <complex>
#include <vector>

namespace gm
{
inline float dbToGain (float db) { return std::pow (10.0f, db / 20.0f); }
inline float gainToDb (float g) { return 20.0f * std::log10 (std::max (g, 1.0e-9f)); }

/** RBJ cookbook biquad, transposed direct form II, double-precision state. */
struct Biquad
{
    enum class Type { lowpass, highpass, bell, lowShelf, highShelf, bandpass };
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    std::array<double, 2> z1 {}, z2 {};

    void set (Type t, double sr, double f, double q, double gainDb)
    {
        f = juce::jlimit (5.0, sr * 0.49, f);
        const double A = std::pow (10.0, gainDb / 40.0), w0 = juce::MathConstants<double>::twoPi * f / sr;
        const double cw = std::cos (w0), sw = std::sin (w0), alpha = sw / (2.0 * q);
        double B0, B1, B2, A0, A1, A2;
        switch (t)
        {
            case Type::lowpass:  B0 = (1 - cw) / 2; B1 = 1 - cw; B2 = (1 - cw) / 2; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
            case Type::highpass: B0 = (1 + cw) / 2; B1 = -(1 + cw); B2 = (1 + cw) / 2; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
            case Type::bandpass: B0 = alpha; B1 = 0; B2 = -alpha; A0 = 1 + alpha; A1 = -2 * cw; A2 = 1 - alpha; break;
            case Type::bell:     B0 = 1 + alpha * A; B1 = -2 * cw; B2 = 1 - alpha * A; A0 = 1 + alpha / A; A1 = -2 * cw; A2 = 1 - alpha / A; break;
            case Type::lowShelf:
            {
                const double s = 2 * std::sqrt (A) * alpha;
                B0 = A * ((A + 1) - (A - 1) * cw + s); B1 = 2 * A * ((A - 1) - (A + 1) * cw); B2 = A * ((A + 1) - (A - 1) * cw - s);
                A0 = (A + 1) + (A - 1) * cw + s; A1 = -2 * ((A - 1) + (A + 1) * cw); A2 = (A + 1) + (A - 1) * cw - s; break;
            }
            case Type::highShelf:
            default:
            {
                const double s = 2 * std::sqrt (A) * alpha;
                B0 = A * ((A + 1) + (A - 1) * cw + s); B1 = -2 * A * ((A - 1) + (A + 1) * cw); B2 = A * ((A + 1) + (A - 1) * cw - s);
                A0 = (A + 1) - (A - 1) * cw + s; A1 = 2 * ((A - 1) - (A + 1) * cw); A2 = (A + 1) - (A - 1) * cw - s; break;
            }
        }
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }
    void reset() { z1 = {}; z2 = {}; }
    inline float process (float x, int ch)
    {
        const double y = b0 * x + z1[(size_t) ch];
        z1[(size_t) ch] = b1 * x - a1 * y + z2[(size_t) ch];
        z2[(size_t) ch] = b2 * x - a2 * y;
        return (float) y;
    }
    /** |H| at frequency f (for drawing the EQ curve). */
    double magnitude (double f, double sr) const
    {
        const std::complex<double> z = std::polar (1.0, -juce::MathConstants<double>::twoPi * f / sr);
        const auto num = b0 + b1 * z + b2 * z * z, den = 1.0 + a1 * z + a2 * z * z;
        return std::abs (num / den);
    }
};

/** Butterworth high/low pass of order 2, 4 or 8 made from cascaded biquads. */
struct ButterFilter
{
    std::array<Biquad, 4> stages;
    int count = 1;
    void set (bool high, double sr, double f, int order)
    {
        static const double q2[] = { 0.70710678 }, q4[] = { 0.54119610, 1.30656296 }, q8[] = { 0.50979558, 0.60134489, 0.89997622, 2.56291545 };
        const double* qs = order >= 8 ? q8 : order >= 4 ? q4 : q2;
        count = order >= 8 ? 4 : order >= 4 ? 2 : 1;
        for (int i = 0; i < count; ++i)
            stages[(size_t) i].set (high ? Biquad::Type::highpass : Biquad::Type::lowpass, sr, f, qs[i], 0.0);
    }
    void reset() { for (auto& s : stages) s.reset(); }
    inline float process (float x, int ch) { for (int i = 0; i < count; ++i) x = stages[(size_t) i].process (x, ch); return x; }
    double magnitude (double f, double sr) const { double m = 1; for (int i = 0; i < count; ++i) m *= stages[(size_t) i].magnitude (f, sr); return m; }
};

/** Exponential smoothing coefficient for a time constant in ms. */
inline float coefMs (float ms, double sr) { return ms <= 0.0f ? 0.0f : (float) std::exp (-1.0 / (ms * 0.001 * sr)); }

/** Simple circular delay line with fractional read. */
struct Delay
{
    std::vector<float> buf; int w = 0, mask = 0;
    void prepare (int maxSamples) { int n = 1; while (n < maxSamples + 4) n <<= 1; buf.assign ((size_t) n, 0.0f); mask = n - 1; w = 0; }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); w = 0; }
    inline void push (float x) { buf[(size_t) w] = x; w = (w + 1) & mask; }
    inline float read (float delay) const   // delay >= 1 means "previous sample"
    {
        float rp = (float) w - delay;
        while (rp < 0) rp += (float) buf.size();
        const int i0 = (int) rp; const float t = rp - (float) i0;
        return buf[(size_t) (i0 & mask)] * (1 - t) + buf[(size_t) ((i0 + 1) & mask)] * t;
    }
    inline float readInt (int delay) const { return buf[(size_t) ((w - delay) & mask)]; }
};
} // namespace gm
