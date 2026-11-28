#pragma once
#include "Basics.h"

namespace gm
{
/** 4x oversampled peak estimate (BS.1770 style true peak) on the detection path. */
struct TruePeak
{
    static constexpr int N = 129, D = 16;
    std::array<std::array<float, 33>, 4> ph {};
    std::array<std::array<float, 64>, 2> hist {};
    int pos = 0;
    TruePeak()
    {
        auto I0 = [] (double x) { double s = 1, t = 1; for (int k = 1; k < 30; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
        std::array<double, N> h {};
        const double c = (N - 1) / 2.0;
        for (int n = 0; n < N; ++n)
        {
            const double t = (n - c) / 4.0, sinc = t == 0 ? 1.0 : std::sin (juce::MathConstants<double>::pi * t) / (juce::MathConstants<double>::pi * t);
            const double r = (n - c) / c;
            h[(size_t) n] = sinc * I0 (9.0 * std::sqrt (std::max (0.0, 1 - r * r))) / I0 (9.0);
        }
        for (int p = 0; p < 4; ++p)
        {
            double sum = 0; int k = 0;
            for (int i = p; i < N; i += 4, ++k) { ph[(size_t) p][(size_t) k] = (float) h[(size_t) i]; sum += h[(size_t) i]; }
            for (int j = 0; j < k; ++j) ph[(size_t) p][(size_t) j] = (float) (ph[(size_t) p][(size_t) j] / sum);
        }
    }
    void reset() { for (auto& hh : hist) hh.fill (0); pos = 0; }
    /** push newest sample pair; returns the oversampled peak around the sample D steps back. */
    inline float push (float l, float r)
    {
        hist[0][(size_t) pos] = l; hist[1][(size_t) pos] = r;
        float m = 0;
        for (int c = 0; c < 2; ++c)
        {
            const auto& hh = hist[(size_t) c];
            const float centre = hh[(size_t) ((pos - D) & 63)];
            m = std::max (m, std::abs (centre));
            for (int p = 1; p < 4; ++p)
            {
                float acc = 0;
                const auto& t = ph[(size_t) p];
                for (int k = 0; k < 32; ++k) acc += t[(size_t) k] * hh[(size_t) ((pos - k) & 63)];
                m = std::max (m, std::abs (acc));
            }
        }
        pos = (pos + 1) & 63;
        return m;
    }
};

/** Look-ahead brickwall limiter on true-peak estimates. Fixed latency = TruePeak::D + lookahead. */
struct Limiter
{
    TruePeak tp;
    int L = 64, size = 256, mask = 255;
    std::vector<float> reqRing, gRing, dl, dr; int gPos = 0;
    std::vector<int> dq; int qh = 0, qt = 0;     // monotonic deque of absolute indices
    int64_t t = 0;
    float cur = 1, rc = 0, lastGr = 0; double acc = 0;
    double sr = 48000;
    void prepare (double s)
    {
        sr = s;
        L = std::max (8, (int) std::lround (0.0015 * sr));
        size = 1; while (size < (L + TruePeak::D) * 2 + 8) size <<= 1;
        mask = size - 1;
        reqRing.assign ((size_t) size, 1.0f); gRing.assign ((size_t) L + 1, 1.0f);
        dl.assign ((size_t) size, 0.0f); dr.assign ((size_t) size, 0.0f);
        dq.assign ((size_t) size, 0);
        reset();
    }
    int latency() const { return TruePeak::D + L; }
    void setRelease (float ms) { rc = 1.0f - (float) std::exp (-1.0 / (ms * 0.001 * sr)); }
    void reset()
    {
        tp.reset(); std::fill (reqRing.begin(), reqRing.end(), 1.0f); std::fill (gRing.begin(), gRing.end(), 1.0f);
        std::fill (dl.begin(), dl.end(), 0.0f); std::fill (dr.begin(), dr.end(), 0.0f);
        qh = qt = 0; t = 0; cur = 1; acc = (double) (L + 1); lastGr = 0; gPos = 0;
    }
    /** in: already driven signal. out: limited, delayed by latency(). */
    inline void process (float& l, float& r, float ceiling, bool active)
    {
        const int64_t i = t++;
        dl[(size_t) (i & mask)] = l; dr[(size_t) (i & mask)] = r;
        const float pk = tp.push (l, r);
        const int64_t k = i - TruePeak::D;                       // index whose peak we now know
        const float req = active && pk > ceiling ? ceiling / pk : 1.0f;
        reqRing[(size_t) (k & mask)] = req;
        // window min over req[k-L .. k]  -> value for sample j = k - L
        while (qt > qh && reqRing[(size_t) (dq[(size_t) ((qt - 1) & mask)] & mask)] >= req) --qt;
        dq[(size_t) (qt & mask)] = (int) (k & 0x7fffffff); ++qt;
        while (qt > qh && (int) (k & 0x7fffffff) - dq[(size_t) (qh & mask)] > L) ++qh;
        const float m = reqRing[(size_t) (dq[(size_t) (qh & mask)] & mask)];
        cur += (1.0f - cur) * rc;
        if (m < cur) cur = m;
        const int64_t j = k - L;
        acc += cur - gRing[(size_t) gPos];                      // moving average of the last L+1 smoothed gains
        gRing[(size_t) gPos] = cur; gPos = (gPos + 1) % (L + 1);
        const float g = std::min (1.0f, (float) (acc / (L + 1)));
        lastGr = -gainToDb (g);
        l = dl[(size_t) (j & mask)] * g; r = dr[(size_t) (j & mask)] * g;
        if (active) { l = juce::jlimit (-ceiling, ceiling, l); r = juce::jlimit (-ceiling, ceiling, r); }
    }
};

/** BS.1770 K-weighted loudness: momentary, short-term, and gated integrated for Auto Level. */
struct Loudness
{
    Biquad shelf, hp;
    int hop = 4800, count = 0;
    double accum = 0;
    std::array<double, 30> sub {}; int subPos = 0, subFilled = 0;
    std::vector<double> blocks; int nBlocks = 0;   // 400 ms block energies while integrating
    bool integrating = false;
    double sr = 48000;
    void prepare (double s)
    {
        sr = s;
        const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
        double K = std::tan (juce::MathConstants<double>::pi * f0 / sr);
        const double Vh = std::pow (10.0, G / 20), Vb = std::pow (Vh, 0.4996667741545416);
        double a0 = 1 + K / Q + K * K;
        shelf.b0 = (Vh + Vb * K / Q + K * K) / a0; shelf.b1 = 2 * (K * K - Vh) / a0; shelf.b2 = (Vh - Vb * K / Q + K * K) / a0;
        shelf.a1 = 2 * (K * K - 1) / a0; shelf.a2 = (1 - K / Q + K * K) / a0;
        const double f1 = 38.13547087602444, Q1 = 0.5003270373238773;
        K = std::tan (juce::MathConstants<double>::pi * f1 / sr); a0 = 1 + K / Q1 + K * K;
        hp.b0 = 1; hp.b1 = -2; hp.b2 = 1; hp.a1 = 2 * (K * K - 1) / a0; hp.a2 = (1 - K / Q1 + K * K) / a0;
        hop = (int) std::lround (sr * 0.1);
        blocks.assign (4000, 0.0);
        reset();
    }
    void reset() { shelf.reset(); hp.reset(); count = 0; accum = 0; sub.fill (0); subPos = 0; subFilled = 0; nBlocks = 0; }
    void startIntegrating() { nBlocks = 0; integrating = true; }
    inline void push (float l, float r)
    {
        const float kl = hp.process (shelf.process (l, 0), 0), kr = hp.process (shelf.process (r, 1), 1);
        accum += (double) kl * kl + (double) kr * kr;
        if (++count >= hop)
        {
            sub[(size_t) subPos] = accum / hop; subPos = (subPos + 1) % 30; subFilled = std::min (30, subFilled + 1);
            accum = 0; count = 0;
            if (integrating && subFilled >= 4 && nBlocks < (int) blocks.size())
            {
                double m = 0; for (int k = 1; k <= 4; ++k) m += sub[(size_t) ((subPos - k + 30) % 30)];
                blocks[(size_t) nBlocks++] = m / 4;
            }
        }
    }
    static double toLufs (double e) { return -0.691 + 10.0 * std::log10 (e + 1e-20); }
    double momentary() const { double m = 0; int n = std::min (4, subFilled); for (int k = 1; k <= n; ++k) m += sub[(size_t) ((subPos - k + 30) % 30)]; return n ? toLufs (m / n) : -100; }
    double shortTerm() const { double m = 0; for (int k = 0; k < subFilled; ++k) m += sub[(size_t) k]; return subFilled ? toLufs (m / subFilled) : -100; }
    /** gated integrated loudness of the blocks collected since startIntegrating(); counts non-silent seconds too. */
    double integrated (double* activeSeconds = nullptr) const
    {
        double s = 0; int n = 0;
        for (int i = 0; i < nBlocks; ++i) if (toLufs (blocks[(size_t) i]) > -70) { s += blocks[(size_t) i]; ++n; }
        if (activeSeconds) *activeSeconds = n * 0.1;
        if (! n) return -100;
        const double rel = toLufs (s / n) - 10;
        double s2 = 0; int n2 = 0;
        for (int i = 0; i < nBlocks; ++i) if (toLufs (blocks[(size_t) i]) > rel) { s2 += blocks[(size_t) i]; ++n2; }
        return n2 ? toLufs (s2 / n2) : -100;
    }
};
} // namespace gm
