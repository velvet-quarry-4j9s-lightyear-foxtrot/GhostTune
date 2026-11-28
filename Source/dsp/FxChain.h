#pragma once
#include <juce_dsp/juce_dsp.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <cmath>
#include <random>

namespace ghost
{
/** Every effect setting, read from the parameters once per block. */
struct FxSettings
{
    // doubler
    bool dblOn = false; float dblMix = 0.3f, dblDetune = 0.3f, dblWidth = 1.0f;
    // tone EQ + de-esser
    bool eqOn = false; float eqHp = 20.0f, eqMud = 0.0f, eqPresence = 0.0f, eqAir = 0.0f, eqLp = 20000.0f;
    float deess = 0.0f;
    // compressor
    bool compOn = false; float compThresh = -18.0f, compRatio = 3.0f, compAttack = 10.0f, compRelease = 100.0f, compMakeup = 0.0f;
    // saturation
    bool satOn = false; int satType = 0; float satDrive = 6.0f, satMix = 0.5f;
    // lo-fi
    bool lofiOn = false; float lofiBits = 16.0f, lofiDown = 1.0f, lofiCrackle = 0.0f, lofiMix = 1.0f;
    // filter
    bool filtOn = false; int filtType = 0; float filtCutoff = 1000.0f, filtReso = 0.7f, filtMix = 1.0f;
    // glitch
    bool glitchOn = false; int glitchMode = 0, glitchRate = 2; float glitchChance = 0.2f, glitchMix = 1.0f;
    // delay
    bool delayOn = false; int delayTime = 4; float delayFeedback = 0.3f, delayTone = 5000.0f, delayMix = 0.2f; bool delayPing = false;
    // reverb
    bool revOn = false; float revSize = 0.6f, revDamp = 0.5f, revPredelay = 20.0f, revTone = 8000.0f, revWidth = 1.0f, revMix = 0.2f;
    // master width
    float width = 1.0f;
};

/** Note lengths in quarter notes for delay / glitch sync. */
inline double delayQuarters (int idx)
{
    static const double q[] = { 0.125, 0.25, 1.0 / 3.0, 0.5, 0.75, 2.0 / 3.0, 1.0, 1.5, 2.0, 4.0 };
    return q[juce::jlimit (0, 9, idx)];
}
inline double glitchQuarters (int idx)
{
    static const double q[] = { 1.0, 0.5, 0.25, 0.125 };
    return q[juce::jlimit (0, 3, idx)];
}

class FxChain
{
public:
    void prepare (double sampleRate, int maxBlock)
    {
        sr = sampleRate;
        juce::dsp::ProcessSpec spec { sr, (juce::uint32) juce::jmax (1, maxBlock), 2 };
        comp.prepare (spec);
        for (auto& ch : eq) for (auto& f : ch) f.reset();
        for (auto& f : svf) { f.prepare ({ sr, (juce::uint32) juce::jmax (1, maxBlock), 1 }); f.reset(); }
        reverb.setSampleRate (sr);

        dblBuf.assign ((size_t) (sr * 0.06) + 4, 0.0f);
        const int dl = (int) (sr * 4.2);
        for (auto& b : delayBuf) b.assign ((size_t) dl, 0.0f);
        for (auto& b : glitchBuf) b.assign ((size_t) (sr * 4.5), 0.0f);
        for (auto& b : preBuf) b.assign ((size_t) (sr * 0.3) + 4, 0.0f);
        revL.assign ((size_t) maxBlock + 16, 0.0f);
        revR.assign ((size_t) maxBlock + 16, 0.0f);
        cache = {};
        cacheValid = false;
        reset();
    }

    void reset()
    {
        comp.reset();
        reverb.reset();
        for (auto& ch : eq) for (auto& f : ch) f.reset();
        for (auto& ch : telFilt) for (auto& f : ch) f.reset();
        for (auto& f : deessHp) f.reset();
        for (auto& f : revFilt) for (auto& g : f) g.reset();
        for (auto& f : svf) f.reset();
        std::fill (dblBuf.begin(), dblBuf.end(), 0.0f);
        for (auto& b : delayBuf) std::fill (b.begin(), b.end(), 0.0f);
        for (auto& b : glitchBuf) std::fill (b.begin(), b.end(), 0.0f);
        for (auto& b : preBuf) std::fill (b.begin(), b.end(), 0.0f);
        dblW = delayW = glitchW = preW = 0;
        deEnv = 0; satEnvIn = satEnvOut = 1e-4f; dcX = { 0, 0 }; dcY = { 0, 0 };
        holdCount = 0; held = { 0, 0 }; crackleEnv = 0;
        fbLp = { 0, 0 }; fbHp = { 0, 0 }; fbHpX = { 0, 0 };
        delaySmooth = -1.0; lfo1 = 0; lfo2 = 0.25;
        glitchLastStep = -1; glitchActive = false; glitchPos = 0; glitchStart = 0; freeRun = 0;
    }

