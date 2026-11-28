#pragma once
#include "Basics.h"

namespace gm
{
/** Synthesised stereo impulse responses: decaying noise with a faster-decaying top end. */
inline juce::AudioBuffer<float> makeImpulse (int type, double sr)
{
    struct Cfg { float t60, hiT60, bright, early; };
    static const Cfg cfgs[] = { { 1.2f, 0.5f, 8000.0f, 0.004f },    // plate
                                { 0.55f, 0.25f, 7000.0f, 0.002f },  // room
                                { 2.4f, 0.9f, 6000.0f, 0.012f },    // hall
                                { 3.8f, 1.1f, 3800.0f, 0.020f } };  // drown (dark, long)
    const auto c = cfgs[juce::jlimit (0, 3, type)];
    const int n = (int) (sr * c.t60 * 1.1);
    juce::AudioBuffer<float> ir (2, n);
    juce::Random rnd (1234 + type);
    for (int ch = 0; ch < 2; ++ch)
    {
        std::vector<float> lo ((size_t) n), hi ((size_t) n);
        for (int i = 0; i < n; ++i) lo[(size_t) i] = hi[(size_t) i] = rnd.nextFloat() * 2 - 1;
        ButterFilter fl, fh; fl.set (false, sr, 2500, 2); fh.set (true, sr, 2500, 2);
        for (int i = 0; i < n; ++i) { lo[(size_t) i] = fl.process (lo[(size_t) i], 0); hi[(size_t) i] = fh.process (hi[(size_t) i], 0); }
        auto* d = ir.getWritePointer (ch);
        for (int i = 0; i < n; ++i)
        {
            const float t = (float) i / (float) sr;
            const float fade = std::min (1.0f, t / c.early);
            d[i] = (lo[(size_t) i] * std::pow (10.0f, -3 * t / c.t60) + 0.7f * hi[(size_t) i] * std::pow (10.0f, -3 * t / c.hiT60)) * fade;
        }
        ButterFilter tone; tone.set (false, sr, c.bright, 2);
        for (int i = 0; i < n; ++i) d[i] = tone.process (d[i], 0);
    }
    return ir;
}

/** Convolution reverb with four rooms, pre-delay and a tone control on the wet signal. */
struct Reverb
{
    std::array<std::unique_ptr<juce::dsp::Convolution>, 4> conv;
    Delay pre[2];
    Biquad wetHp, wetLp;
    juce::AudioBuffer<float> wet;
    double sr = 48000; float lastTone = -1;
    void prepare (double s, int maxBlock)
    {
        sr = s;
        juce::dsp::ProcessSpec spec { sr, (juce::uint32) maxBlock, 2 };
        for (int i = 0; i < 4; ++i)
        {
            conv[(size_t) i] = std::make_unique<juce::dsp::Convolution> (juce::dsp::Convolution::NonUniform { 512 });
            conv[(size_t) i]->prepare (spec);
            conv[(size_t) i]->loadImpulseResponse (makeImpulse (i, sr), sr, juce::dsp::Convolution::Stereo::yes,
                                                   juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::yes);
        }
        for (auto& p : pre) p.prepare ((int) (sr * 0.3));
        wet.setSize (2, maxBlock);
        wetHp.set (Biquad::Type::highpass, sr, 250, 0.707, 0);
        lastTone = -1;
    }
    void reset() { for (auto& c : conv) if (c) c->reset(); for (auto& p : pre) p.reset(); wetHp.reset(); wetLp.reset(); }
    void process (juce::AudioBuffer<float>& buf, int n, int type, float mix, float predelayMs, float tone)
    {
        if (tone != lastTone) { wetLp.set (Biquad::Type::lowpass, sr, tone, 0.707, 0); lastTone = tone; }
        if (wet.getNumSamples() < n) wet.setSize (2, n, false, false, true);
        const float pd = std::max (1.0f, predelayMs * 0.001f * (float) sr);
        for (int ch = 0; ch < 2; ++ch)
        {
            const float* in = buf.getReadPointer (ch);
            float* w = wet.getWritePointer (ch);
            for (int i = 0; i < n; ++i) { pre[ch].push (in[i]); w[i] = pre[ch].read (pd); }
        }
        juce::dsp::AudioBlock<float> block (wet.getArrayOfWritePointers(), 2, (size_t) n);
        conv[(size_t) juce::jlimit (0, 3, type)]->process (juce::dsp::ProcessContextReplacing<float> (block));
        const float g = mix * 0.5f;   // normalised IRs are hot; 100 % = equal-ish loudness to the dry part
        for (int ch = 0; ch < 2; ++ch)
        {
            float* out = buf.getWritePointer (ch);
            const float* w = wet.getReadPointer (ch);
            for (int i = 0; i < n; ++i) out[i] += wetLp.process (wetHp.process (w[i], ch), ch) * g;
        }
    }
};

/** Tempo-synced stereo / ping-pong delay with filtered repeats. */
struct EchoDelay
{
    Delay d[2]; float lp[2] {}, hpS[2] {}, timeSm = -1; double sr = 48000;
    void prepare (double s) { sr = s; for (auto& x : d) x.prepare ((int) (sr * 4.2)); reset(); }
    void reset() { for (auto& x : d) x.reset(); lp[0] = lp[1] = hpS[0] = hpS[1] = 0; timeSm = -1; }
    inline void process (float& l, float& r, float timeSamples, float fb, float mix, bool ping, float lpC, float hpC)
    {
        if (timeSm < 0) timeSm = timeSamples;
        timeSm += (timeSamples - timeSm) * 0.0005f;
        float yl = d[0].read (timeSm), yr = d[1].read (timeSm);
        lp[0] += (1 - lpC) * (yl - lp[0]); lp[1] += (1 - lpC) * (yr - lp[1]);
        hpS[0] += (1 - hpC) * (lp[0] - hpS[0]); hpS[1] += (1 - hpC) * (lp[1] - hpS[1]);
        yl = lp[0] - hpS[0]; yr = lp[1] - hpS[1];
        if (ping) { d[0].push ((l + r) * 0.5f + fb * yr); d[1].push (fb * yl); }
        else { d[0].push (l + fb * yl); d[1].push (r + fb * yr); }
        l += yl * mix; r += yr * mix;
    }
};
} // namespace gm
