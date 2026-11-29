#pragma once
// GhostSynth FX: Hyper (multiband upward/downward squash), Distortion, Chorus, Delay, Reverb, EQ.
#include <juce_dsp/juce_dsp.h>
#include "Params.h"

namespace gs
{
struct FxP
{
    bool hyperOn = false; float hyper = 0.4f;
    bool distOn = false; int distType = 0; float distDrive = 0.3f, distMix = 1;
    bool chorusOn = false; float chorusRate = 0.6f, chorusDepth = 0.4f, chorusMix = 0.4f;
    bool delayOn = false; double delayBeats = 0.75; float delayFb = 0.35f, delayMix = 0.2f, delayTone = 6000; bool ping = true;
    bool revOn = false; float revSize = 0.6f, revDamp = 0.5f, revWidth = 1, revMix = 0.25f;
    bool eqOn = false; float eqLow = 0, eqHigh = 0;
    float master = -3;
};

class Fx
{
public:
    void prepare (double sampleRate, int block)
    {
        sr = sampleRate;
        juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) block, 2 };
        chorus.prepare (spec); chorus.setCentreDelay (8.0f); chorus.setFeedback (0.05f);
        reverb.prepare (spec);
        for (auto* f : { &lo1, &hi1, &lo2, &hi2 }) { f->prepare (spec); }
        lo1.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);  lo1.setCutoffFrequency (140.0f);
        hi1.setType (juce::dsp::LinkwitzRileyFilterType::highpass); hi1.setCutoffFrequency (140.0f);
        lo2.setType (juce::dsp::LinkwitzRileyFilterType::lowpass);  lo2.setCutoffFrequency (2500.0f);
        hi2.setType (juce::dsp::LinkwitzRileyFilterType::highpass); hi2.setCutoffFrequency (2500.0f);
        delayLen = (int) (sampleRate * 4.0) + 8;
        dl.assign ((size_t) delayLen, 0.0f); dr.assign ((size_t) delayLen, 0.0f); dpos = 0;
        bandBuf.setSize (6, block);
        for (auto& e : bandEnv) e = 0;
        dsHold[0] = dsHold[1] = 0; dsCount = 0;
        eqL.reset(); eqR.reset(); eqH.reset(); eqHR.reset();
        lastLow = lastHigh = 99;
        toneL = toneR = 0;
    }

    void process (juce::AudioBuffer<float>& buf, const FxP& p, double bpm)
    {
        const int n = buf.getNumSamples();
        auto* L = buf.getWritePointer (0);
        auto* R = buf.getWritePointer (1);

        if (p.hyperOn && p.hyper > 0.001f) hyper (buf, p.hyper);

        if (p.distOn && p.distDrive > 0.0f)
        {
            const float drive = 1.0f + p.distDrive * p.distDrive * 40.0f;
            const float comp = 1.0f / std::sqrt (drive) * (p.distType == 1 ? 1.2f : 1.0f);
            for (int i = 0; i < n; ++i)
                for (int c = 0; c < 2; ++c)
                {
                    float* s = c == 0 ? &L[i] : &R[i];
                    const float x = *s;
                    float y;
                    switch (p.distType)
                    {
                        case 0: y = std::tanh (x * drive + 0.15f) - std::tanh (0.15f); y *= comp * 1.6f; break;
                        case 1: y = juce::jlimit (-1.0f, 1.0f, x * drive) * comp * 1.3f; break;
                        case 2: y = std::sin (x * drive * 1.2f) * 0.8f; break;
                        case 3: { const float steps = std::pow (2.0f, 16.0f - 13.0f * p.distDrive); y = std::round (x * steps) / steps; break; }
                        default:
                        {
                            const int hold = 1 + (int) (p.distDrive * 30.0f);
                            if (c == 0) { if (dsCount++ % hold == 0) { dsHold[0] = L[i]; dsHold[1] = R[i]; } }
                            y = dsHold[c];
                            break;
                        }
                    }
                    *s = x + (y - x) * p.distMix;
                }
        }

        if (p.chorusOn && p.chorusMix > 0.001f)
        {
            chorus.setRate (p.chorusRate); chorus.setDepth (p.chorusDepth); chorus.setMix (p.chorusMix);
            juce::dsp::AudioBlock<float> blk (buf);
            chorus.process (juce::dsp::ProcessContextReplacing<float> (blk));
        }

        if (p.delayOn && p.delayMix > 0.001f)
        {
            const int d = juce::jlimit (1, delayLen - 2, (int) (p.delayBeats * 60.0 / std::max (30.0, bpm) * sr));
            const float a = std::exp (-2.0f * juce::MathConstants<float>::pi * p.delayTone / (float) sr);
            for (int i = 0; i < n; ++i)
            {
                int rp = dpos - d; if (rp < 0) rp += delayLen;
                float yl = dl[(size_t) rp], yr = dr[(size_t) rp];
                toneL = yl + (toneL - yl) * a; toneR = yr + (toneR - yr) * a;
                const float inL = L[i], inR = R[i];
                if (p.ping) { dl[(size_t) dpos] = (inL + inR) * 0.5f + toneR * p.delayFb; dr[(size_t) dpos] = toneL * p.delayFb; }
                else { dl[(size_t) dpos] = inL + toneL * p.delayFb; dr[(size_t) dpos] = inR + toneR * p.delayFb; }
                L[i] = inL + toneL * p.delayMix;
                R[i] = inR + toneR * p.delayMix;
                if (++dpos >= delayLen) dpos = 0;
            }
        }
        else if (p.delayOn == false && dirtyDelay) { std::fill (dl.begin(), dl.end(), 0.0f); std::fill (dr.begin(), dr.end(), 0.0f); }
        dirtyDelay = p.delayOn;

        if (p.revOn && p.revMix > 0.001f)
        {
            juce::dsp::Reverb::Parameters rp;
            rp.roomSize = 0.3f + 0.69f * p.revSize; rp.damping = p.revDamp; rp.width = p.revWidth;
            rp.wetLevel = p.revMix * 0.9f; rp.dryLevel = 1.0f - p.revMix * 0.45f;
            reverb.setParameters (rp);
            juce::dsp::AudioBlock<float> blk (buf);
            reverb.process (juce::dsp::ProcessContextReplacing<float> (blk));
        }

        if (p.eqOn)
        {
            if (std::abs (p.eqLow - lastLow) > 0.01f) { auto c = juce::dsp::IIR::Coefficients<float>::makeLowShelf (sr, 150.0, 0.7f, juce::Decibels::decibelsToGain (p.eqLow)); *eqL.coefficients = *c; *eqR.coefficients = *c; lastLow = p.eqLow; }
            if (std::abs (p.eqHigh - lastHigh) > 0.01f) { auto c = juce::dsp::IIR::Coefficients<float>::makeHighShelf (sr, 6000.0, 0.7f, juce::Decibels::decibelsToGain (p.eqHigh)); *eqH.coefficients = *c; *eqHR.coefficients = *c; lastHigh = p.eqHigh; }
            for (int i = 0; i < n; ++i) { L[i] = eqH.processSample (eqL.processSample (L[i])); R[i] = eqHR.processSample (eqR.processSample (R[i])); }
        }

        const float g = juce::Decibels::decibelsToGain (p.master);
        for (int i = 0; i < n; ++i)
        {
            // gentle safety limiter: transparent below -3 dBFS, soft above
            auto soft = [] (float x) { const float ax = std::abs (x); return ax < 0.7f ? x : std::copysign (0.7f + 0.3f * std::tanh ((ax - 0.7f) / 0.3f), x); };
            L[i] = soft (L[i] * g); R[i] = soft (R[i] * g);
        }
    }