    void process (juce::AudioBuffer<float>& buf, const FxSettings& s, double bpm, bool playing, double ppqStart)
    {
        const int n = buf.getNumSamples();
        float* L = buf.getWritePointer (0);
        float* R = buf.getWritePointer (1);
        bpm = juce::jlimit (30.0, 300.0, bpm > 0 ? bpm : 120.0);
        updateFilters (s);

        if (s.dblOn) doubler (L, R, n, s);
        if (s.eqOn) eqStage (L, R, n, s);
        if (s.deess > 0.001f) deEss (L, R, n, s);
        if (s.compOn)
        {
            comp.setThreshold (s.compThresh);
            comp.setRatio (s.compRatio);
            comp.setAttack (s.compAttack);
            comp.setRelease (s.compRelease);
            juce::dsp::AudioBlock<float> block (buf);
            auto sub = block.getSubsetChannelBlock (0, 2);
            comp.process (juce::dsp::ProcessContextReplacing<float> (sub));
            const float mk = juce::Decibels::decibelsToGain (s.compMakeup);
            for (int i = 0; i < n; ++i) { L[i] *= mk; R[i] *= mk; }
        }
        if (s.satOn) saturate (L, R, n, s);
        if (s.lofiOn) lofi (L, R, n, s);
        if (s.filtOn) filter (L, R, n, s);
        if (s.glitchOn) glitch (L, R, n, s, bpm, playing, ppqStart);
        if (s.delayOn) delay (L, R, n, s, bpm);
        if (s.revOn) reverbStage (L, R, n, s);
        if (std::abs (s.width - 1.0f) > 0.001f)
            for (int i = 0; i < n; ++i)
            {
                const float m = (L[i] + R[i]) * 0.5f, sd = (L[i] - R[i]) * 0.5f * s.width;
                L[i] = m + sd; R[i] = m - sd;
            }
    }

private:
    using IIR = juce::dsp::IIR::Filter<float>;
    using Coefs = juce::dsp::IIR::Coefficients<float>;

    // ------------------------------------------------------------ helpers
    static inline float onePole (float& state, float x, float c) { state += c * (x - state); return state; }
    float coefFor (float hz) const { return 1.0f - std::exp (-juce::MathConstants<float>::twoPi * hz / (float) sr); }

    void updateFilters (const FxSettings& s)
    {
        const float nyq = (float) sr * 0.45f;
        if (! cacheValid || s.eqHp != cache.eqHp || s.eqMud != cache.eqMud || s.eqPresence != cache.eqPresence
            || s.eqAir != cache.eqAir || s.eqLp != cache.eqLp)
        {
            auto hp = Coefs::makeHighPass (sr, juce::jlimit (10.0f, nyq, s.eqHp), 0.707f);
            auto mud = Coefs::makePeakFilter (sr, 300.0f, 1.2f, juce::Decibels::decibelsToGain (s.eqMud));
            auto pres = Coefs::makePeakFilter (sr, 3500.0f, 0.9f, juce::Decibels::decibelsToGain (s.eqPresence));
            auto air = Coefs::makeHighShelf (sr, juce::jmin (10000.0f, nyq * 0.8f), 0.7f, juce::Decibels::decibelsToGain (s.eqAir));
            auto lp = Coefs::makeLowPass (sr, juce::jlimit (200.0f, nyq, s.eqLp), 0.707f);
            for (auto& ch : eq)
            {
                *ch[0].coefficients = *hp; *ch[1].coefficients = *mud; *ch[2].coefficients = *pres;
                *ch[3].coefficients = *air; *ch[4].coefficients = *lp;
            }
        }
        if (! cacheValid)
        {
            auto dh = Coefs::makeHighPass (sr, juce::jmin (6000.0f, nyq * 0.7f), 0.707f);
            for (auto& f : deessHp) *f.coefficients = *dh;
            auto th = Coefs::makeHighPass (sr, 400.0f, 0.707f);
            auto tl = Coefs::makeLowPass (sr, juce::jmin (3000.0f, nyq), 0.707f);
            for (auto& ch : telFilt) { *ch[0].coefficients = *th; *ch[1].coefficients = *tl; }
        }
        if (! cacheValid || s.revTone != cache.revTone)
        {
            auto rh = Coefs::makeHighPass (sr, 200.0f, 0.707f);
            auto rl = Coefs::makeLowPass (sr, juce::jlimit (500.0f, nyq, s.revTone), 0.707f);
            for (auto& f : revFilt) { *f[0].coefficients = *rh; *f[1].coefficients = *rl; }
        }
        if (! cacheValid)
        {
            for (auto& ch : eq) for (auto& f : ch) f.reset();
            for (auto& f : deessHp) f.reset();
            for (auto& ch : telFilt) for (auto& f : ch) f.reset();
            for (auto& f : revFilt) for (auto& g : f) g.reset();
        }
        cache = s;
        cacheValid = true;
    }

