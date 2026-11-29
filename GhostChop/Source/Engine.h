#pragma once
// GhostChop playback: slice voices (pitch, reverse, fades, loop, turntable brake / spin-up, tone), performance
// moves (tape stop, spin back, scratch, stutter) and the FX rack.
#include "Stretch.h"
#include <array>
#include <memory>

namespace gch
{
constexpr int kMaxSlices = 64, kVoices = 16;

struct SliceSet
{
    float pitch = 0, fine = 0, gainDb = 0, pan = 0;
    float attackMs = 1, releaseMs = 10;   // fade in / fade out
    float brakeMs = 0, spinMs = 0;        // turntable stop at the end / spin-up at the start
    float tone = 1;                       // 1 = open, 0 = dark
    bool reverse = false, loop = false, mute = false;
    bool operator== (const SliceSet& o) const
    {
        return pitch == o.pitch && fine == o.fine && gainDb == o.gainDb && pan == o.pan && attackMs == o.attackMs && releaseMs == o.releaseMs
            && brakeMs == o.brakeMs && spinMs == o.spinMs && tone == o.tone && reverse == o.reverse && loop == o.loop && mute == o.mute;
    }
};

/** Immutable snapshot the audio thread plays from (audio shared between versions). */
struct PlayData
{
    std::shared_ptr<const Buf> audio;
    double sr = 44100;
    std::vector<int> bounds;          // slice i = [bounds[i], bounds[i+1])
    std::array<SliceSet, kMaxSlices> slices {};
    int numSlices() const { return std::max (0, (int) bounds.size() - 1); }
};

struct PerfSettings
{
    bool mono = true, gate = false;
    float velSens = 0.5f;
    bool tapeStop = false, spinBack = false, stutter = false;
    double stutterBeats = 0.25;
    float brakeTime = 0.8f, spinupTime = 0.35f;
    bool scratch = false; float scratchSpeed = 0;
    double bpm = 120;
};

struct FxSettings
{
    int fltType = 0; float cutoff = 20000, res = 0.1f;     // 0 off, 1 LP, 2 HP, 3 BP
    float bits = 16, down = 0, lofiMix = 1;
    float tape = 0;
    float crackle = 0, wow = 0, hiss = 0;
    float delayMix = 0, delayFb = 0.35f; double delayBeats = 0.75; bool ping = true;
    float revMix = 0, revSize = 0.6f, revDamp = 0.5f;
    float width = 1, eqLow = 0, eqHigh = 0, gainDb = 0;
};

class Fx
{
public:
    void prepare (double sampleRate, int block)
    {
        sr = sampleRate;
        juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) std::max (1, block), 2 };
        reverb.prepare (spec);
        dlen = (int) (sampleRate * 4) + 8; dl.assign ((size_t) dlen, 0); dr.assign ((size_t) dlen, 0); dpos = 0;
        wlen = (int) (sampleRate * 0.05) + 8; wl.assign ((size_t) wlen, 0); wr.assign ((size_t) wlen, 0); wpos = 0;
        for (auto& s : svf) s = {};
        hold[0] = hold[1] = 0; holdCount = 0; tl = tr = 0; wowPh = flPh = 0; tonel = toner = 0;
        lowL = lowR = highL = highR = 0;
    }

    void process (float* L, float* R, int n, const FxSettings& f, double bpm)
    {
        const float pi = juce::MathConstants<float>::pi;
        // ---- filter
        if (f.fltType > 0)
        {
            const float g = std::tan (pi * juce::jlimit (20.0f, (float) sr * 0.45f, f.cutoff) / (float) sr), k = 2.0f - 1.9f * f.res;
            const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            for (int i = 0; i < n; ++i)
                for (int c = 0; c < 2; ++c)
                {
                    float& x = c == 0 ? L[i] : R[i];
                    auto& s = svf[c];
                    const float v3 = x - s.ic2, v1 = a1 * s.ic1 + a2 * v3, v2 = s.ic2 + a2 * s.ic1 + a3 * v3;
                    s.ic1 = 2 * v1 - s.ic1; s.ic2 = 2 * v2 - s.ic2;
                    x = f.fltType == 1 ? v2 : (f.fltType == 2 ? x - k * v1 - v2 : v1 * k);
                }
        }
        // ---- lo-fi
        if ((f.bits < 15.9f || f.down > 0.001f) && f.lofiMix > 0)
        {
            const float steps = std::pow (2.0f, f.bits - 1);
            const int holdN = 1 + (int) (f.down * f.down * 40.0f);
            for (int i = 0; i < n; ++i)
            {
                if (holdCount++ % holdN == 0) { hold[0] = L[i]; hold[1] = R[i]; }
                const float yl = std::round (hold[0] * steps) / steps, yr = std::round (hold[1] * steps) / steps;
                L[i] += (yl - L[i]) * f.lofiMix; R[i] += (yr - R[i]) * f.lofiMix;
            }
        }
        // ---- tape saturation
        if (f.tape > 0.001f)
        {
            const float drive = 1.0f + f.tape * 6.0f, comp = 1.0f / std::tanh (drive * 0.7f) * 0.7f;
            const float a = std::exp (-2.0f * pi * (16000.0f - 9000.0f * f.tape) / (float) sr);
            for (int i = 0; i < n; ++i)
            {
                const float yl = std::tanh (L[i] * drive) / drive * comp * drive * 0.55f, yr = std::tanh (R[i] * drive) / drive * comp * drive * 0.55f;
                tl = yl + (tl - yl) * a; tr = yr + (tr - yr) * a;
                L[i] = tl; R[i] = tr;
            }
        }
        // ---- vinyl: wow / flutter (modulated delay), crackle, hiss
        if (f.wow > 0.001f || f.crackle > 0.001f || f.hiss > 0.001f)
        {
            for (int i = 0; i < n; ++i)
            {
                wl[(size_t) wpos] = L[i]; wr[(size_t) wpos] = R[i];
                if (f.wow > 0.001f)
                {
                    wowPh += 0.55f / (float) sr; if (wowPh > 1) wowPh -= 1;
                    flPh += 6.3f / (float) sr; if (flPh > 1) flPh -= 1;
                    const float mod = (std::sin (2 * pi * wowPh) * 0.8f + std::sin (2 * pi * flPh) * 0.2f) * f.wow;
                    const float delay = (float) sr * (0.008f + 0.006f * mod);
                    float rp = (float) wpos - delay; while (rp < 0) rp += (float) wlen;
                    const int i0 = (int) rp, i1 = (i0 + 1) % wlen; const float fr = rp - (float) i0;
                    L[i] = wl[(size_t) i0] * (1 - fr) + wl[(size_t) i1] * fr;
                    R[i] = wr[(size_t) i0] * (1 - fr) + wr[(size_t) i1] * fr;
                }
                if (++wpos >= wlen) wpos = 0;
                if (f.crackle > 0.001f)
                {
                    seed = seed * 1664525u + 1013904223u;
                    const float r = (float) (seed >> 8) / 16777216.0f;
                    if (r < f.crackle * 0.0012f) crack = (r * 2000.0f - 1.0f) * 0.3f * f.crackle + (seed & 1 ? 0.2f : -0.2f) * f.crackle;
                    crack *= 0.6f;
                    L[i] += crack; R[i] += crack * 0.9f;
                }
                if (f.hiss > 0.001f)
                {
                    seed = seed * 1664525u + 1013904223u;
                    const float w = (float) (seed >> 8) / 8388608.0f - 1.0f;
                    tonel = tonel * 0.7f + w * 0.3f;
                    L[i] += tonel * f.hiss * 0.02f; R[i] += tonel * f.hiss * 0.02f;
                }
            }
        }
        // ---- delay
        if (f.delayMix > 0.001f)
        {
            const int d = juce::jlimit (1, dlen - 2, (int) (f.delayBeats * 60.0 / std::max (30.0, bpm) * sr));
            for (int i = 0; i < n; ++i)
            {
                int rp = dpos - d; if (rp < 0) rp += dlen;
                const float yl = dl[(size_t) rp], yr = dr[(size_t) rp];
                toner = yl * 0.3f + toner * 0.7f;
                if (f.ping) { dl[(size_t) dpos] = (L[i] + R[i]) * 0.5f + yr * f.delayFb; dr[(size_t) dpos] = yl * f.delayFb; }
                else { dl[(size_t) dpos] = L[i] + yl * f.delayFb; dr[(size_t) dpos] = R[i] + yr * f.delayFb; }
                L[i] += yl * f.delayMix; R[i] += yr * f.delayMix;
                if (++dpos >= dlen) dpos = 0;
            }
        }
        // ---- reverb
        if (f.revMix > 0.001f)
        {
            juce::dsp::Reverb::Parameters p;
            p.roomSize = 0.35f + 0.64f * f.revSize; p.damping = f.revDamp; p.width = 1.0f;
            p.wetLevel = f.revMix * 0.85f; p.dryLevel = 1.0f - f.revMix * 0.4f;
            reverb.setParameters (p);
            float* ch[2] = { L, R };
            juce::dsp::AudioBlock<float> blk (ch, 2, (size_t) n);
            reverb.process (juce::dsp::ProcessContextReplacing<float> (blk));
        }
        // ---- width + EQ + gain + safety limiter
        const float g = juce::Decibels::decibelsToGain (f.gainDb);
        const float aLow = std::exp (-2.0f * pi * 180.0f / (float) sr), aHigh = std::exp (-2.0f * pi * 5000.0f / (float) sr);
        const float lowG = juce::Decibels::decibelsToGain (f.eqLow) - 1.0f, highG = juce::Decibels::decibelsToGain (f.eqHigh) - 1.0f;
        for (int i = 0; i < n; ++i)
        {
            float l = L[i], r = R[i];
            if (std::abs (f.width - 1.0f) > 0.01f) { const float m = (l + r) * 0.5f, s = (l - r) * 0.5f * f.width; l = m + s; r = m - s; }
            if (std::abs (lowG) > 0.001f || std::abs (highG) > 0.001f)
            {
                lowL = l + (lowL - l) * aLow; lowR = r + (lowR - r) * aLow;
                highL = l + (highL - l) * aHigh; highR = r + (highR - r) * aHigh;
                l += lowL * lowG + (l - highL) * highG; r += lowR * lowG + (r - highR) * highG;
            }
            auto soft = [] (float x) { const float ax = std::abs (x); return ax < 0.75f ? x : std::copysign (0.75f + 0.25f * std::tanh ((ax - 0.75f) / 0.25f), x); };
            L[i] = soft (l * g); R[i] = soft (r * g);
        }
    }

