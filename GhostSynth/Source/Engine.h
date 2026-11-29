#pragma once
// GhostSynth voice engine: 2 wavetable oscillators (warp + unison), sub, noise, filter, 3 envelopes, 2 LFOs, 8-slot mod matrix.
#include "Params.h"
#include <array>

namespace gs
{
struct OscP { bool on = false; int table = 0, warp = 0, uni = 1; float pos = 0, warpAmt = 0, tune = 0, level = 0.75f, pan = 0, detune = 0.2f, blend = 0.75f, width = 0.8f; };
struct EnvP { float a = 0.003f, d = 0.5f, s = 0.8f, r = 0.25f; };
struct LfoP { int shape = 0; float rate = 2; bool retrig = true; };
struct ModP { int src = 0, dst = 0; float amt = 0; };

/** Everything the voices need, read once per block from the parameters. */
struct Patch
{
    OscP a, b;
    bool subOn = false; int subShape = 0, subOct = -1; float subLevel = 0.6f;
    bool noiseOn = false; int noiseType = 0; float noiseLevel = 0.2f;
    bool fltOn = true; int fltType = 1; float cutoff = 20000, res = 0.1f, drive = 0, key = 0, envAmt = 0;
    std::array<EnvP, 3> env;
    std::array<LfoP, 2> lfo;
    std::array<ModP, kModSlots> mods;
    std::array<float, 4> macros {};
    bool mono = false, legato = true, glideAlways = false;
    float glide = 0, velSens = 0.6f; int bend = 2;
};

struct Svf
{
    float ic1 = 0, ic2 = 0;
    inline void tick (float x, float g, float k, float& lp, float& bp, float& hp)
    {
        const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        const float v3 = x - ic2, v1 = a1 * ic1 + a2 * v3, v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
        lp = v2; bp = v1; hp = x - k * v1 - v2;
    }
    void reset() { ic1 = ic2 = 0; }
};

struct Env
{
    int stage = 0; float v = 0;
    void on() { stage = 1; }
    void off() { if (stage != 0) stage = 4; }
    void kill() { stage = 0; v = 0; }
    float attInc = 0, decC = 0, relC = 0, sus = 0;
    void setup (const EnvP& p, float sr)
    {
        attInc = 1.0f / (std::max (0.0005f, p.a) * sr);
        decC = std::exp (-1.0f / (std::max (0.001f, p.d) * sr / 4.0f));
        relC = std::exp (-1.0f / (std::max (0.001f, p.r) * sr / 4.0f));
        sus = p.s;
    }
    inline float next()
    {
        switch (stage)
        {
            case 1: v += attInc; if (v >= 1.0f) { v = 1.0f; stage = 2; } break;
            case 2: v = sus + (v - sus) * decC; if (std::abs (v - sus) < 1e-4f) { v = sus; stage = 3; } break;
            case 3: v = sus; break;
            case 4: v *= relC; if (v < 1e-5f) { v = 0; stage = 0; } break;
            default: v = 0; break;
        }
        return v;
    }
};

inline float lfoShape (int shape, float ph, float r0, float r1)
{
    switch (shape)
    {
        case 0: return 0.5f + 0.5f * std::sin (juce::MathConstants<float>::twoPi * ph - juce::MathConstants<float>::halfPi);
        case 1: return ph < 0.5f ? 2 * ph : 2 - 2 * ph;
        case 2: return ph;
        case 3: return 1 - ph;
        case 4: return ph < 0.5f ? 1.0f : 0.0f;
        case 5: return r0;
        default: { const float t = ph * ph * (3 - 2 * ph); return r0 + (r1 - r0) * t; }
    }
}

struct Context
{
    float sr = 44100;
    const std::vector<Wavetable>* builtin = nullptr;
    const Wavetable* imported[2] { nullptr, nullptr };
    float modWheel = 0, bendSemis = 0;
    std::array<float, 2> globalLfo {};       // free-running LFO values (0..1) for non-retrigger LFOs
    std::array<float, 2> globalLfoPh {};
};

class Voice
{
public:
    bool active() const { return env[0].stage != 0; }
    bool releasing() const { return env[0].stage == 4; }
    int note = -1; float vel = 1; juce::uint64 age = 0;
    float freq = 440, target = 440;