    // ------------------------------------------------------------ doubler
    void doubler (float* L, float* R, int n, const FxSettings& s)
    {
        const int size = (int) dblBuf.size();
        const float base1 = (float) sr * 0.014f, base2 = (float) sr * 0.021f;
        const float depth = (float) sr * 0.0035f * s.dblDetune;
        const float inc1 = 0.33f / (float) sr, inc2 = 0.47f / (float) sr;
        const float wl = 0.5f + 0.5f * s.dblWidth, wr = 0.5f - 0.5f * s.dblWidth;
        for (int i = 0; i < n; ++i)
        {
            const float m = (L[i] + R[i]) * 0.5f;
            dblBuf[(size_t) dblW] = m;
            auto tap = [&] (float d) {
                float rp = (float) dblW - d;
                while (rp < 0) rp += (float) size;
                const int i0 = (int) rp; const float a = rp - (float) i0;
                return dblBuf[(size_t) i0] * (1 - a) + dblBuf[(size_t) ((i0 + 1) % size)] * a;
            };
            const float v1 = tap (base1 + depth * (0.5f + 0.5f * std::sin (juce::MathConstants<float>::twoPi * lfo1)));
            const float v2 = tap (base2 + depth * (0.5f + 0.5f * std::sin (juce::MathConstants<float>::twoPi * lfo2)));
            lfo1 += inc1; if (lfo1 >= 1) lfo1 -= 1;
            lfo2 += inc2; if (lfo2 >= 1) lfo2 -= 1;
            dblW = (dblW + 1) % size;
            L[i] += s.dblMix * (v1 * wl + v2 * wr);
            R[i] += s.dblMix * (v1 * wr + v2 * wl);
        }
    }

    // ------------------------------------------------------------- EQ
    void eqStage (float* L, float* R, int n, const FxSettings& s)
    {
        const bool useLp = s.eqLp < 19500.0f, useHp = s.eqHp > 21.0f;
        float* ch[2] = { L, R };
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
            {
                float x = ch[c][i];
                if (useHp) x = eq[(size_t) c][0].processSample (x);
                if (s.eqMud != 0.0f) x = eq[(size_t) c][1].processSample (x);
                if (s.eqPresence != 0.0f) x = eq[(size_t) c][2].processSample (x);
                if (s.eqAir != 0.0f) x = eq[(size_t) c][3].processSample (x);
                if (useLp) x = eq[(size_t) c][4].processSample (x);
                ch[c][i] = x;
            }
    }

    // -------------------------------------------------------- de-esser
    void deEss (float* L, float* R, int n, const FxSettings& s)
    {
        const float thr = juce::Decibels::decibelsToGain (-14.0f - 26.0f * s.deess);
        const float a1 = 1.0f - std::exp (-1.0f / (0.001f * (float) sr));   // 1 ms attack
        const float rel = 1.0f - std::exp (-1.0f / (0.060f * (float) sr));  // 60 ms release
        for (int i = 0; i < n; ++i)
        {
            const float hl = deessHp[0].processSample (L[i]);
            const float hr = deessHp[1].processSample (R[i]);
            const float e = std::max (std::abs (hl), std::abs (hr));
            deEnv += (e > deEnv ? a1 : rel) * (e - deEnv);
            float g = 1.0f;
            if (deEnv > thr)
            {
                const float overDb = juce::Decibels::gainToDecibels (deEnv / thr);
                g = juce::Decibels::decibelsToGain (-juce::jmin (12.0f, overDb * 0.75f));
            }
            L[i] -= hl * (1.0f - g);
            R[i] -= hr * (1.0f - g);
        }
    }

