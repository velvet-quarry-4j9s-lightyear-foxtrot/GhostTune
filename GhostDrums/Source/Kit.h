#pragma once
// GhostDrums preview kit: every drum is synthesized (no samples), in three flavours.
#include <juce_audio_basics/juce_audio_basics.h>
#include "Pattern.h"
#include <cmath>

namespace gd
{
inline const juce::StringArray& kitNames() { static const juce::StringArray k { "Hard (trap)", "Classic 808", "Dusty (lo-fi)" }; return k; }

struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void set (int type, float f, float q, float sr) // 0 LP, 1 HP, 2 BP
    {
        const float w = 2 * juce::MathConstants<float>::pi * juce::jlimit (20.0f, sr * 0.45f, f) / sr, cw = std::cos (w), al = std::sin (w) / (2 * q);
        float B0, B1, B2;
        if (type == 0)      { B0 = (1 - cw) / 2; B1 = 1 - cw; B2 = B0; }
        else if (type == 1) { B0 = (1 + cw) / 2; B1 = -(1 + cw); B2 = B0; }
        else                { B0 = al; B1 = 0; B2 = -al; }
        const float A0 = 1 + al;
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = -2 * cw / A0; a2 = (1 - al) / A0;
    }
    float p (float x) { const float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
    void reset() { z1 = z2 = 0; }
};

class Kit
{
public:
    void prepare (double sampleRate)
    {
        sr = (float) sampleRate;
        for (auto& v : voices) v.active = false;
        b808.active = false;
        dusty.set (0, 6500, 0.7f, sr); dustyR.set (0, 6500, 0.7f, sr);
    }
    int kit = 0;
    float decay808 = 0.5f; // 0..1
    std::array<float, kLanes> level { 1, 1, 1, 1, 1, 1, 1, 1 };

    void trigger (int lane, float vel, int pitch, bool glide)
    {
        if (lane == Bass808) { trigger808 (vel, pitch, glide); return; }
        if (lane == Hat) for (auto& v : voices) if (v.active && v.lane == OpenHat) v.choke = true; // closed hat chokes open hat
        Voice* v = nullptr;
        for (auto& x : voices) if (! x.active) { v = &x; break; }
        if (v == nullptr) { v = &voices[0]; for (auto& x : voices) if (x.t > v->t) v = &x; }
        *v = Voice();
        v->active = true; v->lane = lane; v->vel = vel; v->t = 0;
        v->noise = (juce::uint32) (12345 + lane * 777 + juce::Random::getSystemRandom().nextInt (100000));
        switch (lane)
        {
            case Snare: v->f1.set (1, kit == 2 ? 1200.0f : 1800.0f, 0.7f, sr); v->f2.set (2, 4200.0f, 0.8f, sr); break;
            case Clap:  v->f1.set (2, kit == 1 ? 1100.0f : 1400.0f, 1.6f, sr); v->f2.set (1, 600.0f, 0.7f, sr); break;
            case Hat: case OpenHat: v->f1.set (1, kit == 2 ? 6000.0f : 7500.0f, 0.8f, sr); v->f2.set (2, 10000.0f, 0.9f, sr); break;
            case Perc:  v->f1.set (2, kit == 1 ? 800.0f : 1700.0f, 4.0f, sr); break;
            case Crash: v->f1.set (1, 4500.0f, 0.7f, sr); v->f2.set (2, 8000.0f, 0.6f, sr); break;
            default: break;
        }
    }
    void release808() { if (b808.active) b808.releasing = true; }

    void render (float* L, float* R, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            float s = 0;
            for (auto& v : voices) if (v.active) s += renderVoice (v) * level[(size_t) v.lane];
            if (b808.active) s += render808() * level[Bass808];
            if (kit == 2) { s = std::tanh (s * 1.3f) * 0.8f; s = dusty.p (s); }
            s = std::tanh (s * 0.9f);
            L[i] += s; R[i] += s;
        }
    }

private:
    struct Voice
    {
        bool active = false, choke = false; int lane = 0; float vel = 1, t = 0, ph[6] {}, chokeG = 1;
        juce::uint32 noise = 1; Biquad f1, f2;
    };
    struct B808 { bool active = false, releasing = false; float ph = 0, f = 50, target = 50, t = 0, env = 0, rel = 1, vel = 1; };

    float nz (juce::uint32& s) { s = s * 1664525u + 1013904223u; return (float) (s >> 8) / 8388608.0f - 1.0f; }