    void start (int n, float v, float fromFreq, bool glideFrom, const Patch& p, juce::Random& rnd, bool retrigger)
    {
        note = n; vel = v;
        target = 440.0f * std::pow (2.0f, (float) (n - 69) / 12.0f);
        freq = glideFrom && fromFreq > 0 ? fromFreq : target;
        if (! retrigger) return;
        for (auto& e : env) e.on();
        for (int l = 0; l < 2; ++l)
            if (p.lfo[(size_t) l].retrig) { lfoPh[l] = 0; lr[l][0] = rnd.nextFloat(); lr[l][1] = rnd.nextFloat(); }
        rnd01 = rnd.nextFloat();
        if (env[0].v < 0.001f)
        {
            for (int k = 0; k < 8; ++k) { phA[k] = rnd.nextFloat(); phB[k] = rnd.nextFloat(); }
            phA[0] = phB[0] = 0; subPh = 0;
            for (auto& c : flt) for (auto& s : c) s.reset();
        }
        noise = (juce::uint32) rnd.nextInt();
    }
    void release() { for (auto& e : env) e.off(); }
    void retarget (int n) { note = n; target = 440.0f * std::pow (2.0f, (float) (n - 69) / 12.0f); }
    void kill() { for (auto& e : env) e.kill(); note = -1; }

    float modOut[dCount] {}; // last block's modulation sums (FX destinations read these from the newest voice)