    // ------------------------------------------------------ saturation
    static inline float shape (int type, float v)
    {
        switch (type)
        {
            case 0:  return std::tanh (v);                                                      // tape
            case 1:  return v >= 0 ? std::tanh (v) : std::tanh (1.6f * v) / 1.6f + 0.05f * v;  // tube (asymmetric)
            case 2:  return (v >= 0 ? 1.0f : -1.0f) * (1.0f - std::exp (-std::abs (v) * 1.5f)); // fuzz
            default: return juce::jlimit (-1.0f, 1.0f, v);                                     // hard clip
        }
    }

    void saturate (float* L, float* R, int n, const FxSettings& s)
    {
        const float g = juce::Decibels::decibelsToGain (s.satDrive);
        const float envC = coefFor (3.0f);
        float* ch[2] = { L, R };
        for (int i = 0; i < n; ++i)
        {
            float in2 = 0, out2 = 0;
            float wet[2];
            for (int c = 0; c < 2; ++c)
            {
                const float x = ch[c][i];
                float y = shape (s.satType, x * g);
                // DC blocker (tube shape adds DC)
                const float yy = y - dcX[(size_t) c] + 0.995f * dcY[(size_t) c];
                dcX[(size_t) c] = y; dcY[(size_t) c] = yy;
                wet[c] = yy;
                in2 += x * x; out2 += yy * yy;
            }
            // automatic level matching so drive changes tone, not loudness
            satEnvIn += envC * (in2 - satEnvIn);
            satEnvOut += envC * (out2 - satEnvOut);
            const float comp = std::sqrt ((satEnvIn + 1e-9f) / (satEnvOut + 1e-9f));
            const float cg = juce::jlimit (0.05f, 4.0f, comp);
            for (int c = 0; c < 2; ++c)
                ch[c][i] = ch[c][i] * (1.0f - s.satMix) + wet[c] * cg * s.satMix;
        }
    }

    // ------------------------------------------------------------ lo-fi
    void lofi (float* L, float* R, int n, const FxSettings& s)
    {
        const float q = std::pow (2.0f, juce::jlimit (2.0f, 16.0f, s.lofiBits) - 1.0f);
        const int hold = juce::jmax (1, (int) std::lround (s.lofiDown));
        std::uniform_real_distribution<float> uni (0.0f, 1.0f);
        const float crackleProb = s.lofiCrackle * 8.0f / (float) sr;   // up to ~8 clicks / s
        for (int i = 0; i < n; ++i)
        {
            if (holdCount <= 0) { held[0] = L[i]; held[1] = R[i]; holdCount = hold; }
            --holdCount;
            float l = std::round (held[0] * q) / q, r = std::round (held[1] * q) / q;
            if (s.lofiCrackle > 0.0f)
            {
                if (uni (rng) < crackleProb) crackleEnv = (uni (rng) * 2.0f - 1.0f) * 0.25f * s.lofiCrackle;
                const float hiss = (uni (rng) - 0.5f) * 0.004f * s.lofiCrackle;
                l += crackleEnv + hiss; r += crackleEnv + hiss;
                crackleEnv *= 0.85f;
            }
            L[i] = L[i] * (1.0f - s.lofiMix) + l * s.lofiMix;
            R[i] = R[i] * (1.0f - s.lofiMix) + r * s.lofiMix;
        }
    }

