#pragma once
// Small built-in preview synth so you can hear progressions before dragging them into FL.
#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>

namespace gc
{
struct Svf // TPT state-variable low-pass
{
    float ic1 = 0, ic2 = 0, g = 0.1f, k = 1.2f;
    void set (float fc, float sr, float q = 0.8f)
    {
        fc = juce::jlimit (20.0f, sr * 0.45f, fc);
        g = std::tan (juce::MathConstants<float>::pi * fc / sr);
        k = 1.0f / q;
    }
    float lp (float x)
    {
        const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
        return v2;
    }
    void reset() { ic1 = ic2 = 0; }
};

inline float polyBlep (float t, float dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}

struct GSound : juce::SynthesiserSound
{
    bool appliesToNote (int) override { return true; }
    bool appliesToChannel (int) override { return true; }
};

/** type: 0 keys (electric piano), 1 pad, 2 pluck, 3 bass, 4 lead */
class GVoice : public juce::SynthesiserVoice
{
public:
    explicit GVoice (std::atomic<int>* typeSource, int fixedType = -1) : typeSrc (typeSource), fixed (fixedType) {}
    bool canPlaySound (juce::SynthesiserSound* s) override { return dynamic_cast<GSound*> (s) != nullptr; }

    void startNote (int note, float velocity, juce::SynthesiserSound*, int) override
    {
        type = fixed >= 0 ? fixed : (typeSrc ? typeSrc->load() : 0);
        sr = (float) getSampleRate();
        freq = (float) juce::MidiMessage::getMidiNoteInHertz (note);
        vel = velocity;
        t = 0; env = 0; released = false; relLevel = 0;
        for (auto& p : ph) p = 0;
        ph[1] = 0.33f; ph[2] = 0.71f;
        filt.reset(); filt2.reset();
        attackDone = false;
    }
    void stopNote (float, bool allowTail) override
    {
        if (! allowTail) { clearCurrentNote(); env = 0; return; }
        released = true; relLevel = env;
    }
    void pitchWheelMoved (int) override {}
    void controllerMoved (int, int) override {}

    void renderNextBlock (juce::AudioBuffer<float>& out, int start, int num) override
    {
        if (! isVoiceActive()) return;
        const float dtSec = 1.0f / sr;
        for (int i = 0; i < num; ++i)
        {
            float s = 0;
            float a = ampEnv (dtSec);
            if (a <= 0.00005f && (released || t > 0.05f) && attackDone) { clearCurrentNote(); break; }
            switch (type)
            {
                case 0: // electric piano: sine partials + short bell "tine"
                {
                    const float e2 = std::exp (-t / 0.35f), e3 = std::exp (-t / 0.04f);
                    s = std::sin (ph[0]) + (0.25f + 0.35f * vel) * e2 * std::sin (2 * ph[0]) + 0.1f * e2 * std::sin (3 * ph[0])
                        + 0.22f * vel * e3 * std::sin (ph[0] * 7.0f);
                    adv (0, freq);
                    s *= 0.8f;
                    break;
                }
                case 1: // pad: 3 detuned saws through a soft low-pass
                {
                    const float d[3] = { 1.0f, 1.0042f, 0.9958f };
                    for (int k = 0; k < 3; ++k)
                    {
                        const float dt = freq * d[k] / sr;
                        s += (2.0f * ph[k] - 1.0f) - polyBlep (ph[k], dt);
                        ph[k] += dt; if (ph[k] >= 1) ph[k] -= 1;
                    }
                    s *= 0.33f;
                    filt.set (900.0f + 900.0f * vel + 300.0f * std::sin (t * 0.8f), sr, 0.7f);
                    s = filt.lp (s) * 1.3f;
                    break;
                }
                case 2: // pluck: saw + square, filter envelope
                {
                    const float dt = freq / sr;
                    float saw = (2.0f * ph[0] - 1.0f) - polyBlep (ph[0], dt);
                    float ph2 = ph[0] + 0.5f; if (ph2 >= 1) ph2 -= 1;
                    float sq = saw - ((2.0f * ph2 - 1.0f) - polyBlep (ph2, dt));
                    ph[0] += dt; if (ph[0] >= 1) ph[0] -= 1;
                    s = 0.55f * saw + 0.3f * sq;
                    filt.set (500.0f + (3500.0f + 3000.0f * vel) * std::exp (-t / 0.12f), sr, 0.9f);
                    s = filt.lp (s);
                    break;
                }
                case 3: // bass / 808-ish: sine with a little harmonics + pitch drop + saturation
                {
                    const float f = freq * (1.0f + 0.35f * std::exp (-t / 0.012f));
                    s = std::sin (ph[0]) + 0.25f * std::sin (2 * ph[0]);
                    adv (0, f);
                    s = std::tanh (1.6f * s) * 0.9f;
                    break;
                }
                default: // lead: triangle + a bit of saw, delayed vibrato
                {
                    const float vib = 1.0f + 0.006f * std::min (1.0f, std::max (0.0f, (t - 0.25f) * 3)) * std::sin (t * 2 * 3.14159f * 5.2f);
                    const float dt = freq * vib / sr;
                    const float tri = 1.0f - 4.0f * std::abs (ph[0] - 0.5f);
                    const float saw = (2.0f * ph[0] - 1.0f) - polyBlep (ph[0], dt);
                    ph[0] += dt; if (ph[0] >= 1) ph[0] -= 1;
                    s = 0.8f * tri + 0.25f * saw;
                    filt.set (3200.0f, sr, 0.7f);
                    s = filt.lp (s);
                    break;
                }
            }
            s *= a * (0.35f + 0.65f * vel);
            for (int c = 0; c < out.getNumChannels(); ++c) out.addSample (c, start + i, s);
            t += dtSec;
        }
    }

private:
    void adv (int k, float f) { ph[k] += juce::MathConstants<float>::twoPi * f / sr; if (ph[k] > juce::MathConstants<float>::twoPi) ph[k] -= juce::MathConstants<float>::twoPi; }

    float ampEnv (float dt)
    {
        // attack, decay/sustain, release (exponential)
        float att = 0.003f, decTau = 1.6f, sus = 0.0f, rel = 0.25f;
        switch (type)
        {
            case 0: att = 0.002f; decTau = 1.8f; sus = 0.18f; rel = 0.25f; break;
            case 1: att = 0.28f;  decTau = 3.0f; sus = 0.75f; rel = 0.7f;  break;
            case 2: att = 0.002f; decTau = 0.45f; sus = 0.0f; rel = 0.12f; break;
            case 3: att = 0.003f; decTau = 1.4f; sus = 0.35f; rel = 0.07f; break;
            default: att = 0.01f; decTau = 2.0f; sus = 0.7f;  rel = 0.12f; break;
        }
        if (released)
        {
            relLevel *= std::exp (-dt / (rel * 0.35f));
            env = relLevel;
            attackDone = true;
            return env;
        }
        if (! attackDone)
        {
            env += dt / att;
            if (env >= 1.0f) { env = 1.0f; attackDone = true; decayT = 0; }
            return env;
        }
        decayT += dt;
        env = sus + (1.0f - sus) * std::exp (-decayT / decTau);
        return env;
    }

    std::atomic<int>* typeSrc = nullptr;
    int fixed = -1, type = 0;
    float sr = 44100, freq = 440, vel = 1, t = 0, env = 0, relLevel = 0, decayT = 0;
    bool released = false, attackDone = false;
    float ph[3] {};
    Svf filt, filt2;
};
} // namespace gc