    void render (float* outL, float* outR, int num, const Patch& p, const Context& ctx)
    {
        constexpr int kCtrl = 32;
        const float sr = ctx.sr;
        for (int i = 0; i < 3; ++i) env[i].setup (p.env[(size_t) i], sr);
        for (int off = 0; off < num; off += kCtrl)
        {
            const int n = std::min (kCtrl, num - off);
            if (! active()) return;
            const float dt = (float) n / sr;

            // ---- modulation (control rate)
            float lfoV[2];
            for (int l = 0; l < 2; ++l)
            {
                const auto& lp = p.lfo[(size_t) l];
                if (lp.retrig)
                {
                    const float rate = lp.rate * std::pow (2.0f, modOut[l == 0 ? dL1Rate : dL2Rate] * 4.0f);
                    lfoPh[l] += rate * dt;
                    if (lfoPh[l] >= 1.0f) { lfoPh[l] -= std::floor (lfoPh[l]); lr[l][0] = lr[l][1]; lr[l][1] = rndGen(); }
                    lfoV[l] = lfoShape (lp.shape, lfoPh[l], lr[l][0], lr[l][1]);
                }
                else lfoV[l] = ctx.globalLfo[(size_t) l];
            }
            const float src[13] = { 0, env[1].v, env[2].v, lfoV[0], lfoV[1], vel, ctx.modWheel, p.macros[0], p.macros[1], p.macros[2], p.macros[3],
                                    (float) (note - 60) / 48.0f, rnd01 };
            float d[dCount] {};
            for (auto& m : p.mods) if (m.src > 0 && m.dst > 0) d[m.dst] += src[m.src] * m.amt;
            std::copy (d, d + dCount, modOut);

            // glide
            if (p.glide > 0.0005f) freq = target + (freq - target) * std::exp (-dt / (p.glide / 3.0f));
            else freq = target;

            const float pitchAll = ctx.bendSemis + d[dPitch] * 12.0f;
            const float fA = freq * std::pow (2.0f, (p.a.tune + pitchAll + d[dAPitch] * 24.0f) / 12.0f);
            const float fB = freq * std::pow (2.0f, (p.b.tune + pitchAll + d[dBPitch] * 24.0f) / 12.0f);
            const float posA = juce::jlimit (0.0f, 1.0f, p.a.pos + d[dAPos]), posB = juce::jlimit (0.0f, 1.0f, p.b.pos + d[dBPos]);
            const float wA = juce::jlimit (0.0f, 1.0f, p.a.warpAmt + d[dAWarp]), wB = juce::jlimit (0.0f, 1.0f, p.b.warpAmt + d[dBWarp]);
            const float lvA = juce::jlimit (0.0f, 1.0f, p.a.level + d[dALevel]), lvB = juce::jlimit (0.0f, 1.0f, p.b.level + d[dBLevel]);
            const float lvSub = juce::jlimit (0.0f, 1.0f, p.subLevel + d[dSubLevel]), lvNoise = juce::jlimit (0.0f, 1.0f, p.noiseLevel + d[dNoiseLevel]);
            const float detA = juce::jlimit (0.0f, 1.0f, p.a.detune + d[dADetune]), detB = juce::jlimit (0.0f, 1.0f, p.b.detune + d[dBDetune]);
            const float panMod = d[dPan];
            const float amp = std::max (0.0f, 1.0f + d[dAmp]);
            float cutoff = p.cutoff * std::pow (2.0f, p.key * (float) (note - 60) / 12.0f + p.envAmt * env[1].v * 7.0f + d[dCutoff] * 7.0f);
            cutoff = juce::jlimit (20.0f, std::min (20000.0f, sr * 0.45f), cutoff);
            const float res = juce::jlimit (0.0f, 1.0f, p.res + d[dRes]);
            const float drive = juce::jlimit (0.0f, 1.0f, p.drive + d[dDrive]);
            const float g = std::tan (juce::MathConstants<float>::pi * cutoff / sr);
            const float k = 2.0f - 1.96f * res; // k = 1/Q

            // oscillator setup
            OscRun A, B;
            setupOsc (A, p.a, fA, posA, wA, lvA, detA, panMod, ctx, 0);
            setupOsc (B, p.b, fB, posB, wB, lvB, detB, panMod, ctx, 1);
            const float subInc = freq * std::pow (2.0f, (float) p.subOct + pitchAll / 12.0f) / sr;
            const float velGain = 1.0f - p.velSens + p.velSens * vel;

            for (int i = 0; i < n; ++i)
            {
                float L = 0, R = 0;
                float bOut = 0;
                if (B.on) bOut = runOsc (B, phB, lastA, L, R);
                if (A.on) lastA = runOsc (A, phA, bOut, L, R);
                lastB = bOut;
                if (p.subOn)
                {
                    subPh += subInc; if (subPh >= 1) subPh -= 1;
                    float s;
                    if (p.subShape == 0) s = std::sin (juce::MathConstants<float>::twoPi * subPh);
                    else if (p.subShape == 1) s = subPh < 0.5f ? 4 * subPh - 1 : 3 - 4 * subPh;
                    else s = (subPh < 0.5f ? 1.0f : -1.0f);
                    s *= lvSub * 0.8f;
                    L += s; R += s;
                }
                if (p.noiseOn)
                {
                    noise = noise * 1664525u + 1013904223u;
                    float w = (float) (noise >> 8) / 8388608.0f - 1.0f, s;
                    if (p.noiseType == 1) { pk[0] = 0.99765f * pk[0] + w * 0.099046f; pk[1] = 0.963f * pk[1] + w * 0.2965164f; pk[2] = 0.57f * pk[2] + w * 1.0526913f; s = (pk[0] + pk[1] + pk[2] + w * 0.1848f) * 0.25f; }
                    else if (p.noiseType == 2) s = (w > 0.9985f ? 1.0f : 0.0f) * 0.9f + w * 0.03f;
                    else s = w * 0.5f;
                    L += s * lvNoise; R += s * lvNoise;
                }
                if (p.fltOn)
                {
                    float* ch[2] = { &L, &R };
                    for (int c = 0; c < 2; ++c)
                    {
                        float x = *ch[c];
                        if (drive > 0.001f || p.fltType == 6) { const float dg = 1.0f + drive * 6.0f + (p.fltType == 6 ? 1.5f : 0.0f); x = std::tanh (x * dg) / std::sqrt (dg); }
                        float lp, bp, hp;
                        flt[c][0].tick (x, g, k, lp, bp, hp);
                        float y;
                        switch (p.fltType)
                        {
                            case 0: y = lp; break;
                            case 1: { float l2, b2, h2; flt[c][1].tick (lp, g, k, l2, b2, h2); y = l2; break; }
                            case 2: y = hp; break;
                            case 3: { float l2, b2, h2; flt[c][1].tick (hp, g, k, l2, b2, h2); y = h2; break; }
                            case 4: y = bp * k; break;
                            case 5: y = lp + hp; break;
                            default: { float l2, b2, h2; flt[c][1].tick (std::tanh (lp * 1.4f), g, k, l2, b2, h2); y = l2 * 1.1f; break; }
                        }
                        *ch[c] = y;
                    }
                }
                const float e = env[0].next();
                env[1].next(); env[2].next();
                const float gOut = e * velGain * amp * 0.32f;
                outL[off + i] += L * gOut;
                outR[off + i] += R * gOut;
            }
            // a plucky sound with sustain 0 is finished once it has decayed
            if (env[0].stage == 3 && env[0].sus < 1e-4f) env[0].kill();
        }
    }

private:
    struct OscRun
    {
        bool on = false; const Wavetable* t = nullptr; int level = 0, warp = 0, uni = 1;
        float pos = 0, w = 0, inc[8] {}, gL[8] {}, gR[8] {};
    };