    // ----------------------------------------------------------- filter
    void filter (float* L, float* R, int n, const FxSettings& s)
    {
        float* ch[2] = { L, R };
        if (s.filtType == 3) // telephone: band-limit 400 Hz - 3 kHz + a bit of grit
        {
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                {
                    float x = telFilt[(size_t) c][1].processSample (telFilt[(size_t) c][0].processSample (ch[c][i]));
                    x = std::tanh (x * 3.0f) * 0.5f;
                    ch[c][i] = ch[c][i] * (1.0f - s.filtMix) + x * s.filtMix;
                }
            return;
        }
        using T = juce::dsp::StateVariableTPTFilterType;
        const auto type = s.filtType == 0 ? T::lowpass : s.filtType == 1 ? T::highpass : T::bandpass;
        for (int c = 0; c < 2; ++c)
        {
            auto& f = svf[(size_t) c];
            f.setType (type);
            f.setCutoffFrequency (juce::jlimit (20.0f, (float) sr * 0.45f, s.filtCutoff));
            f.setResonance (juce::jlimit (0.3f, 10.0f, s.filtReso));
            for (int i = 0; i < n; ++i)
            {
                const float x = f.processSample (0, ch[c][i]);
                ch[c][i] = ch[c][i] * (1.0f - s.filtMix) + x * s.filtMix;
            }
        }
    }

    // ----------------------------------------------------------- glitch
    void glitch (float* L, float* R, int n, const FxSettings& s, double bpm, bool playing, double ppq0)
    {
        const int size = (int) glitchBuf[0].size();
        const double spq = 60.0 / bpm * sr;                       // samples per quarter
        const double stepQ = glitchQuarters (s.glitchRate);
        const double stepLen = stepQ * spq;
        const int fade = juce::jmax (1, (int) (sr * 0.003));
        std::uniform_real_distribution<float> uni (0.0f, 1.0f);
        for (int i = 0; i < n; ++i)
        {
            const double pos = playing ? (ppq0 * spq + i) : (double) freeRun++;
            const int64_t step = (int64_t) std::floor (pos / stepLen);
            if (step != glitchLastStep)
            {
                glitchLastStep = step;
                glitchActive = uni (rng) < s.glitchChance;
                glitchStart = glitchW;
                glitchPos = 0;
            }
            glitchBuf[0][(size_t) glitchW] = L[i];
            glitchBuf[1][(size_t) glitchW] = R[i];
            if (glitchActive)
            {
                float gl, gr;
                if (s.glitchMode == 0) // stutter: repeat the first quarter of the step
                {
                    const int slice = juce::jmax (fade * 4, (int) (stepLen / 4));
                    const int p = glitchPos % slice;
                    const int rd = (glitchStart + p) % size;
                    const float env = juce::jmin (1.0f, (float) p / (float) fade, (float) (slice - p) / (float) fade);
                    gl = glitchBuf[0][(size_t) rd] * env; gr = glitchBuf[1][(size_t) rd] * env;
                }
                else if (s.glitchMode == 1) // gate / chop: on for the first half of each step
                {
                    const int half = (int) (stepLen * 0.5);
                    const int p = glitchPos;
                    const float env = p < half ? juce::jmin (1.0f, (float) p / (float) fade, (float) (half - p) / (float) fade) : 0.0f;
                    gl = L[i] * env; gr = R[i] * env;
                }
                else // tape stop-ish reverse: play the step backwards
                {
                    const int len = (int) stepLen;
                    const int p = juce::jmin (glitchPos, len - 1);
                    const int rd = ((glitchStart - p) % size + size) % size;
                    const float env = juce::jmin (1.0f, (float) p / (float) fade, (float) (len - p) / (float) fade);
                    gl = glitchBuf[0][(size_t) rd] * env; gr = glitchBuf[1][(size_t) rd] * env;
                }
                L[i] = L[i] * (1.0f - s.glitchMix) + gl * s.glitchMix;
                R[i] = R[i] * (1.0f - s.glitchMix) + gr * s.glitchMix;
            }
            ++glitchPos;
            glitchW = (glitchW + 1) % size;
        }
    }