private:
    struct S { float ic1 = 0, ic2 = 0; };
    double sr = 44100;
    S svf[2];
    juce::dsp::Reverb reverb;
    std::vector<float> dl, dr, wl, wr; int dlen = 0, dpos = 0, wlen = 0, wpos = 0;
    float hold[2] {}; int holdCount = 0;
    float tl = 0, tr = 0, wowPh = 0, flPh = 0, tonel = 0, toner = 0, crack = 0;
    float lowL = 0, lowR = 0, highL = 0, highR = 0;
    juce::uint32 seed = 777;
};

class ChopEngine
{
public:
    void prepare (double sampleRate, int block) { sr = sampleRate; fx.prepare (sampleRate, block); for (auto& v : voices) v.active = false; speed = 1; spinState = 0; }
    PerfSettings perf;
    FxSettings fxs;
    Fx fx;

    void noteOn (const PlayData& d, int slice, float vel)
    {
        if (slice < 0 || slice >= d.numSlices() || ! d.audio) return;
        const auto& s = d.slices[(size_t) slice];
        if (s.mute) return;
        for (auto& v : voices)
        {
            if (! v.active) continue;
            if (perf.mono || v.slice == slice) v.choke = true; // mono = classic chop (new pad cuts the old one)
        }
        if (spinState != 0) { spinState = 0; speed = 1; }
        Voice* v = nullptr;
        for (auto& x : voices) if (! x.active) { v = &x; break; }
        if (v == nullptr) { v = &voices[0]; for (auto& x : voices) if (x.age < v->age) v = &x; }
        *v = Voice();
        v->active = true; v->slice = slice; v->age = ++counter;
        v->start = d.bounds[(size_t) slice]; v->end = d.bounds[(size_t) slice + 1];
        v->reverse = s.reverse; v->loop = s.loop;
        v->pos = s.reverse ? (double) v->end - 1 : (double) v->start;
        v->inc = std::pow (2.0, (s.pitch + s.fine / 100.0) / 12.0) * (d.sr / sr);
        const float vg = 1.0f - perf.velSens + perf.velSens * vel;
        const float g = juce::Decibels::decibelsToGain (s.gainDb) * vg;
        const float a = (s.pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
        v->gl = g * std::cos (a) * 1.4142f; v->gr = g * std::sin (a) * 1.4142f;
        v->att = std::max (1.0f, s.attackMs * 0.001f * (float) sr);
        v->rel = std::max (16.0f, s.releaseMs * 0.001f * (float) sr);
        v->brakeSrc = s.brakeMs > 0 ? s.brakeMs * 0.001 * sr * v->inc * 0.5 : 0.0;
        v->spin = s.spinMs > 0 ? s.spinMs * 0.001f * (float) sr : 0.0f;
        v->toneA = s.tone >= 0.999f ? 0.0f : std::exp (-2.0f * juce::MathConstants<float>::pi * (200.0f * std::pow (100.0f, s.tone)) / (float) sr);
        if (stutterOn) { v->stutStart = v->pos; v->stutLen = stutterLen(); }
    }
    void noteOff (int slice)
    {
        if (! perf.gate) return;
        for (auto& v : voices) if (v.active && v.slice == slice && ! v.releasing) v.releasing = true;
    }
    void allOff() { for (auto& v : voices) v.choke = true; }

    float globalSpeed() const { return (float) speed; }
    /** normalised playhead positions of the active voices (for the waveform) */
    int playheads (const PlayData& d, float* out, int max) const
    {
        int n = 0;
        if (! d.audio) return 0;
        const double len = d.audio->getNumSamples();
        for (auto& v : voices) if (v.active && n < max) out[n++] = (float) (v.pos / len);
        return n;
    }
    int lastSlice() const { const Voice* b = nullptr; for (auto& v : voices) if (v.active && (! b || v.age > b->age)) b = &v; return b ? b->slice : -1; }

    void render (float* L, float* R, int n, const PlayData& d)
    {
        // performance edges
        if (perf.spinBack && ! lastSpin) { spinState = 1; speed = -3.2; }
        lastSpin = perf.spinBack;
        if (perf.stutter != stutterOn)
        {
            stutterOn = perf.stutter;
            for (auto& v : voices) if (v.active) { v.stutStart = v.pos; v.stutLen = stutterOn ? stutterLen() : 0; }
        }
        const double dt = 1.0 / sr;
        if (d.audio)
        {
            const auto& a = *d.audio;
            const int len = a.getNumSamples();
            const float* srcL = a.getReadPointer (0);
            const float* srcR = a.getReadPointer (a.getNumChannels() > 1 ? 1 : 0);
            for (int i = 0; i < n; ++i)
            {
                // ---- global turntable speed
                if (perf.scratch) speed += (perf.scratchSpeed - speed) * (1.0 - std::exp (-dt / 0.012));
                else if (spinState == 1)
                {
                    speed *= std::exp (-dt / 0.22);
                    if (std::abs (speed) < 0.03) { spinState = 2; speed = 0; for (auto& v : voices) v.choke = true; }
                }
                else if (spinState == 2) speed = 0;
                else if (perf.tapeStop) speed = std::max (0.0, speed - dt / std::max (0.05f, perf.brakeTime));
                else if (speed < 1.0) speed = std::min (1.0, speed + dt / std::max (0.02f, perf.spinupTime));
                else if (speed > 1.0) speed = std::max (1.0, speed - dt * 4.0);

                float outL = 0, outR = 0;
                for (auto& v : voices)
                {
                    if (! v.active) continue;
                    // envelope
                    float env = std::min (1.0f, (float) v.t / v.att);
                    if (v.choke) { v.chokeG -= 1.0f / (0.005f * (float) sr); if (v.chokeG <= 0) { v.active = false; continue; } env *= v.chokeG; }
                    if (v.releasing) { v.relG -= 1.0f / v.rel; if (v.relG <= 0) { v.active = false; continue; } env *= v.relG; }
                    // distance to the slice end in the playing direction (for fades + brake)
                    double remain = v.reverse ? v.pos - v.start : v.end - v.pos;
                    if (! v.loop && v.stutLen <= 0) env *= (float) std::min (1.0, remain / (double) (v.rel * v.inc));
                    double sp = speed;
                    if (v.spin > 0) sp *= std::min (1.0, 0.02 + v.t / v.spin);
                    if (v.brakeSrc > 0 && ! v.loop && remain < v.brakeSrc)
                    {
                        const double f = std::sqrt (std::max (0.0, remain / v.brakeSrc));
                        sp *= f;
                        if (f < 0.02) { v.active = false; continue; }
                    }
                    // read (cubic Hermite)
                    const double p = v.pos;
                    const int i1 = (int) std::floor (p);
                    const float fr = (float) (p - i1);
                    auto at = [&] (const float* s, int k) { return s[juce::jlimit (0, len - 1, k)]; };
                    auto herm = [&] (const float* s)
                    {
                        const float y0 = at (s, i1 - 1), y1 = at (s, i1), y2 = at (s, i1 + 1), y3 = at (s, i1 + 2);
                        const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
                        return ((c3 * fr + c2) * fr + c1) * fr + y1;
                    };
                    float l = herm (srcL), r = herm (srcR);
                    if (v.toneA > 0) { v.lp[0] = l + (v.lp[0] - l) * v.toneA; v.lp[1] = r + (v.lp[1] - r) * v.toneA; l = v.lp[0]; r = v.lp[1]; }
                    float sg = 1.0f;
                    if (v.stutLen > 0)
                    {
                        const double into = v.reverse ? v.stutStart - v.pos : v.pos - v.stutStart;
                        const double edge = std::min (into, v.stutLen - into);
                        sg = (float) juce::jlimit (0.0, 1.0, edge / (0.002 * sr));
                    }
                    outL += l * v.gl * env * sg; outR += r * v.gr * env * sg;
                    // advance
                    const double step = v.inc * sp;
                    v.pos += v.reverse ? -step : step;
                    v.t += 1.0;
                    if (v.stutLen > 0)
                    {
                        if (! v.reverse && v.pos >= v.stutStart + v.stutLen) v.pos -= v.stutLen;
                        if (v.reverse && v.pos <= v.stutStart - v.stutLen) v.pos += v.stutLen;
                        if (! v.reverse && v.pos < v.stutStart) v.pos += v.stutLen;      // scratching backwards inside a stutter
                        if (v.reverse && v.pos > v.stutStart) v.pos -= v.stutLen;
                    }
                    else if (v.loop)
                    {
                        const double L2 = (double) (v.end - v.start);
                        if (v.pos >= v.end) v.pos -= L2;
                        if (v.pos < v.start) v.pos += L2;
                    }
                    else
                    {
                        if (! v.reverse && v.pos >= v.end) v.active = false;
                        if (v.reverse && v.pos < v.start) v.active = false;
                        // scratching backwards past the start just holds there
                        if (! v.reverse && v.pos < v.start) v.pos = v.start;
                        if (v.reverse && v.pos > v.end - 1) v.pos = v.end - 1;
                    }
                }
                L[i] += outL; R[i] += outR;
            }
        }
        fx.process (L, R, n, fxs, perf.bpm);
    }

private:
    double stutterLen() const { return std::max (64.0, perf.stutterBeats * 60.0 / std::max (30.0, perf.bpm) * sr); }

    struct Voice
    {
        bool active = false, reverse = false, loop = false, releasing = false, choke = false;
        int slice = 0, start = 0, end = 0;
        juce::uint64 age = 0;
        double pos = 0, inc = 1, t = 0, brakeSrc = 0, stutStart = 0, stutLen = 0;
        float gl = 1, gr = 1, att = 1, rel = 100, spin = 0, toneA = 0, chokeG = 1, relG = 1, lp[2] {};
    };
    std::array<Voice, kVoices> voices;
    double sr = 44100, speed = 1;
    int spinState = 0;
    bool lastSpin = false, stutterOn = false;
    juce::uint64 counter = 0;
};
} // namespace gch
