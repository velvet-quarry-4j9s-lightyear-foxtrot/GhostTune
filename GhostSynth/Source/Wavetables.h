#pragma once
// GhostSynth wavetables: 20 built-in tables (all generated from maths, nothing copied), band-limited per octave,
// plus WAV import (Serum-style 2048-sample frames, single cycles, or any sound sliced into frames).
#include <juce_dsp/juce_dsp.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <vector>
#include <memory>
#include <cmath>

namespace gs
{
constexpr int kFrameLen = 2048;
constexpr int kLevels = 11; // mip level l allows harmonics up to 1024 >> l

class Wavetable
{
public:
    juce::String name;
    int frames = 0;

    /** Build from time-domain frames (each kFrameLen samples). */
    void build (const juce::String& n, const std::vector<std::vector<float>>& src, bool normalise = true)
    {
        name = n;
        frames = (int) src.size();
        offsets.assign ((size_t) frames * kLevels, 0);
        lens.resize (kLevels);
        size_t total = 0;
        for (int l = 0; l < kLevels; ++l) { lens[(size_t) l] = levelLen (l); total += (size_t) lens[(size_t) l]; }
        data.assign (total * (size_t) frames, 0.0f);
        juce::dsp::FFT fwd (11);
        std::vector<std::unique_ptr<juce::dsp::FFT>> invs;
        for (int l = 0; l < kLevels; ++l) invs.push_back (std::make_unique<juce::dsp::FFT> ((int) std::round (std::log2 ((double) lens[(size_t) l]))));
        std::vector<std::complex<float>> spec (kFrameLen), tmp (kFrameLen);
        size_t pos = 0;
        for (int f = 0; f < frames; ++f)
        {
            for (int i = 0; i < kFrameLen; ++i) tmp[(size_t) i] = { src[(size_t) f][(size_t) i], 0.0f };
            fwd.perform (tmp.data(), spec.data(), false);
            spec[0] = 0; // no DC
            float peak = 0;
            for (int l = 0; l < kLevels; ++l)
            {
                const int len = lens[(size_t) l];
                const int maxH = std::min (1024 >> l, len / 2 - 1);
                auto& inv = *invs[(size_t) l];
                std::vector<std::complex<float>> s ((size_t) len, { 0, 0 }), o ((size_t) len);
                const float scale = 1.0f / (float) kFrameLen;
                for (int h = 1; h <= maxH; ++h)
                {
                    s[(size_t) h] = spec[(size_t) h] * scale;
                    s[(size_t) (len - h)] = spec[(size_t) (kFrameLen - h)] * scale;
                }
                inv.perform (s.data(), o.data(), true);
                offsets[(size_t) (f * kLevels + l)] = pos;
                for (int i = 0; i < len; ++i) data[pos + (size_t) i] = o[(size_t) i].real() * (float) len;
                if (l == 0) for (int i = 0; i < len; ++i) peak = std::max (peak, std::abs (data[pos + (size_t) i]));
                pos += (size_t) len;
            }
            if (normalise && peak > 1e-6f)
                for (int l = 0; l < kLevels; ++l)
                {
                    const size_t o = offsets[(size_t) (f * kLevels + l)];
                    for (int i = 0; i < lens[(size_t) l]; ++i) data[o + (size_t) i] /= peak;
                }
        }
        raw = src;
    }

    static int levelLen (int l) { return juce::jlimit (64, kFrameLen, (4 * (1024 >> l))); }

    /** Pick the mip level for a fundamental (Hz) at sample rate sr. */
    static int levelFor (float freq, float sr)
    {
        const float maxH = (sr * 0.5f) / std::max (1.0f, freq);
        int l = 0;
        while (l < kLevels - 1 && (float) (1024 >> l) > maxH) ++l;
        return l;
    }

    inline float read (int frame, int level, float phase) const
    {
        const int len = lens[(size_t) level];
        const float* d = data.data() + offsets[(size_t) (frame * kLevels + level)];
        const float x = phase * (float) len;
        int i0 = (int) x;
        const float fr = x - (float) i0;
        i0 &= (len - 1);
        const int i1 = (i0 + 1) & (len - 1);
        return d[i0] + (d[i1] - d[i0]) * fr;
    }