    // ------------------------------------------------------------ delay
    void delay (float* L, float* R, int n, const FxSettings& s, double bpm)
    {
        const int size = (int) delayBuf[0].size();
        const double target = juce::jlimit (1.0, (double) size - 4, delayQuarters (s.delayTime) * 60.0 / bpm * sr);
        if (delaySmooth < 0) delaySmooth = target;
        const float lpC = coefFor (juce::jlimit (300.0f, 18000.0f, s.delayTone));
        const float hpC = coefFor (150.0f);
        const float fb = juce::jlimit (0.0f, 0.95f, s.delayFeedback);
        for (int i = 0; i < n; ++i)
        {
            delaySmooth += (target - delaySmooth) * 0.0005;
            double rp = (double) delayW - delaySmooth;
            while (rp < 0) rp += size;
            const int i0 = (int) rp; const float a = (float) (rp - i0);
            const int i1 = (i0 + 1) % size;
            float dl = delayBuf[0][(size_t) i0] * (1 - a) + delayBuf[0][(size_t) i1] * a;
            float dr = delayBuf[1][(size_t) i0] * (1 - a) + delayBuf[1][(size_t) i1] * a;
            // tone: low-pass + 150 Hz high-pass in the echo path
            dl = onePole (fbLp[0], dl, lpC); dr = onePole (fbLp[1], dr, lpC);
            const float hl = dl - onePole (fbHp[0], dl, hpC), hr = dr - onePole (fbHp[1], dr, hpC);
            dl = hl; dr = hr;
            if (s.delayPing)
            {
                delayBuf[0][(size_t) delayW] = (L[i] + R[i]) * 0.5f + fb * dr;
                delayBuf[1][(size_t) delayW] = fb * dl;
            }
            else
            {
                delayBuf[0][(size_t) delayW] = L[i] + fb * dl;
                delayBuf[1][(size_t) delayW] = R[i] + fb * dr;
            }
            delayW = (delayW + 1) % size;
            L[i] += dl * s.delayMix;
            R[i] += dr * s.delayMix;
        }
    }

    // ----------------------------------------------------------- reverb
    void reverbStage (float* L, float* R, int n, const FxSettings& s)
    {
        juce::Reverb::Parameters p;
        p.roomSize = juce::jlimit (0.0f, 1.0f, s.revSize);
        p.damping = juce::jlimit (0.0f, 1.0f, s.revDamp);
        p.wetLevel = 1.0f; p.dryLevel = 0.0f;
        p.width = juce::jlimit (0.0f, 1.0f, s.revWidth);
        p.freezeMode = 0.0f;
        reverb.setParameters (p);
        const int size = (int) preBuf[0].size();
        const int pd = juce::jlimit (0, size - 2, (int) (s.revPredelay * 0.001f * sr));
        if ((int) revL.size() < n) { revL.resize ((size_t) n); revR.resize ((size_t) n); }
        for (int i = 0; i < n; ++i)
        {
            preBuf[0][(size_t) preW] = L[i];
            preBuf[1][(size_t) preW] = R[i];
            const int rd = (preW - pd + size) % size;
            revL[(size_t) i] = preBuf[0][(size_t) rd] * 0.5f;
            revR[(size_t) i] = preBuf[1][(size_t) rd] * 0.5f;
            preW = (preW + 1) % size;
        }
        reverb.processStereo (revL.data(), revR.data(), n);
        for (int i = 0; i < n; ++i)
        {
            const float wl = revFilt[0][1].processSample (revFilt[0][0].processSample (revL[(size_t) i]));
            const float wr = revFilt[1][1].processSample (revFilt[1][0].processSample (revR[(size_t) i]));
            L[i] += wl * s.revMix;
            R[i] += wr * s.revMix;
        }
    }

    double sr = 48000.0;
    FxSettings cache; bool cacheValid = false;

    std::array<std::array<IIR, 5>, 2> eq;
    std::array<IIR, 2> deessHp;
    std::array<std::array<IIR, 2>, 2> telFilt, revFilt;
    std::array<juce::dsp::StateVariableTPTFilter<float>, 2> svf;
    juce::dsp::Compressor<float> comp;
    juce::Reverb reverb;
    std::mt19937 rng { 1234 };

    std::vector<float> dblBuf; int dblW = 0; float lfo1 = 0, lfo2 = 0.25f;
    float deEnv = 0, satEnvIn = 1e-4f, satEnvOut = 1e-4f;
    std::array<float, 2> dcX {}, dcY {};
    int holdCount = 0; std::array<float, 2> held {}; float crackleEnv = 0;
    std::array<std::vector<float>, 2> glitchBuf; int glitchW = 0, glitchPos = 0, glitchStart = 0;
    int64_t glitchLastStep = -1, freeRun = 0; bool glitchActive = false;
    std::array<std::vector<float>, 2> delayBuf; int delayW = 0; double delaySmooth = -1;
    std::array<float, 2> fbLp {}, fbHp {}, fbHpX {};
    std::array<std::vector<float>, 2> preBuf; int preW = 0;
    std::vector<float> revL, revR;
};
} // namespace ghost