    float renderVoice (Voice& v)
    {
        const float dt = 1.0f / sr, t = v.t;
        float out = 0;
        auto osc = [&] (int k, float f) { v.ph[k] += f * dt; if (v.ph[k] >= 1) v.ph[k] -= 1; return v.ph[k]; };
        switch (v.lane)
        {
            case Kick:
            {
                const float f0 = kit == 1 ? 48.0f : 52.0f, fs = kit == 0 ? 320.0f : 210.0f;
                const float f = f0 + (fs - f0) * std::exp (-t / (kit == 0 ? 0.028f : 0.04f));
                const float env = std::exp (-t / (kit == 1 ? 0.45f : 0.26f));
                out = std::sin (2 * juce::MathConstants<float>::pi * osc (0, f)) * env;
                out += nz (v.noise) * std::exp (-t / 0.0025f) * (kit == 0 ? 0.6f : 0.3f); // click
                out = std::tanh (out * (kit == 0 ? 2.2f : 1.3f)) * 0.95f;
                if (t > 1.5f) v.active = false;
                break;
            }
            case Snare:
            {
                const float tone = (std::sin (2 * juce::MathConstants<float>::pi * osc (0, 185)) + 0.6f * std::sin (2 * juce::MathConstants<float>::pi * osc (1, 330))) * std::exp (-t / 0.07f);
                const float nzv = v.f2.p (v.f1.p (nz (v.noise))) * std::exp (-t / (kit == 2 ? 0.12f : 0.17f));
                out = 0.45f * tone + 1.5f * nzv;
                out = std::tanh (out * 1.4f) * 0.8f;
                if (t > 0.8f) v.active = false;
                break;
            }
            case Clap:
            {
                float env = 0;
                for (float o : { 0.0f, 0.011f, 0.022f }) if (t >= o) env = std::max (env, std::exp (-(t - o) / 0.006f));
                if (t >= 0.031f) env = std::max (env, std::exp (-(t - 0.031f) / (kit == 1 ? 0.2f : 0.14f)));
                out = v.f2.p (v.f1.p (nz (v.noise))) * env * 3.0f;
                out = std::tanh (out) * 0.85f;
                if (t > 0.9f) v.active = false;
                break;
            }
            case Hat: case OpenHat:
            {
                static const float fr[6] = { 205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f };
                float m = 0;
                for (int k = 0; k < 6; ++k) m += osc (k, fr[k] * (kit == 0 ? 1.6f : 1.0f)) < 0.5f ? 1.0f : -1.0f;
                m = m * 0.16f + nz (v.noise) * (kit == 2 ? 0.5f : 0.25f);
                const float dec = v.lane == Hat ? (kit == 1 ? 0.05f : 0.038f) : 0.32f;
                if (v.choke) { v.chokeG *= 0.995f; }
                out = v.f2.p (v.f1.p (m)) * std::exp (-t / dec) * v.chokeG * 1.4f;
                if (t > (v.lane == Hat ? 0.4f : 1.6f) || v.chokeG < 0.001f) v.active = false;
                break;
            }
            case Perc:
            {
                if (kit == 1) // cowbell
                {
                    const float sq = (osc (0, 540) < 0.5f ? 1.0f : -1.0f) + (osc (1, 800) < 0.5f ? 1.0f : -1.0f);
                    out = v.f1.p (sq * 0.5f) * std::exp (-t / 0.09f) * 2.0f;
                }
                else if (kit == 2) // rim click
                    out = (std::sin (2 * juce::MathConstants<float>::pi * osc (0, 1700)) * 0.6f + v.f1.p (nz (v.noise)) * 2.0f) * std::exp (-t / 0.018f);
                else // bell perc (simple FM)
                {
                    const float mod = std::sin (2 * juce::MathConstants<float>::pi * osc (1, 1320)) * 2.5f * std::exp (-t / 0.1f);
                    out = std::sin (2 * juce::MathConstants<float>::pi * osc (0, 880) + mod) * std::exp (-t / 0.22f) * 0.6f;
                }
                if (t > 1.0f) v.active = false;
                break;
            }
            case Crash:
            {
                float m = 0;
                static const float fr[4] = { 331.0f, 456.0f, 597.0f, 803.0f };
                for (int k = 0; k < 4; ++k) m += osc (k, fr[k] * 2.3f) < 0.5f ? 1.0f : -1.0f;
                out = v.f2.p (v.f1.p (m * 0.12f + nz (v.noise) * 0.5f)) * std::exp (-t / 1.1f) * 1.2f;
                if (t > 3.0f) v.active = false;
                break;
            }
            default: v.active = false; break;
        }
        v.t += dt;
        return out * v.vel * 0.55f;
    }

    void trigger808 (float vel, int pitch, bool glide)
    {
        // preview pitch: same note name, in the low 808 register (E1..D#2)
        int p = pitch % 12; while (p < 28) p += 12;
        const float f = 440.0f * std::pow (2.0f, (p - 69) / 12.0f);
        if (glide && b808.active && ! b808.releasing) { b808.target = f; b808.vel = std::max (b808.vel, vel); return; }
        b808 = B808();
        b808.active = true; b808.f = b808.target = f; b808.vel = vel; b808.ph = 0;
    }

    float render808()
    {
        auto& b = b808;
        const float dt = 1.0f / sr;
        b.f += (b.target - b.f) * (1.0f - std::exp (-dt / 0.06f)); // glide
        const float pitchEnv = 1.0f + 0.9f * std::exp (-b.t / 0.012f);
        b.ph += b.f * pitchEnv * dt; if (b.ph >= 1) b.ph -= 1;
        const float att = std::min (1.0f, b.t / 0.002f);
        const float dec = 0.4f + decay808 * 2.2f;
        float env = att * std::exp (-b.t / dec);
        if (b.releasing) { b.rel *= std::exp (-dt / 0.03f); env *= b.rel; }
        float s = std::sin (2 * juce::MathConstants<float>::pi * b.ph) + 0.2f * std::sin (4 * juce::MathConstants<float>::pi * b.ph);
        const float drive = kit == 0 ? 2.6f : (kit == 1 ? 1.3f : 1.8f);
        s = std::tanh (s * drive) * env * b.vel * 0.75f;
        b.t += dt;
        if (env < 0.0003f && b.t > 0.05f) b.active = false;
        return s;
    }

    float sr = 44100;
    std::array<Voice, 32> voices;
    B808 b808;
    Biquad dusty, dustyR;
};
} // namespace gd