    void setupOsc (OscRun& o, const OscP& op, float f, float pos, float w, float lv, float det, float panMod, const Context& ctx, int which)
    {
        o.on = op.on && lv > 0.0001f;
        if (! o.on) return;
        o.t = op.table < (int) ctx.builtin->size() ? &(*ctx.builtin)[(size_t) op.table] : ctx.imported[which];
        if (o.t == nullptr || o.t->frames == 0) o.t = &(*ctx.builtin)[0];
        o.pos = pos; o.w = w; o.warp = op.warp; o.uni = juce::jlimit (1, 8, op.uni);
        const float maxSemi = std::pow (det, 1.5f) * 0.8f;
        float wsum = 0;
        for (int k = 0; k < o.uni; ++k)
        {
            const float spread = o.uni == 1 ? 0.0f : -1.0f + 2.0f * (float) k / (float) (o.uni - 1);
            o.inc[k] = f * std::pow (2.0f, spread * maxSemi / 12.0f) / ctx.sr;
            float gain = (o.uni >= 3 && std::abs (spread) > 0.34f) ? op.blend : 1.0f;
            if (o.uni == 2) gain = 1.0f;
            const float pan = juce::jlimit (-1.0f, 1.0f, op.pan + panMod + spread * op.width);
            const float a = (pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
            o.gL[k] = gain * std::cos (a); o.gR[k] = gain * std::sin (a);
            wsum += gain * gain;
        }
        const float norm = lv / std::sqrt (std::max (1e-6f, wsum)) * 1.4142f;
        for (int k = 0; k < o.uni; ++k) { o.gL[k] *= norm; o.gR[k] *= norm; }
        int fastest = 0; for (int k = 1; k < o.uni; ++k) if (o.inc[k] > o.inc[fastest]) fastest = k;
        o.level = Wavetable::levelFor (o.inc[fastest] * ctx.sr * (o.warp == 1 ? 1.0f + o.w * 7.0f : 1.0f), ctx.sr);
    }

    static inline float warpPhase (int mode, float w, float ph, float fm)
    {
        switch (mode)
        {
            case 1: { const float x = ph * (1.0f + w * 7.0f); return x - std::floor (x); }
            case 2: { const float e = 1.0f + w * 4.0f; return ph < 0.5f ? 0.5f * std::pow (2.0f * ph, e) : 1.0f - 0.5f * std::pow (2.0f * (1.0f - ph), e); }
            case 3: { const float wd = 0.5f - 0.48f * w; return ph < wd ? ph * 0.5f / wd : 0.5f + (ph - wd) * 0.5f / (1.0f - wd); }
            case 4: { const float m = ph < 0.5f ? 2.0f * ph : 2.0f - 2.0f * ph; return ph + (m - ph) * w; }
            case 5: { const float x = ph + w * 1.5f * fm; return x - std::floor (x); }
            default: return ph;
        }
    }

    inline float runOsc (OscRun& o, float* ph, float fmIn, float& L, float& R)
    {
        float mono = 0;
        for (int k = 0; k < o.uni; ++k)
        {
            ph[k] += o.inc[k]; if (ph[k] >= 1.0f) ph[k] -= 1.0f;
            const float p = o.warp ? warpPhase (o.warp, o.w, ph[k], fmIn) : ph[k];
            const float s = o.t->sample (o.pos, o.level, p);
            L += s * o.gL[k]; R += s * o.gR[k];
            if (k == 0) mono = s;
        }
        return mono;
    }

    float rndGen() { noise = noise * 1664525u + 1013904223u; return (float) (noise >> 8) / 16777216.0f; }

    std::array<Env, 3> env;
    float lfoPh[2] {}, lr[2][2] {}, rnd01 = 0;
    float phA[8] {}, phB[8] {}, subPh = 0, lastA = 0, lastB = 0, pk[3] {};
    juce::uint32 noise = 1;
    Svf flt[2][2];
};

/** Voice allocation, mono/legato/glide, sustain pedal, pitch bend, mod wheel. */
class Engine
{
public:
    static constexpr int kVoices = 16;
    void prepare (double sampleRate) { ctx.sr = (float) sampleRate; for (auto& v : voices) v.kill(); held.clear(); }
    Context ctx;
    Patch patch;

