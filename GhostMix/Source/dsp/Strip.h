#pragma once
#include "Basics.h"
#include "Dynamics.h"
#include "Output.h"
#include "Space.h"
#include <atomic>

namespace gm
{
/** Effective settings for one block (presets + macros already folded in). */
struct StripParams
{
    float trimDb = 0, outDb = 0;
    bool mono = false;
    bool gateOn = false; float gateThr = -50, gateRange = 20;
    bool hpOn = false; float hpFreq = 30; int hpOrder = 4; bool lpOn = false; float lpFreq = 20000;
    bool eqOn = false; float lsF = 100, lsG = 0, b1F = 300, b1G = 0, b1Q = 1.4f, b2F = 3500, b2G = 0, b2Q = 1.0f, hsF = 10000, hsG = 0;
    bool dsOn = false; float dsFreq = 6500, dsAmt = 50;
    bool compOn = false; float cThr = -18, cRatio = 4, cAtt = 10, cRel = 100, cMakeup = 0, cMix = 1;
    bool trOn = false; float trAtt = 0, trSus = 0;
    bool satOn = false; int satType = 0; float satDrive = 6, satMix = 0.5f;
    bool duckOn = false; float duckAmt = 4, duckRel = 100;
    float width = 1, pan = 0; int monoBass = 0;
    bool revOn = false; int revType = 0; float revMix = 0.2f, revPre = 20, revTone = 6000;
    bool dlyOn = false; int dlyTime = 4; float dlyFb = 0.3f, dlyMix = 0.15f, dlyTone = 5000; bool dlyPing = true;
    bool mbOn = false; float mbLow = -18, mbMid = -16, mbHigh = -20;
    bool clipOn = false; float clipAmt = 1;
    bool limOn = false; float limCeil = -1, limDrive = 0, limRel = 80;
    // ASSIST fix bands: three bells set by the ASSIST tab (kept apart from the preset EQ so they can be A/B'd and undone)
    bool assistOn = true; float aF[3] { 60, 300, 3000 }, aG[3] { 0, 0, 0 }, aQ[3] { 1, 1, 1 };
};

struct Meters
{
    std::atomic<float> inPeak { -100 }, outPeak { -100 }, compGr { 0 }, limGr { 0 }, deessGr { 0 }, duckGr { 0 }, gateGr { 0 },
                       outShort { -100 }, outMomentary { -100 };
    std::atomic<bool> sidechainActive { false };
};

inline double delayQuarters (int idx)
{
    static const double q[] = { 0.125, 0.25, 1.0 / 3.0, 0.5, 0.75, 2.0 / 3.0, 1.0, 1.5, 2.0, 4.0 };
    return q[juce::jlimit (0, 9, idx)];
}

class Strip
{
public:
    void prepare (double s, int maxBlock)
    {
        sr = s;
        os = std::make_unique<juce::dsp::Oversampling<float>> (2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
        os->initProcessing ((size_t) maxBlock);
        osLatency = (int) std::lround (os->getLatencyInSamples());
        for (auto& d : osDelay) d.prepare (std::max (4, osLatency + 2));
        dry.setSize (2, maxBlock);
        gate.prepare (sr); trans.prepare (sr); deess.prepare (sr); duck.prepare (sr);
        limiter.prepare (sr);
        reverb.prepare (sr, maxBlock);
        echo.prepare (sr);
        juce::dsp::ProcessSpec spec { sr, (juce::uint32) maxBlock, 2 };
        for (auto* f : { &lr1, &lr2 }) { f->prepare (spec); f->setType (juce::dsp::LinkwitzRileyFilterType::lowpass); }
        lr1.setCutoffFrequency (150.0f); lr2.setCutoffFrequency (4000.0f);
        outMeter.prepare (sr);
        reset();
    }
    void reset()
    {
        if (os) os->reset();
        for (auto& d : osDelay) d.reset();
        hp.reset(); lp.reset(); ls.reset(); b1.reset(); b2.reset(); hs.reset(); sideHp.reset();
        for (auto& f : aEq) f.reset();
        comp.reset(); gate.reset(); trans.reset(); deess.reset(); duck.reset(); limiter.reset(); reverb.reset(); echo.reset();
        lr1.reset(); lr2.reset(); for (auto& c : mb) c.reset();
        satIn = satOut = 1e-4f; outMeter.reset();
    }
    int latency() const { return osLatency + limiter.latency(); }

    /** buf: 2 channels, n samples. sc: optional sidechain (2 pointers) or nullptr. */
    void process (juce::AudioBuffer<float>& buf, int n, const float* const* sc, const StripParams& p, double bpm, Meters& m)
    {
        float* L = buf.getWritePointer (0);
        float* R = buf.getWritePointer (1);
        updateFilters (p);

        // ---------------------------------------------------------- stage A
        const float trim = dbToGain (p.trimDb), makeup = dbToGain (p.cMakeup);
        const float dsThr = -14.0f - p.dsAmt * 0.32f;
        comp.thr = p.cThr; comp.ratio = p.cRatio; comp.setTimes (p.cAtt, p.cRel, sr);
        gate.thr = p.gateThr; gate.range = p.gateRange;
        float inPk = 0, cGr = 0, gGr = 0, dGr = 0;
        for (int i = 0; i < n; ++i)
        {
            float l = L[i], r = R[i];
            inPk = std::max (inPk, std::max (std::abs (l), std::abs (r)));
            l *= trim; r *= trim;
            if (p.mono) { const float mm = 0.5f * (l + r); l = r = mm; }
            if (p.gateOn) { const float g = gate.gain (std::max (std::abs (l), std::abs (r))); l *= g; r *= g; gGr = std::max (gGr, -gainToDb (g)); }
            if (p.hpOn) { l = hp.process (l, 0); r = hp.process (r, 1); }
            if (p.lpOn) { l = lp.process (l, 0); r = lp.process (r, 1); }
            if (p.eqOn)
            {
                if (p.lsG != 0) { l = ls.process (l, 0); r = ls.process (r, 1); }
                if (p.b1G != 0) { l = b1.process (l, 0); r = b1.process (r, 1); }
                if (p.b2G != 0) { l = b2.process (l, 0); r = b2.process (r, 1); }
                if (p.hsG != 0) { l = hs.process (l, 0); r = hs.process (r, 1); }
            }
            if (p.dsOn) { deess.process (l, r, dsThr); dGr = std::max (dGr, deess.lastGr); }
            if (p.compOn)
            {
                const float g = comp.gain (std::max (std::abs (l), std::abs (r)));
                cGr = std::max (cGr, comp.y);
                l = l * (1 - p.cMix) + l * g * makeup * p.cMix;
                r = r * (1 - p.cMix) + r * g * makeup * p.cMix;
            }
            if (p.trOn) { const float g = trans.gain (std::max (std::abs (l), std::abs (r)), p.trAtt, p.trSus); l *= g; r *= g; }
            L[i] = l; R[i] = r;
        }

        // ---------------------------------------------------------- stage B: saturation (2x oversampled)
        for (int ch = 0; ch < 2; ++ch) dry.copyFrom (ch, 0, buf, ch, 0, n);
        if (p.satOn)
        {
            juce::dsp::AudioBlock<float> block (buf.getArrayOfWritePointers(), 2, (size_t) n);
            auto up = os->processSamplesUp (block);
            const float drive = dbToGain (p.satDrive), envC = coefMs (300, sr * 2);
            float* ul = up.getChannelPointer (0); float* ur = up.getChannelPointer (1);
            for (size_t i = 0; i < up.getNumSamples(); ++i)
            {
                const float xl = ul[i], xr = ur[i];
                const float yl = shape (p.satType, xl * drive), yr = shape (p.satType, xr * drive);
                satIn = envC * satIn + (1 - envC) * (xl * xl + xr * xr);
                satOut = envC * satOut + (1 - envC) * (yl * yl + yr * yr);
                const float comp2 = juce::jlimit (0.05f, 4.0f, std::sqrt ((satIn + 1e-10f) / (satOut + 1e-10f)));
                ul[i] = yl * comp2; ur[i] = yr * comp2;
            }
            os->processSamplesDown (block);
            for (int ch = 0; ch < 2; ++ch)
            {
                float* o = buf.getWritePointer (ch); const float* d = dry.getReadPointer (ch);
                for (int i = 0; i < n; ++i) { osDelay[ch].push (d[i]); o[i] = o[i] * p.satMix + osDelay[ch].readInt (osLatency + 1) * (1 - p.satMix); }
            }
        }
        else
        {
            for (int ch = 0; ch < 2; ++ch)
            {
                float* o = buf.getWritePointer (ch);
                for (int i = 0; i < n; ++i) { osDelay[ch].push (o[i]); o[i] = osDelay[ch].readInt (osLatency + 1); }
            }
        }

        // ---------------------------------------------------------- stage C: duck, stereo
        const bool haveSc = sc != nullptr;
        duck.setRelease (p.duckRel);
        const float wl = p.width;
        const float pa = (juce::jlimit (-1.0f, 1.0f, p.pan) + 1.0f) * juce::MathConstants<float>::pi / 4.0f;
        const float pgl = std::cos (pa) * juce::MathConstants<float>::sqrt2, pgr = std::sin (pa) * juce::MathConstants<float>::sqrt2;
        float duGr = 0;
        for (int i = 0; i < n; ++i)
        {
            float l = L[i], r = R[i];
            if (p.duckOn && haveSc)
            {
                const float key = std::max (std::abs (sc[0][i]), std::abs (sc[1][i]));
                const float g = duck.gain (key, p.duckAmt);
                duGr = std::max (duGr, duck.gr);
                l *= g; r *= g;
            }
            float mid = 0.5f * (l + r), side = 0.5f * (l - r);
            if (p.monoBass > 0) side = sideHp.process (side, 0);
            side *= wl;
            l = (mid + side) * pgl; r = (mid - side) * pgr;
            L[i] = l; R[i] = r;
        }

        // ---------------------------------------------------------- stage D: space
        if (p.revOn && p.revMix > 0.001f) reverb.process (buf, n, p.revType, p.revMix, p.revPre, p.revTone);
        if (p.dlyOn && p.dlyMix > 0.001f)
        {
            const float t = (float) juce::jlimit (1.0, sr * 4.0, delayQuarters (p.dlyTime) * 60.0 / juce::jlimit (30.0, 300.0, bpm) * sr);
            const float lpC = (float) std::exp (-juce::MathConstants<double>::twoPi * p.dlyTone / sr);
            const float hpC = (float) std::exp (-juce::MathConstants<double>::twoPi * 150.0 / sr);
            for (int i = 0; i < n; ++i) echo.process (L[i], R[i], t, p.dlyFb, p.dlyMix, p.dlyPing, lpC, hpC);
        }

        // ---------------------------------------------------------- stage E: output, multiband, clip, limit
        const float outG = dbToGain (p.outDb), clipG = dbToGain (p.clipAmt), drive = dbToGain (p.limDrive), ceil = dbToGain (p.limCeil);
        for (int k = 0; k < 3; ++k) { mb[(size_t) k].ratio = k == 0 ? 3.0f : 2.0f; }
        mb[0].thr = p.mbLow; mb[1].thr = p.mbMid; mb[2].thr = p.mbHigh;
        mb[0].setTimes (30, 150, sr); mb[1].setTimes (20, 120, sr); mb[2].setTimes (5, 80, sr);
        limiter.setRelease (p.limRel);
        float outPk = 0, lGr = 0;
        const bool anyAssist = p.assistOn && (p.aG[0] != 0 || p.aG[1] != 0 || p.aG[2] != 0);
        for (int i = 0; i < n; ++i)
        {
            float l = L[i] * outG, r = R[i] * outG;
            if (anyAssist)
                for (int k = 0; k < 3; ++k)
                    if (p.aG[k] != 0) { l = aEq[k].process (l, 0); r = aEq[k].process (r, 1); }
            if (p.mbOn)
            {
                float l0, l1, r0, r1, lm, lh, rm, rh;
                lr1.processSample (0, l, l0, l1); lr1.processSample (1, r, r0, r1);
                lr2.processSample (0, l1, lm, lh); lr2.processSample (1, r1, rm, rh);
                const float g0 = mb[0].gain (std::max (std::abs (l0), std::abs (r0)));
                const float g1 = mb[1].gain (std::max (std::abs (lm), std::abs (rm)));
                const float g2 = mb[2].gain (std::max (std::abs (lh), std::abs (rh)));
                l = l0 * g0 + lm * g1 + lh * g2; r = r0 * g0 + rm * g1 + rh * g2;
            }
            if (p.clipOn) { l = std::tanh (l * clipG) / clipG; r = std::tanh (r * clipG) / clipG; }
            if (p.limOn) { l *= drive; r *= drive; }
            limiter.process (l, r, ceil, p.limOn);
            lGr = std::max (lGr, limiter.lastGr);
            L[i] = l; R[i] = r;
            outPk = std::max (outPk, std::max (std::abs (l), std::abs (r)));
            outMeter.push (l, r);
        }

        // meters (displayed with fall-back in the editor)
        m.inPeak.store (gainToDb (inPk)); m.outPeak.store (gainToDb (outPk));
        m.compGr.store (p.compOn ? cGr : 0.0f); m.limGr.store (p.limOn ? lGr : 0.0f);
        m.deessGr.store (dGr); m.duckGr.store (duGr); m.gateGr.store (gGr);
        m.outShort.store ((float) outMeter.shortTerm()); m.outMomentary.store ((float) outMeter.momentary());
        m.sidechainActive.store (haveSc);
    }

    /** For the EQ display: total magnitude (dB) of filters + EQ at f. */
    float responseDb (const StripParams& p, float f) const
    {
        double mag = 1;
        if (p.hpOn) mag *= hp.magnitude (f, sr);
        if (p.lpOn) mag *= lp.magnitude (f, sr);
        if (p.eqOn)
        {
            if (p.lsG != 0) mag *= ls.magnitude (f, sr);
            if (p.b1G != 0) mag *= b1.magnitude (f, sr);
            if (p.b2G != 0) mag *= b2.magnitude (f, sr);
            if (p.hsG != 0) mag *= hs.magnitude (f, sr);
        }
        if (p.assistOn) for (int k = 0; k < 3; ++k) if (p.aG[k] != 0) mag *= aEq[k].magnitude (f, sr);
        return (float) (20.0 * std::log10 (std::max (mag, 1e-6)));
    }
    double sampleRate() const { return sr; }

private:
    static inline float shape (int type, float v)
    {
        switch (type)
        {
            case 0:  return std::tanh (v);
            case 1:  return v >= 0 ? std::tanh (v) : std::tanh (1.6f * v) / 1.6f + 0.04f * v;
            case 2:  return (v >= 0 ? 1.0f : -1.0f) * (1.0f - std::exp (-std::abs (v) * 1.5f));
            default: return juce::jlimit (-1.0f, 1.0f, v);
        }
    }
    void updateFilters (const StripParams& p)
    {
        hp.set (true, sr, p.hpFreq, p.hpOrder);
        lp.set (false, sr, std::min ((double) p.lpFreq, sr * 0.45), 2);
        ls.set (Biquad::Type::lowShelf, sr, p.lsF, 0.7, p.lsG);
        b1.set (Biquad::Type::bell, sr, p.b1F, p.b1Q, p.b1G);
        b2.set (Biquad::Type::bell, sr, p.b2F, p.b2Q, p.b2G);
        hs.set (Biquad::Type::highShelf, sr, std::min ((double) p.hsF, sr * 0.45), 0.7, p.hsG);
        if (p.monoBass > 0) sideHp.set (Biquad::Type::highpass, sr, p.monoBass, 0.707, 0);
        for (int k = 0; k < 3; ++k) aEq[k].set (Biquad::Type::bell, sr, std::min ((double) p.aF[k], sr * 0.45), p.aQ[k], p.aG[k]);
        if (p.dsOn && p.dsFreq != lastDs) { deess.setFreq (p.dsFreq); lastDs = p.dsFreq; }
    }

    double sr = 48000;
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    int osLatency = 0;
    Delay osDelay[2];
    juce::AudioBuffer<float> dry;
    ButterFilter hp, lp;
    Biquad ls, b1, b2, hs, sideHp, aEq[3];
    Compressor comp;
    Gate gate; Transient trans; DeEsser deess; Ducker duck;
    float lastDs = -1, satIn = 1e-4f, satOut = 1e-4f;
    Reverb reverb; EchoDelay echo;
    juce::dsp::LinkwitzRileyFilter<float> lr1, lr2;
    std::array<Compressor, 3> mb;
    Limiter limiter;
    Loudness outMeter;
};
} // namespace gm