    /** position 0..1 across frames, interpolated between neighbouring frames */
    inline float sample (float position, int level, float phase) const
    {
        if (frames <= 1) return read (0, level, phase);
        const float fp = juce::jlimit (0.0f, 1.0f, position) * (float) (frames - 1);
        const int f0 = (int) fp;
        const int f1 = std::min (f0 + 1, frames - 1);
        const float t = fp - (float) f0;
        const float a = read (f0, level, phase);
        return t < 1e-4f ? a : a + (read (f1, level, phase) - a) * t;
    }

    std::vector<std::vector<float>> raw; // original frames (for display + saving imported tables)

private:
    std::vector<float> data;
    std::vector<size_t> offsets;
    std::vector<int> lens;
};

// ===================================================================================================== built-ins
namespace gen
{
constexpr float pi = juce::MathConstants<float>::pi, tau = juce::MathConstants<float>::twoPi;

inline std::vector<float> additive (const std::function<float (int)>& amp, const std::function<float (int)>& ph = nullptr, int maxH = 512)
{
    std::vector<float> f ((size_t) kFrameLen, 0.0f);
    for (int h = 1; h <= maxH; ++h)
    {
        const float a = amp (h);
        if (std::abs (a) < 1e-6f) continue;
        const float p = ph ? ph (h) : 0.0f;
        for (int i = 0; i < kFrameLen; ++i) f[(size_t) i] += a * std::sin (tau * (float) h * (float) i / kFrameLen + p);
    }
    return f;
}

inline std::vector<float> fromFn (const std::function<float (float)>& fn)
{
    std::vector<float> f ((size_t) kFrameLen);
    for (int i = 0; i < kFrameLen; ++i) f[(size_t) i] = fn ((float) i / kFrameLen);
    return f;
}

inline std::vector<std::vector<float>> morph (const std::vector<std::vector<float>>& keys, int frames)
{
    std::vector<std::vector<float>> out;
    for (int f = 0; f < frames; ++f)
    {
        const float p = (float) f / (float) (frames - 1) * (float) (keys.size() - 1);
        const int k = std::min ((int) p, (int) keys.size() - 2);
        const float t = p - (float) k;
        std::vector<float> v ((size_t) kFrameLen);
        for (int i = 0; i < kFrameLen; ++i) v[(size_t) i] = keys[(size_t) k][(size_t) i] * (1 - t) + keys[(size_t) k + 1][(size_t) i] * t;
        out.push_back (v);
    }
    return out;
}

inline float formant (float freqRatio, float centre, float bw) { const float d = (freqRatio - centre) / bw; return std::exp (-d * d); }

inline std::vector<std::vector<float>> vowelTable (const std::vector<std::pair<float, float>>& f1f2, int frames, float baseHz, float breath)
{
    std::vector<std::vector<float>> keys;
    for (auto& v : f1f2)
        keys.push_back (additive ([&] (int h)
        {
            const float hz = baseHz * (float) h;
            const float a = formant (hz, v.first, 110) + 0.7f * formant (hz, v.second, 160) + 0.25f * formant (hz, 2600, 300);
            return (a + breath / (float) h) / std::sqrt ((float) h);
        }, nullptr, 80));
    return morph (keys, frames);
}
} // namespace gen

inline juce::StringArray builtinNames()
{
    return { "Basic Shapes", "Pulse Width", "Analog Stack", "Harmonic Sweep", "Formant Vowels", "Digital Grit", "FM Bells",
             "Hollow Square", "Organ Drawbars", "Sync Sweep", "Growl", "Soft Pluck", "Choir Ah", "Wavefold", "Spectral Pad",
             "808 Sub", "Glass", "Reese", "Vocal Talk", "Noise Cycle" };
}

inline std::vector<std::vector<float>> makeBuiltin (int idx)
{
    using namespace gen;
    const int F = 32;
    juce::Random rnd (1234 + idx);
    switch (idx)
    {
        case 0: // sine -> triangle -> saw -> square
        {
            auto sine = additive ([] (int h) { return h == 1 ? 1.0f : 0.0f; });
            auto tri  = additive ([] (int h) { return h % 2 ? ((h / 2) % 2 ? -1.0f : 1.0f) / (float) (h * h) : 0.0f; });
            auto saw  = additive ([] (int h) { return 1.0f / (float) h; });
            auto sq   = additive ([] (int h) { return h % 2 ? 1.0f / (float) h : 0.0f; });
            return morph ({ sine, tri, saw, sq }, F);
        }
        case 1: // pulse width 50% -> 4%
        {
            std::vector<std::vector<float>> v;
            for (int f = 0; f < F; ++f)
            {
                const float w = 0.5f - 0.46f * (float) f / (F - 1);
                v.push_back (additive ([w] (int h) { return std::sin (pi * (float) h * w) / (float) h; }));
            }
            return v;
        }
        case 2: // saw -> stacked saws (octave + fifth + 2 octaves)
        {
            std::vector<std::vector<float>> v;
            for (int f = 0; f < F; ++f)
            {
                const float t = (float) f / (F - 1);
                v.push_back (additive ([t] (int h)
                {
                    float a = 1.0f / (float) h;
                    if (h % 2 == 0) a += t * 0.8f / (float) (h / 2) * 0.5f;
                    if (h % 3 == 0) a += t * 0.6f / (float) (h / 3) * 0.4f;
                    if (h % 4 == 0) a += t * 0.5f / (float) (h / 4) * 0.3f;
                    return a;
                }, [] (int h) { return (float) (h % 7) * 0.9f; }));
            }
            return v;
        }
        case 3: // 1 harmonic -> 64 harmonics
        {
            std::vector<std::vector<float>> v;
            for (int f = 0; f < F; ++f)
            {
                const float n = 1.0f + 63.0f * std::pow ((float) f / (F - 1), 2.0f);
                v.push_back (additive ([n] (int h) { return (float) h <= n ? 1.0f / std::sqrt ((float) h) : ((float) h < n + 1 ? (n + 1 - (float) h) / std::sqrt ((float) h) : 0.0f); }, nullptr, 70));
            }
            return v;
        }
        case 4: return vowelTable ({ { 800, 1150 }, { 400, 2000 }, { 300, 2500 }, { 450, 800 }, { 325, 700 } }, F, 110, 0.05f);
        case 5: // sine -> crushed sine (fewer levels)
        {
            std::vector<std::vector<float>> v;
            for (int f = 0; f < F; ++f)
            {
                const float steps = 64.0f * std::pow (0.88f, (float) f) + 1.5f;
                v.push_back (fromFn ([steps] (float x) { return std::round (std::sin (tau * x) * steps) / steps; }));
            }
            return v;
        }
        case 6: // 2-op FM, ratio 3.5 -> 1 cycle approximations with rising index
        {
            std::vector<std::vector<float>> v;
            for (int f = 0; f < F; ++f)
            {
                const float idx2 = 6.0f * (float) f / (F - 1);
                v.push_back (fromFn ([idx2] (float x) { return std::sin (tau * x + idx2 * std::sin (tau * 4.0f * x)) * 0.6f + 0.4f * std::sin (tau * x + idx2 * 0.5f * std::sin (tau * 7.0f * x)); }));
            }
            return v;
        }
        case 7: // odd harmonics, even harmonics fade in
        {
            std::vector<std::vector<float>> v;
            for (int f = 0; f < F; ++f)
            {
                const float t = (float) f / (F - 1);
                v.push_back (additive ([t] (int h) { return (h % 2 ? 1.0f : t * 0.8f) / std::pow ((float) h, 1.15f - 0.3f * t); }));
            }
            return v;
        }
        case 8: // drawbar organ registrations
        {
            const int regs[5][9] = { { 8, 8, 8, 0, 0, 0, 0, 0, 0 }, { 8, 8, 8, 8, 0, 0, 0, 0, 8 }, { 8, 6, 8, 6, 4, 0, 0, 0, 0 }, { 8, 8, 8, 8, 8, 8, 8, 8, 8 }, { 0, 0, 8, 0, 0, 8, 0, 8, 8 } };
            const float harm[9] = { 0.5f, 1.5f, 1, 2, 3, 4, 5, 6, 8 };
            std::vector<std::vector<float>> keys;
            for (auto& r : regs)
            {
                std::vector<float> fr ((size_t) kFrameLen, 0.0f);
                for (int d = 0; d < 9; ++d)
                {
                    const float hh = harm[d] * 2.0f; // keep integer cycles: everything an octave up
                    for (int i = 0; i < kFrameLen; ++i) fr[(size_t) i] += (float) r[d] / 8.0f * std::sin (tau * hh * (float) i / kFrameLen);
                }
                keys.push_back (fr);
            }
            return morph (keys, F);
        }
        case 9: // hard sync saw: slave 1x -> 8x
        {
            std::vector<std::vector<float>> v;
            for (int f = 0; f < F; ++f)
            {
                const float r = 1.0f + 7.0f * (float) f / (F - 1);
                v.push_back (fromFn ([r] (float x) { const float p = std::fmod (x * r, 1.0f); return (2 * p - 1) * (1.0f - x * 0.3f); }));
            }
            return v;
        }
        case 10: // growl: phase-distorted saw + fold
        {
            std::vector<std::vector<float>> v;
            for (int f = 0; f < F; ++f)
            {
                const float t = (float) f / (F - 1);
                v.push_back (fromFn ([t] (float x)
                {
                    const float pd = x + t * 0.25f * std::sin (tau * x * 3.0f);
                    const float s = std::sin (tau * pd) + 0.5f * std::sin (tau * 2 * pd);
                    return std::sin (s * (1.0f + 4.0f * t));
                }));
            }
            return v;
        }
        case 11: // bright -> dark (for plucks: modulate position with an envelope)
        {
            std::vector<std::vector<float>> v;
            for (int f = 0; f < F; ++f)
            {
                const float t = (float) f / (F - 1);
                const float roll = 0.3f + 3.0f * t;
                v.push_back (additive ([roll] (int h) { return std::exp (-(float) (h - 1) * roll * 0.15f) / std::pow ((float) h, 0.6f); }, [] (int h) { return h * 0.3f; }, 200));
            }
            return v;
        }
        case 12: return vowelTable ({ { 700, 1100 }, { 600, 1000 }, { 500, 850 }, { 400, 800 } }, F, 130, 0.25f);
        case 13: // sine through a wavefolder
        {
            std::vector<std::vector<float>> v;
            for (int f = 0; f < F; ++f)
            {
                const float g = 1.0f + 7.0f * (float) f / (F - 1);
                v.push_back (fromFn ([g] (float x) { return std::sin (g * std::sin (tau * x)); }));
            }
            return v;
        }
        case 14: // spectral pad: smooth random spectra
        {
            std::vector<std::vector<float>> keys;
            for (int k = 0; k < 6; ++k)
            {
                std::vector<float> amps (65), phs (65);
                for (int h = 1; h <= 64; ++h) { amps[(size_t) h] = rnd.nextFloat() * std::exp (-(float) h / (6.0f + 4.0f * (float) k)); phs[(size_t) h] = rnd.nextFloat() * tau; }
                keys.push_back (additive ([&] (int h) { return h <= 64 ? amps[(size_t) h] : 0.0f; }, [&] (int h) { return h <= 64 ? phs[(size_t) h] : 0.0f; }, 64));
            }
            return morph (keys, F);
        }
        case 15: // 808 sub: sine -> warm harmonics
        {
            std::vector<std::vector<float>> v;
            for (int f = 0; f < F; ++f)
            {
                const float t = (float) f / (F - 1);
                v.push_back (fromFn ([t] (float x) { return std::tanh ((1.0f + 5.0f * t) * std::sin (tau * x)) / std::tanh (1.0f + 5.0f * t); }));
            }
            return v;
        }
        case 16: // glass: sparse high partials
        {
            const int parts[] = { 1, 3, 6, 9, 13, 17, 23 };
            std::vector<std::vector<float>> v;
            for (int f = 0; f < F; ++f)
            {
                const float t = (float) f / (F - 1);
                v.push_back (additive ([&] (int h)
                {
                    for (int i = 0; i < 7; ++i) if (parts[i] == h) return (i == 0 ? 1.0f : (0.3f + 0.7f * t) / (1.0f + (float) i * 0.6f));
                    return 0.0f;
                }, nullptr, 30));
            }
            return v;
        }
        case 17: // reese: saw + phase-shifted saw (the beating is baked into the table)
        {
            std::vector<std::vector<float>> v;
            for (int f = 0; f < F; ++f)
            {
                const float sh = 0.5f * (float) f / (F - 1);
                v.push_back (additive ([] (int h) { return 1.0f / (float) h; }, nullptr, 256));
                auto b = additive ([] (int h) { return 1.0f / (float) h; }, [sh] (int h) { return tau * sh * (float) h; }, 256);
                for (int i = 0; i < kFrameLen; ++i) v.back()[(size_t) i] += b[(size_t) i] * 0.9f;
            }
            return v;
        }
        case 18: return vowelTable ({ { 300, 870 }, { 640, 1190 }, { 850, 1600 }, { 640, 1190 }, { 300, 870 } }, F, 100, 0.0f);
        default: // noise cycle: bright -> dark random spectra
        {
            std::vector<std::vector<float>> v;
            for (int f = 0; f < F; ++f)
            {
                const float t = (float) f / (F - 1);
                std::vector<float> amps (257), phs (257);
                for (int h = 1; h <= 256; ++h) { amps[(size_t) h] = (0.3f + rnd.nextFloat()) * std::exp (-(float) h * t * 0.05f); phs[(size_t) h] = rnd.nextFloat() * tau; }
                v.push_back (additive ([&] (int h) { return amps[(size_t) h] / std::sqrt ((float) h); }, [&] (int h) { return phs[(size_t) h]; }, 256));
            }
            return v;
        }
    }
}

/** All built-in tables, generated once and shared by every instance. */
inline std::shared_ptr<const std::vector<Wavetable>> builtins()
{
    static std::shared_ptr<const std::vector<Wavetable>> all = []
    {
        auto v = std::make_shared<std::vector<Wavetable>>();
        const auto names = builtinNames();
        for (int i = 0; i < names.size(); ++i) { v->emplace_back(); v->back().build (names[i], makeBuiltin (i)); }
        return std::shared_ptr<const std::vector<Wavetable>> (v);
    }();
    return all;
}

/** Load a WAV/AIFF/FLAC as a wavetable. Serum-format files (2048-sample frames) load frame-for-frame. */
inline std::unique_ptr<Wavetable> importTable (const juce::File& file, juce::String& error)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (file));
    if (r == nullptr) { error = "Can't read that file (use WAV, AIFF or FLAC)."; return nullptr; }
    const auto len = (int) std::min<juce::int64> (r->lengthInSamples, 2048 * 256);
    if (len < 16) { error = "File is too short."; return nullptr; }
    juce::AudioBuffer<float> buf (1, len);
    r->read (&buf, 0, len, 0, true, false);
    const float* d = buf.getReadPointer (0);
    std::vector<std::vector<float>> frames;
    auto resampleCycle = [&] (int start, int n)
    {
        std::vector<float> f ((size_t) kFrameLen);
        for (int i = 0; i < kFrameLen; ++i)
        {
            const float x = (float) start + (float) i * (float) n / kFrameLen;
            const int i0 = juce::jlimit (0, len - 1, (int) x), i1 = std::min (i0 + 1, len - 1);
            const float t = x - std::floor (x);
            f[(size_t) i] = d[i0] * (1 - t) + d[i1] * t;
        }
        return f;
    };
    if (len % kFrameLen == 0)
        for (int s = 0; s < len; s += kFrameLen) frames.push_back (resampleCycle (s, kFrameLen));
    else if (len <= 4096)
        frames.push_back (resampleCycle (0, len));
    else
    {
        // any other sound: 64 slices, each slice's first ~2048 samples become a frame (window-smoothed at the seam)
        const int count = 64, step = len / count;
        for (int k = 0; k < count; ++k)
        {
            auto f = resampleCycle (k * step, std::min (step, 2048));
            for (int i = 0; i < 64; ++i) { const float w = (float) i / 64.0f; f[(size_t) (kFrameLen - 1 - i)] = f[(size_t) (kFrameLen - 1 - i)] * w + f[0] * (1 - w); }
            frames.push_back (f);
        }
    }
    auto t = std::make_unique<Wavetable>();
    t->build (file.getFileNameWithoutExtension(), frames);
    return t;
}
} // namespace gs