    void handleMidi (const juce::MidiMessage& m)
    {
        if (m.isNoteOn()) noteOn (m.getNoteNumber(), m.getFloatVelocity());
        else if (m.isNoteOff()) noteOff (m.getNoteNumber());
        else if (m.isSustainPedalOn()) sustain = true;
        else if (m.isSustainPedalOff()) { sustain = false; for (int n : sustained) noteOff (n); sustained.clear(); }
        else if (m.isPitchWheel()) bend = (float) (m.getPitchWheelValue() - 8192) / 8192.0f;
        else if (m.isController() && m.getControllerNumber() == 1) ctx.modWheel = (float) m.getControllerValue() / 127.0f;
        else if (m.isAllNotesOff() || m.isAllSoundOff()) { for (auto& v : voices) v.release(); held.clear(); }
    }

    void render (float* L, float* R, int num)
    {
        ctx.bendSemis = bend * (float) patch.bend;
        // free-running LFOs
        const float dt = (float) num / ctx.sr;
        for (int l = 0; l < 2; ++l)
        {
            gph[l] += patch.lfo[(size_t) l].rate * dt;
            if (gph[l] >= 1.0f) { gph[l] -= std::floor (gph[l]); gr[l][0] = gr[l][1]; gr[l][1] = rnd.nextFloat(); }
            ctx.globalLfo[(size_t) l] = lfoShape (patch.lfo[(size_t) l].shape, gph[l], gr[l][0], gr[l][1]);
        }
        for (auto& v : voices) if (v.active()) v.render (L, R, num, patch, ctx);
    }

    /** modulation sums for FX destinations: macros / mod wheel / free LFOs, plus envelopes of the newest voice */
    float fxMod (int dst) const
    {
        const Voice* newest = nullptr;
        for (auto& v : voices) if (v.active() && (newest == nullptr || v.age > newest->age)) newest = &v;
        if (newest != nullptr) return newest->modOut[dst];
        const float src[13] = { 0, 0, 0, ctx.globalLfo[0], ctx.globalLfo[1], 0, ctx.modWheel, patch.macros[0], patch.macros[1], patch.macros[2], patch.macros[3], 0, 0 };
        float d = 0;
        for (auto& m : patch.mods) if (m.dst == dst && m.src > 0) d += src[m.src] * m.amt;
        return d;
    }
    int activeVoices() const { int n = 0; for (auto& v : voices) n += v.active(); return n; }
    float lastFreq = 0;

private:
    void noteOn (int n, float vel)
    {
        held.erase (std::remove (held.begin(), held.end(), n), held.end());
        held.push_back (n);
        sustained.erase (std::remove (sustained.begin(), sustained.end(), n), sustained.end());
        const float from = lastFreq;
        if (patch.mono)
        {
            auto& v = voices[0];
            const bool playing = v.active() && ! v.releasing();
            const bool legatoMove = playing && patch.legato && held.size() > 1;
            const bool glide = patch.glide > 0.0005f && (patch.glideAlways ? v.active() || from > 0 : legatoMove);
            v.start (n, legatoMove ? v.vel : vel, v.active() ? v.freq : from, glide, patch, rnd, ! legatoMove);
            v.age = ++counter;
            lastFreq = v.target;
            for (int i = 1; i < kVoices; ++i) voices[(size_t) i].release();
            return;
        }
        Voice* v = nullptr;
        for (auto& x : voices) if (x.active() && x.note == n) { v = &x; break; } // same key again: reuse
        if (v == nullptr) for (auto& x : voices) if (! x.active()) { v = &x; break; }
        if (v == nullptr) { for (auto& x : voices) if (x.releasing() && (v == nullptr || x.age < v->age)) v = &x; }
        if (v == nullptr) { v = &voices[0]; for (auto& x : voices) if (x.age < v->age) v = &x; }
        const bool glide = patch.glide > 0.0005f && patch.glideAlways && from > 0;
        v->start (n, vel, from, glide, patch, rnd, true);
        v->age = ++counter;
        lastFreq = v->target;
    }

    void noteOff (int n)
    {
        if (sustain) { sustained.push_back (n); return; }
        held.erase (std::remove (held.begin(), held.end(), n), held.end());
        if (patch.mono)
        {
            auto& v = voices[0];
            if (v.note != n) return;
            if (! held.empty()) { v.retarget (held.back()); if (patch.glide <= 0.0005f) v.freq = v.target; lastFreq = v.target; }
            else v.release();
            return;
        }
        for (auto& v : voices) if (v.note == n && v.active() && ! v.releasing()) v.release();
    }

    std::array<Voice, kVoices> voices;
    std::vector<int> held, sustained;
    bool sustain = false;
    float bend = 0;
    juce::uint64 counter = 0;
    juce::Random rnd { 4242 };
    float gph[2] {}, gr[2][2] {};
};
} // namespace gs