private:
    void hyper (juce::AudioBuffer<float>& buf, float amt)
    {
        const int n = buf.getNumSamples();
        if (bandBuf.getNumSamples() < n) bandBuf.setSize (6, n, false, false, true);
        for (int c = 0; c < 2; ++c)
        {
            const float* in = buf.getReadPointer (c);
            float* low = bandBuf.getWritePointer (c), *mid = bandBuf.getWritePointer (2 + c), *high = bandBuf.getWritePointer (4 + c);
            for (int i = 0; i < n; ++i)
            {
                const float x = in[i];
                low[i] = lo1.processSample (c, x);
                const float rest = hi1.processSample (c, x);
                mid[i] = lo2.processSample (c, rest);
                high[i] = hi2.processSample (c, rest);
            }
        }
        const float att = std::exp (-1.0f / (0.003f * (float) sr)), rel = std::exp (-1.0f / (0.12f * (float) sr));
        const float targetDb[3] = { -18.0f, -20.0f, -24.0f };
        auto* L = buf.getWritePointer (0); auto* R = buf.getWritePointer (1);
        for (int i = 0; i < n; ++i)
        {
            float outL = 0, outR = 0;
            for (int b = 0; b < 3; ++b)
            {
                float& l = bandBuf.getWritePointer (b * 2)[i];
                float& r = bandBuf.getWritePointer (b * 2 + 1)[i];
                const float lvl = std::max (std::abs (l), std::abs (r));
                auto& e = bandEnv[b];
                e = lvl > e ? lvl + (e - lvl) * att : lvl + (e - lvl) * rel;
                const float db = juce::Decibels::gainToDecibels (e + 1e-9f);
                float gdb = (targetDb[b] - db) * amt * 0.65f;
                if (db < -60.0f) gdb = std::min (gdb, 0.0f); // don't pump up silence
                gdb = juce::jlimit (-24.0f, 18.0f * amt, gdb);
                const float gg = juce::Decibels::decibelsToGain (gdb) * (b == 2 ? 1.0f + amt * 0.2f : 1.0f);
                outL += l * gg; outR += r * gg;
            }
            L[i] = outL * (1.0f + amt * 0.3f);
            R[i] = outR * (1.0f + amt * 0.3f);
        }
    }

    double sr = 44100;
    juce::dsp::Chorus<float> chorus;
    juce::dsp::Reverb reverb;
    juce::dsp::LinkwitzRileyFilter<float> lo1, hi1, lo2, hi2;
    juce::AudioBuffer<float> bandBuf;
    float bandEnv[3] {};
    std::vector<float> dl, dr; int delayLen = 0, dpos = 0; bool dirtyDelay = false;
    float toneL = 0, toneR = 0;
    float dsHold[2] {}; int dsCount = 0;
    juce::dsp::IIR::Filter<float> eqL { juce::dsp::IIR::Coefficients<float>::makeAllPass (44100.0, 1000.0) },
                                  eqR { juce::dsp::IIR::Coefficients<float>::makeAllPass (44100.0, 1000.0) },
                                  eqH { juce::dsp::IIR::Coefficients<float>::makeAllPass (44100.0, 1000.0) },
                                  eqHR { juce::dsp::IIR::Coefficients<float>::makeAllPass (44100.0, 1000.0) };
    float lastLow = 99, lastHigh = 99;
};
} // namespace gs
