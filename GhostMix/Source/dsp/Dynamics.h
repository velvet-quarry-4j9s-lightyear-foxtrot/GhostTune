#pragma once
#include "Basics.h"

namespace gm
{
/** Feed-forward compressor, soft knee, log-domain attack/release (decoupled peak detector). */
struct Compressor
{
    float thr = -18, ratio = 4, knee = 6, aA = 0, aR = 0, y = 0;
    void setTimes (float attMs, float relMs, double sr) { aA = coefMs (attMs, sr); aR = coefMs (relMs, sr); }
    void reset() { y = 0; }
    inline float over (float xd) const
    {
        const float d = xd - thr, k = 1.0f - 1.0f / ratio;
        if (2.0f * d < -knee) return 0.0f;
        if (2.0f * std::abs (d) <= knee) return k * (d + knee * 0.5f) * (d + knee * 0.5f) / (2.0f * knee);
        return k * d;
    }
    /** detector level (linear) -> gain (linear). */
    inline float gain (float det)
    {
        const float o = det > 1.0e-6f ? over (gainToDb (det)) : 0.0f;
        y = o > y ? aA * y + (1 - aA) * o : aR * y + (1 - aR) * o;
        return y > 1.0e-4f ? dbToGain (-y) : 1.0f;
    }
};

/** Downward expander / gate with hold. */
struct Gate
{
    float thr = -50, range = 20, env = 0, g = 1, eA = 0, eR = 0, gA = 0, gR = 0;
    int hold = 0, holdCount = 0;
    void prepare (double sr) { eA = coefMs (0.5f, sr); eR = coefMs (60, sr); gA = coefMs (1.0f, sr); gR = coefMs (80, sr); hold = (int) (0.03 * sr); }
    void reset() { env = 0; g = 1; holdCount = 0; }
    inline float gain (float det)
    {
        env = det > env ? eA * env + (1 - eA) * det : eR * env + (1 - eR) * det;
        const float ed = gainToDb (env);
        float target = 1.0f;
        if (ed > thr) holdCount = hold;
        else if (holdCount > 0) --holdCount;
        else target = dbToGain (-std::min (range, (thr - ed) * 3.0f));
        g = target > g ? gA * g + (1 - gA) * target : gR * g + (1 - gR) * target;
        return g;
    }
};

/** Attack / sustain shaper from the difference of a fast and a slow envelope. */
struct Transient
{
    float fast = 0, slow = 0, fA = 0, fR = 0, sA = 0, sR = 0, sm = 0, smC = 0;
    void prepare (double sr) { fA = coefMs (0.3f, sr); fR = coefMs (25, sr); sA = coefMs (20, sr); sR = coefMs (150, sr); smC = coefMs (2, sr); }
    void reset() { fast = slow = 0; sm = 0; }
    inline float gain (float det, float attackAmt, float sustainAmt)   // amounts -1..1
    {
        fast = det > fast ? fA * fast + (1 - fA) * det : fR * fast + (1 - fR) * det;
        slow = det > slow ? sA * slow + (1 - sA) * det : sR * slow + (1 - sR) * det;
        const float d = gainToDb (fast + 1e-7f) - gainToDb (slow + 1e-7f);
        float gdb = 0;
        if (d > 0) gdb += attackAmt * std::min (12.0f, d * 0.8f);
        else gdb += sustainAmt * std::min (12.0f, -d * 0.6f);
        sm = smC * sm + (1 - smC) * gdb;
        return dbToGain (sm);
    }
};

/** Split-band de-esser: first-order crossover so low + high rebuild the signal exactly. */
struct DeEsser
{
    Biquad detHp; float lpState[2] {}, lpC = 0, env = 0, eA = 0, eR = 0, lastGr = 0;
    double sr = 48000;
    void prepare (double s) { sr = s; eA = coefMs (0.5f, sr); eR = coefMs (60, sr); }
    void setFreq (float f) { lpC = (float) std::exp (-juce::MathConstants<double>::twoPi * f / sr); detHp.set (Biquad::Type::highpass, sr, f, 0.707, 0); }
    void reset() { detHp.reset(); lpState[0] = lpState[1] = 0; env = 0; }
    inline void process (float& l, float& r, float thrDb)
    {
        const float dl = detHp.process (l, 0), dr = detHp.process (r, 1);
        const float det = std::max (std::abs (dl), std::abs (dr));
        env = det > env ? eA * env + (1 - eA) * det : eR * env + (1 - eR) * det;
        const float over = gainToDb (env + 1e-9f) - thrDb;
        const float gr = over > 0 ? std::min (12.0f, over * 0.75f) : 0.0f;
        lastGr = gr;
        const float g = dbToGain (-gr);
        lpState[0] = lpC * lpState[0] + (1 - lpC) * l; lpState[1] = lpC * lpState[1] + (1 - lpC) * r;
        const float hl = l - lpState[0], hr = r - lpState[1];
        l = lpState[0] + hl * g; r = lpState[1] + hr * g;
    }
};

/** Sidechain ducker (kick -> 808). Self-normalises to the key's level. */
struct Ducker
{
    float env = 0, ref = 1.0e-3f, eA = 0, eR = 0, refDecay = 0, g = 1, gr = 0;
    double sr = 48000;
    void prepare (double s) { sr = s; eA = coefMs (1, sr); refDecay = coefMs (3000, sr); }
    void setRelease (float ms) { eR = coefMs (ms, sr); }
    void reset() { env = 0; ref = 1.0e-3f; g = 1; }
    inline float gain (float key, float depthDb)
    {
        env = key > env ? eA * env + (1 - eA) * key : eR * env + (1 - eR) * key;
        ref = std::max (env, ref * refDecay + (1 - refDecay) * 1.0e-3f);
        const float amt = juce::jlimit (0.0f, 1.0f, env / (ref * 0.8f + 1e-9f));
        gr = depthDb * amt;
        return dbToGain (-gr);
    }
};
} // namespace gm
