#pragma once
// GhostMix ASSIST: analyses a captured loop of every linked track (plus the master) against a reference, and
// proposes concrete knob changes for each GhostMix. Pure functions over captured audio: no plugin state here,
// so it's testable offline.
#include <juce_dsp/juce_dsp.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "dsp/Output.h"
#include <array>
#include <map>

namespace gm::assist
{
// ------------------------------------------------------------------ bands: 1/3 octave, 25 Hz .. 16 kHz
constexpr int kBands = 29;
inline const std::array<float, kBands>& centres()
{
    static const std::array<float, kBands> c { 25, 31.5f, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000, 1250,
                                               1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500, 16000 };
    return c;
}
inline int bandOf (float hz) { int b = 0; for (int i = 0; i < kBands; ++i) if (std::abs (std::log2 (hz / centres()[(size_t) i])) < std::abs (std::log2 (hz / centres()[(size_t) b]))) b = i; return b; }
inline juce::String hzText (float f) { return f >= 1000 ? juce::String (f / 1000.0f, f >= 10000 ? 0 : 1) + " kHz" : juce::String (juce::roundToInt (f)) + " Hz"; }
inline float db (double p) { return (float) (10.0 * std::log10 (std::max (p, 1e-20))); }

using Bands = std::array<float, kBands>;

/** Built-in target when no reference is loaded: a typical modern rap / trap balance (relative power per 1/3 octave). */
inline const Bands& builtinTarget()
{
    static const Bands t { 2, 6, 9, 10, 10, 9, 7, 5, 3, 2, 1, 0, -0.5f, -1, -1.5f, -2, -2.5f, -3, -3.5f, -4, -4.5f, -5, -5.5f, -6.5f, -7.5f, -9, -11, -13.5f, -17 };
    return t;
}

/** Spectral analysis of a stereo buffer: per-frame band power (mid) + side, loudness. */
struct Features
{
    std::vector<Bands> frames;       // linear power per band (mid signal), one per 2048-sample hop
    std::vector<Bands> sideFrames;   // same for the side signal
    std::vector<char> active;        // frame above the activity floor
    Bands meanDb {};                 // mean power per band over active frames (dB)
    Bands shape {};                  // meanDb normalised: 0 dB = power-average over 100 Hz .. 10 kHz
    float lufs = -100, peakDb = -100, plr = 0;
    float lowSideDb = -60;           // side vs mid energy below 120 Hz (dB)
    float widthDb = -60;             // side vs mid energy 300 Hz .. 8 kHz (dB)
    int activeFrames = 0;
    double seconds = 0;
};

inline Features analyse (const juce::AudioBuffer<float>& buf, double sr, int len = -1)
{
    Features F;
    if (len < 0) len = buf.getNumSamples();
    const int N = 8192, hop = 2048, order = 13;
    if (len < N) return F;
    juce::dsp::FFT fft (order);
    std::vector<float> win ((size_t) N), fm ((size_t) N * 2), fs ((size_t) N * 2);
    for (int i = 0; i < N; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * i / N);
    // bin ranges per band
    std::array<int, kBands> lo {}, hi {};
    for (int b = 0; b < kBands; ++b)
    {
        lo[(size_t) b] = juce::jlimit (1, N / 2, (int) std::floor (centres()[(size_t) b] * std::pow (2.0f, -1.0f / 6.0f) * N / sr));
        hi[(size_t) b] = juce::jlimit (lo[(size_t) b] + 1, N / 2, (int) std::ceil (centres()[(size_t) b] * std::pow (2.0f, 1.0f / 6.0f) * N / sr));
    }
    const float* L = buf.getReadPointer (0);
    const float* R = buf.getReadPointer (buf.getNumChannels() > 1 ? 1 : 0);
    const float norm = 1.0f / ((float) N * (float) N);
    for (int start = 0; start + N <= len; start += hop)
    {
        double e = 0;
        for (int i = 0; i < N; ++i)
        {
            const float m = 0.5f * (L[start + i] + R[start + i]), s = 0.5f * (L[start + i] - R[start + i]);
            fm[(size_t) i] = m * win[(size_t) i]; fs[(size_t) i] = s * win[(size_t) i];
            e += (double) m * m;
        }
        std::fill (fm.begin() + N, fm.end(), 0.0f); std::fill (fs.begin() + N, fs.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform (fm.data(), true);
        fft.performFrequencyOnlyForwardTransform (fs.data(), true);
        Bands bm {}, bs {};
        for (int b = 0; b < kBands; ++b)
        {
            double pm = 0, ps = 0;
            for (int k = lo[(size_t) b]; k < hi[(size_t) b]; ++k) { pm += (double) fm[(size_t) k] * fm[(size_t) k]; ps += (double) fs[(size_t) k] * fs[(size_t) k]; }
            bm[(size_t) b] = (float) (pm * norm); bs[(size_t) b] = (float) (ps * norm);
        }
        F.frames.push_back (bm); F.sideFrames.push_back (bs);
        F.active.push_back ((char) (10.0 * std::log10 (e / N + 1e-20) > -60.0));
    }
    // means over active frames
    std::array<double, kBands> acc {}; double lowM = 0, lowS = 0, wideM = 0, wideS = 0;
    for (size_t f = 0; f < F.frames.size(); ++f)
    {
        if (! F.active[f]) continue;
        ++F.activeFrames;
        for (int b = 0; b < kBands; ++b)
        {
            acc[(size_t) b] += F.frames[f][(size_t) b];
            const float c = centres()[(size_t) b];
            if (c <= 120) { lowM += F.frames[f][(size_t) b]; lowS += F.sideFrames[f][(size_t) b]; }
            if (c >= 300 && c <= 8000) { wideM += F.frames[f][(size_t) b]; wideS += F.sideFrames[f][(size_t) b]; }
        }
    }
    double ref = 0; int nRef = 0;
    for (int b = 0; b < kBands; ++b)
    {
        F.meanDb[(size_t) b] = db (acc[(size_t) b] / std::max (1, F.activeFrames));
        if (centres()[(size_t) b] >= 100 && centres()[(size_t) b] <= 10000) { ref += acc[(size_t) b] / std::max (1, F.activeFrames); ++nRef; }
    }
    const float refDb = db (ref / std::max (1, nRef));
    for (int b = 0; b < kBands; ++b) F.shape[(size_t) b] = F.meanDb[(size_t) b] - refDb;
    F.lowSideDb = std::max (-40.0f, db (lowS / std::max (1e-20, lowM)));
    F.widthDb = std::max (-40.0f, db (wideS / std::max (1e-20, wideM)));
    // loudness + peak
    gm::Loudness ld; ld.prepare (sr); ld.startIntegrating();
    float pk = 0;
    for (int i = 0; i < len; ++i) { ld.push (L[i], R[i]); pk = std::max (pk, std::max (std::abs (L[i]), std::abs (R[i]))); }
    double act = 0;
    F.lufs = (float) ld.integrated (&act);
    F.peakDb = gm::gainToDb (pk);
    F.plr = F.peakDb - F.lufs;
    F.seconds = len / sr;
    return F;
}

/** A reference track, analysed once when you load it. */
struct Reference
{
    juce::String name, path;
    Features f;
    bool ok = false;
};

inline Reference loadReference (const juce::File& file)
{
    Reference r; r.name = file.getFileNameWithoutExtension(); r.path = file.getFullPathName();
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> rd (fm.createReaderFor (file));
    if (rd == nullptr) return r;
    const int len = (int) std::min<juce::int64> (rd->lengthInSamples, (juce::int64) (rd->sampleRate * 600));
    juce::AudioBuffer<float> b (2, len);
    rd->read (&b, 0, len, 0, true, true);
    if (rd->numChannels == 1) b.copyFrom (1, 0, b, 0, 0, len);
    r.f = analyse (b, rd->sampleRate);
    // keep the per-frame data out of memory: references only need the averages
    r.f.frames.clear(); r.f.sideFrames.clear(); r.f.active.clear();
    r.ok = r.f.activeFrames > 0;
    return r;
}

/** Several references averaged into one target. */
inline Features combine (const std::vector<Reference>& refs)
{
    Features t; int n = 0;
    Bands s {}; float lufs = 0, w = 0, ls = 0, plr = 0;
    for (auto& r : refs) if (r.ok)
    {
        for (int b = 0; b < kBands; ++b) s[(size_t) b] += r.f.shape[(size_t) b];
        lufs += r.f.lufs; w += r.f.widthDb; ls += r.f.lowSideDb; plr += r.f.plr; ++n;
    }
    if (n == 0) return t;
    for (int b = 0; b < kBands; ++b) t.shape[(size_t) b] = s[(size_t) b] / n;
    t.lufs = lufs / n; t.widthDb = w / n; t.lowSideDb = ls / n; t.plr = plr / n; t.activeFrames = 1;
    return t;
}

// ------------------------------------------------------------------ what one track looks like to ASSIST
struct Track
{
    int slot = -1;
    juce::String name, role, category;
    bool master = false, allow = true, sidechainActive = false;
    float roleTarget = -23;
    std::map<juce::String, float> params;   // current values of the knobs ASSIST may touch
    Features f;
    Features in;                             // master only: the mix coming in
    float p (const char* id, float def = 0) const { auto it = params.find (id); return it == params.end() ? def : it->second; }
    bool isBus() const { return role.contains ("Bus"); }
};

struct Change { juce::String id; float value; bool relative = false; };   // relative: added to the knob's value when applied
struct Proposal
{
    int slot = -1;
    juce::String track, area, title, why;
    std::vector<Change> changes;
    bool selected = true;
    bool runMasterAutoLevel = false;
    bool applied = false;
    int priority = 50;   // lower = more important
};
struct Score { juce::String name; int value = 0; juce::String text; };
struct Report
{
    std::vector<Proposal> proposals;
    juce::StringArray notes;
    std::vector<Score> scores;
    Bands mixShape {}, targetShape {};
    juce::String targetName;
    float mixLufs = -100, targetLufs = -100;
    int tracks = 0;
    bool haveMix = false;
};

/** Hands out ASSIST fix bands for one track. A move near a band that was already set before this analysis adds to it
    (so re-analysing refines your fixes). Otherwise each move gets its own free band, so un-ticking one proposal never
    changes what another one does. */
struct BandPlanner
{
    struct B { float f, g, q; bool touched; };
    std::map<int, std::array<B, 3>> state;
    std::array<B, 3>& of (const Track& t)
    {
        auto it = state.find (t.slot);
        if (it == state.end())
        {
            std::array<B, 3> a;
            for (int k = 0; k < 3; ++k)
            {
                const juce::String n = "a" + juce::String (k + 1);
                a[(size_t) k] = { t.p ((n + "_f").toRawUTF8(), 1000), t.p ((n + "_g").toRawUTF8(), 0), t.p ((n + "_q").toRawUTF8(), 1), false };
            }
            it = state.emplace (t.slot, a).first;
        }
        return it->second;
    }
    std::vector<Change> move (const Track& t, float f, float gainDelta, float q)
    {
        auto& a = of (t);
        auto near = [f] (const B& b) { return std::abs (std::log2 (b.f / f)) < 0.34f; };
        int k = -1;
        for (int i = 0; i < 3 && k < 0; ++i) if (! a[(size_t) i].touched && a[(size_t) i].g != 0 && near (a[(size_t) i])) k = i;          // refine an old fix
        for (int i = 0; i < 3 && k < 0; ++i) if (! a[(size_t) i].touched && a[(size_t) i].g == 0) k = i;                                  // free band
        if (k < 0) // replace the weakest old fix
        {
            for (int i = 0; i < 3; ++i) if (! a[(size_t) i].touched && (k < 0 || std::abs (a[(size_t) i].g) < std::abs (a[(size_t) k].g))) k = i;
            if (k >= 0) a[(size_t) k].g = 0;
        }
        if (k < 0) { k = 0; for (int i = 1; i < 3; ++i) if (std::abs (std::log2 (a[(size_t) i].f / f)) < std::abs (std::log2 (a[(size_t) k].f / f))) k = i; } // all used now: share the closest
        auto& b = a[(size_t) k];
        if (b.g == 0) { b.f = f; b.q = q; }
        const float ng = juce::jlimit (-6.0f, 6.0f, b.g + gainDelta);
        if (std::abs (ng - b.g) < 0.25f && b.g != 0) return {};   // already as far as ASSIST will push this band
        b.g = ng;
        b.touched = true;
        const juce::String n = "a" + juce::String (k + 1);
        return { { n + "_f", b.f }, { n + "_g", std::round (b.g * 10) / 10 }, { n + "_q", b.q } };
    }
};

inline float bandSum (const Bands& x, float loHz, float hiHz)
{
    float s = 0; for (int b = 0; b < kBands; ++b) if (centres()[(size_t) b] >= loHz && centres()[(size_t) b] <= hiHz) s += x[(size_t) b];
    return s;
}
inline int peakBand (const Bands& meanDb, float loHz, float hiHz)
{
    int best = -1;
    for (int b = 0; b < kBands; ++b)
        if (centres()[(size_t) b] >= loHz && centres()[(size_t) b] <= hiHz && (best < 0 || meanDb[(size_t) b] > meanDb[(size_t) best])) best = b;
    return best;
}

/** The whole diagnosis. `targetIn` = combined references (activeFrames 0 = none loaded, use the built-in curve). */
inline Report diagnose (const std::vector<Track>& tracks, const Features& targetIn, const juce::String& targetName)
{
    Report rep;
    BandPlanner planner;
    const Track* master = nullptr;
    const Track* kick = nullptr;
    const Track* lead = nullptr;
    std::vector<const Track*> lows, live;
    for (auto& t : tracks)
    {
        if (t.master) { master = &t; continue; }
        if (t.f.activeFrames < 10) { rep.notes.add (t.name + " wasn't playing during the analysis, so it was skipped."); continue; }
        live.push_back (&t);
        if (t.role == "Kick" && kick == nullptr) kick = &t;
        if (t.role == "808" || t.role == "Bass") lows.push_back (&t);
        if (t.role == "Lead Vocal" && lead == nullptr) lead = &t;
    }
    rep.tracks = (int) live.size() + (master != nullptr ? 1 : 0);
    auto add = [&rep] (const Track& t, juce::String area, juce::String title, juce::String why, std::vector<Change> ch, int prio, bool sel = true)
    {
        if (! t.allow) { rep.notes.add (t.name + " is locked, so ASSIST left it alone: " + title); return; }
        if (ch.empty()) { rep.notes.add (t.name + ": " + title.upToFirstOccurrenceOf (":", false, false) + " is still needed, but its ASSIST fix is already at the 6 dB limit. Fix it at the source (the sound, the arrangement or the take)."); return; }
        Proposal p; p.slot = t.slot; p.track = t.name; p.area = area; p.title = title; p.why = why; p.changes = std::move (ch); p.priority = prio; p.selected = sel;
        rep.proposals.push_back (std::move (p));
    };
    auto frames = [] (const Track& t) { return std::min (t.f.frames.size(), t.f.active.size()); };

    // ---------------------------------------------------------- 1. kick vs 808 / bass in the low end
    int lowScore = 100;
    if (kick != nullptr)
        for (auto* lo : lows)
        {
            // during the kick's hits, how much of the low end (35-130 Hz) belongs to the 808 instead of the kick?
            const size_t n = std::min (frames (*kick), frames (*lo));
            std::vector<float> ek (n), eb (n);
            for (size_t f = 0; f < n; ++f)
            {
                ek[f] = bandSum (kick->f.frames[f], 35, 130);
                eb[f] = bandSum (lo->f.frames[f], 35, 130);
            }
            std::vector<float> sorted (ek); std::sort (sorted.begin(), sorted.end());
            const float hitLevel = sorted.empty() ? 0 : 0.3f * sorted[sorted.size() * 9 / 10];
            double share = 0; int hits = 0;
            for (size_t f = 0; f < n; ++f)
                if (ek[f] > hitLevel && ek[f] > 0) { share += eb[f] / (ek[f] + eb[f]); ++hits; }
            if (hits < 4) continue;
            const double ratio = share / hits;
            lowScore = std::min (lowScore, juce::jlimit (0, 100, (int) std::round (100 - std::max (0.0, ratio - 0.1) * 180)));
            if (ratio < 0.2) continue;
            const int kb = peakBand (kick->f.meanDb, 40, 125);
            const float kf = kb >= 0 ? centres()[(size_t) kb] : 60.0f;
            const bool linked = lo->p ("duck_on") > 0.5f && (lo->p ("duck_src") > 0.5f || lo->sidechainActive);
            const float depth = juce::jlimit (3.0f, 8.0f, (float) std::round (2.0 + ratio * 10.0));
            const juce::String why = "When the " + kick->name + " hits, " + juce::String (juce::roundToInt (ratio * 100)) + "% of the low end (around " + hzText (kf)
                                     + ") is still the " + lo->name + ", so they blur into one boomy hit instead of a punch.";
            if (! linked)
                add (*lo, "LOW END", "Duck the " + lo->name + " " + juce::String (depth, 0) + " dB every time the " + kick->name + " hits",
                     why + " Linked duck: no sidechain routing needed.",
                     { { "duck_on", 1 }, { "duck_src", 1 }, { "duck_amt", depth }, { "duck_rel", 90 } }, 10);
            else if (ratio > 0.3 && lo->p ("duck_amt", 4) < 10)
                add (*lo, "LOW END", "Duck deeper: " + juce::String (lo->p ("duck_amt", 4), 0) + " dB -> " + juce::String (std::min (10.0f, lo->p ("duck_amt", 4) + 2), 0) + " dB",
                     why, { { "duck_amt", 2.0f, true } }, 12);
            // optional: carve a little room at the kick's note
            if (kb >= 0 && lo->f.meanDb[(size_t) kb] > lo->f.meanDb[(size_t) peakBand (lo->f.meanDb, 30, 200)] - 6)
                add (*lo, "LOW END", "Cut " + lo->name + " -2.5 dB at " + hzText (kf) + " (Q 2) to give the kick its own note",
                     "Static alternative to ducking: the kick's punch sits at " + hzText (kf) + ".", planner.move (*lo, kf, -2.5f, 2.0f), 30, false);
        }

    // ---------------------------------------------------------- 2. vocal clarity
    int vocalScore = -1;
    if (lead != nullptr)
    {
        const size_t n = frames (*lead);
        double vMean = 0; int vN = 0;
        for (size_t f = 0; f < n; ++f) if (lead->f.active[f]) { vMean += bandSum (lead->f.frames[f], 1600, 5000); ++vN; }
        vMean /= std::max (1, vN);
        std::map<const Track*, double> comp;
        double vocal = 0, others = 0;
        for (size_t f = 0; f < n; ++f)
        {
            const float v = bandSum (lead->f.frames[f], 1600, 5000);
            if (v < vMean * 0.1) continue; // only while singing
            vocal += v;
            for (auto* t : live)
            {
                if (t == lead || t->isBus() || t->category == "Vocals" || f >= frames (*t)) continue;
                const float o = bandSum (t->f.frames[f], 1600, 5000);
                comp[t] += o; others += o;
            }
        }
        if (vocal > 0)
        {
            const float snr = db (vocal / std::max (1e-20, others));
            vocalScore = juce::jlimit (0, 100, (int) std::round (50 + snr * 7));
            const int pb = peakBand (lead->f.meanDb, 2000, 4000);
            const float pf = pb >= 0 ? centres()[(size_t) pb] : 3150.0f;
            if (snr < 3.0f)
            {
                const float boost = juce::jlimit (1.0f, 3.0f, (4.0f - snr) * 0.5f);
                add (*lead, "VOCAL", "Bring the vocal forward: +" + juce::String (boost, 1) + " dB at " + hzText (pf) + " (Q 1)",
                     "In the 1.6-5 kHz range where words are heard, the vocal is only " + juce::String (snr, 1) + " dB above the beat (aim for 4+ dB).",
                     planner.move (*lead, pf, boost, 1.0f), 15);
                std::vector<std::pair<double, const Track*>> list;
                for (auto& [t, e] : comp) list.push_back ({ e, t });
                std::sort (list.begin(), list.end(), [] (auto& a, auto& b) { return a.first > b.first; });
                for (size_t i = 0; i < std::min<size_t> (2, list.size()); ++i)
                {
                    if (list[i].first < others * 0.2) break;
                    const float cut = juce::jlimit (1.5f, 3.0f, (4.0f - snr) * 0.6f);
                    add (*list[i].second, "VOCAL", "Make room for the vocal: " + list[i].second->name + " -" + juce::String (cut, 1) + " dB at " + hzText (pf) + " (Q 1.2)",
                         list[i].second->name + " is " + juce::String (juce::roundToInt (100 * list[i].first / std::max (1e-20, others))) + "% of what covers the vocal while it's singing.",
                         planner.move (*list[i].second, pf, -cut, 1.2f), 16);
                }
                if (snr < -2.0f)
                    add (*lead, "VOCAL", "Turn the vocal up 1.5 dB", "It's buried even after the EQ moves.", { { "out", 1.5f, true } }, 17);
            }
            else if (snr > 14.0f)
                add (*lead, "VOCAL", "Vocal sits a bit on top: -1.5 dB", "The vocal is " + juce::String (snr, 1) + " dB over the beat in the presence range; it can feel disconnected from the music.",
                     { { "out", -1.5f, true } }, 40, false);
            // sibilance: how often the 5-10 kHz band spikes against the body of the voice
            std::vector<float> ratios;
            for (size_t f = 0; f < n; ++f)
            {
                const float body = bandSum (lead->f.frames[f], 200, 4000), sib = bandSum (lead->f.frames[f], 5000, 10000);
                if (body + sib > vMean * 0.2) ratios.push_back (db (sib / std::max (1e-20f, body)));
            }
            if (ratios.size() > 20)
            {
                std::sort (ratios.begin(), ratios.end());
                const float p95 = ratios[ratios.size() * 95 / 100];
                if (p95 > -5.0f && ! (lead->p ("ds_on") > 0.5f && lead->p ("ds_amt", 50) >= 85.0f))
                {
                    const float amt = std::min (90.0f, std::max (lead->p ("ds_amt", 50), 50.0f) + 15.0f);
                    add (*lead, "VOCAL", "Tame the S's: de-esser " + juce::String (juce::roundToInt (lead->p ("ds_on") > 0.5f ? lead->p ("ds_amt", 50) : 0)) + "% -> " + juce::String (juce::roundToInt (amt)) + "%",
                         "The loudest S / T sounds reach " + juce::String (p95, 1) + " dB against the body of the voice (harsh above about -5 dB).",
                         { { "ds_on", 1 }, { "ds_amt", amt } }, 20);
                }
            }
        }
    }

    // ---------------------------------------------------------- 3. channel levels vs their targets
    int balanceOk = 0, balanceN = 0;
    for (auto* t : live)
    {
        if (t->role.startsWith ("Blank") || t->isBus()) continue;
        ++balanceN;
        const float diff = t->roleTarget - t->f.lufs;
        if (std::abs (diff) <= 2.0f) { ++balanceOk; continue; }
        const float nv = juce::jlimit (-24.0f, 24.0f, t->p ("out") + diff);
        add (*t, "LEVELS", t->name + " is " + juce::String (std::abs (diff), 1) + " dB too " + (diff > 0 ? "quiet" : "loud") + ": output " + juce::String (t->p ("out"), 1) + " -> " + juce::String (nv, 1) + " dB",
             "Measured " + juce::String (t->f.lufs, 1) + " LUFS; GhostMix's balance target for " + t->role + " is " + juce::String (t->roleTarget, 1) + " LUFS.",
             { { "out", std::round (diff * 10) / 10, true } }, 25);
    }

    // ---------------------------------------------------------- 4. the whole mix vs the reference
    const Track* mixT = master;
    Features mix;
    if (master != nullptr && master->in.activeFrames > 0) mix = master->in;
    else if (! live.empty())
    {
        // no master GhostMix: approximate the mix as the power sum of the tracks
        mix.activeFrames = 1;
        Bands acc {};
        for (auto* t : live) if (! t->isBus()) for (int b = 0; b < kBands; ++b) acc[(size_t) b] += std::pow (10.0f, t->f.meanDb[(size_t) b] / 10.0f);
        double ref = 0; int nr = 0;
        for (int b = 0; b < kBands; ++b) { mix.meanDb[(size_t) b] = db (acc[(size_t) b]); if (centres()[(size_t) b] >= 100 && centres()[(size_t) b] <= 10000) { ref += acc[(size_t) b]; ++nr; } }
        for (int b = 0; b < kBands; ++b) mix.shape[(size_t) b] = mix.meanDb[(size_t) b] - db (ref / std::max (1, nr));
        rep.notes.add ("Put GhostMix (Master preset) on your master for the full analysis: loudness, low-end mono, width and master EQ.");
    }
    const bool haveRef = targetIn.activeFrames > 0;
    const Bands target = haveRef ? targetIn.shape : builtinTarget();
    rep.targetName = haveRef ? targetName : juce::String ("built-in rap / trap balance");
    if (mix.activeFrames > 0)
    {
        rep.haveMix = true;
        // normalise the built-in curve the same way as measured shapes
        Bands tgt = target;
        if (! haveRef)
        {
            double ref = 0; int nr = 0;
            for (int b = 0; b < kBands; ++b) if (centres()[(size_t) b] >= 100 && centres()[(size_t) b] <= 10000) { ref += std::pow (10.0, tgt[(size_t) b] / 10.0); ++nr; }
            const float off = db (ref / nr);
            for (auto& v : tgt) v -= off;
        }
        rep.mixShape = mix.shape; rep.targetShape = tgt;
        rep.mixLufs = master != nullptr ? master->f.lufs : -100; rep.targetLufs = haveRef ? targetIn.lufs : -100;
        Bands diff {};
        for (int b = 0; b < kBands; ++b) diff[(size_t) b] = tgt[(size_t) b] - mix.shape[(size_t) b];
        Bands sm {};
        for (int b = 0; b < kBands; ++b) { float s = 0; int c = 0; for (int d = -1; d <= 1; ++d) if (b + d >= 0 && b + d < kBands) { s += diff[(size_t) (b + d)]; ++c; } sm[(size_t) b] = s / c; }
        const float tol = haveRef ? 1.5f : 3.0f, maxMove = haveRef ? 3.0f : 2.0f;
        double rms = 0; int nr = 0;
        for (int b = 1; b < kBands - 1; ++b) { rms += sm[(size_t) b] * sm[(size_t) b]; ++nr; }
        const float rmsDb = (float) std::sqrt (rms / nr);
        rep.scores.push_back ({ "Tonal balance", juce::jlimit (0, 100, (int) std::round (100 - std::max (0.0f, rmsDb - tol * 0.5f) * 18)),
                                "vs " + rep.targetName + ": average gap " + juce::String (rmsDb, 1) + " dB" });
        // up to three biggest gaps, at least 2/3 octave apart
        std::vector<int> picks;
        for (int it = 0; it < 3; ++it)
        {
            int best = -1;
            for (int b = 1; b < kBands - 1; ++b)
            {
                bool far = true; for (int p : picks) if (std::abs (p - b) < 2) far = false;
                if (far && std::abs (sm[(size_t) b]) > tol && (best < 0 || std::abs (sm[(size_t) b]) > std::abs (sm[(size_t) best]))) best = b;
            }
            if (best < 0) break;
            picks.push_back (best);
        }
        for (int b : picks)
        {
            const float f = centres()[(size_t) b], g = juce::jlimit (-maxMove, maxMove, sm[(size_t) b] * 0.7f);
            const juce::String how = sm[(size_t) b] > 0 ? "lighter" : "heavier";
            // too much of something: fix it at the source if one track makes most of it
            if (g < 0)
            {
                const Track* top = nullptr; double topE = 0, all = 0;
                for (auto* t : live)
                {
                    if (t->isBus()) continue;
                    const double e = std::pow (10.0, t->f.meanDb[(size_t) b] / 10.0);
                    all += e; if (e > topE) { topE = e; top = t; }
                }
                if (top != nullptr && topE > all * 0.45 && top != lead)
                {
                    add (*top, "TONE", "Too much " + hzText (f) + " in the mix, mostly from " + top->name + ": " + juce::String (g, 1) + " dB at " + hzText (f),
                         "Your mix is " + juce::String (-sm[(size_t) b], 1) + " dB " + how + " than " + rep.targetName + " around " + hzText (f) + ", and "
                             + top->name + " makes " + juce::String (juce::roundToInt (100 * topE / all)) + "% of it.",
                         planner.move (*top, f, g, 1.2f), 22);
                    continue;
                }
            }
            if (mixT != nullptr)
                add (*mixT, "TONE", "Master EQ: " + juce::String (g > 0 ? "+" : "") + juce::String (g, 1) + " dB at " + hzText (f),
                     "Your mix is " + juce::String (std::abs (sm[(size_t) b]), 1) + " dB " + how + " than " + rep.targetName + " around " + hzText (f) + ".",
                     planner.move (*mixT, f, g, (f < 80 || f > 8000) ? 0.8f : 1.0f), 24);
        }
    }

    // ---------------------------------------------------------- 5. master: loudness, low-end mono, width
    if (master != nullptr)
    {
        const float curTarget = master->p ("lim_target", -11);
        if (haveRef)
        {
            const float want = juce::jlimit (-16.0f, -6.0f, std::round (targetIn.lufs * 2) / 2);
            if (std::abs (want - curTarget) >= 0.5f)
            {
                add (*master, "LOUDNESS", "Master target " + juce::String (curTarget, 1) + " -> " + juce::String (want, 1) + " LUFS (to match " + rep.targetName + ")",
                     "Your references average " + juce::String (targetIn.lufs, 1) + " LUFS. Applying this also re-runs Auto Level on the master, so play the loudest part.",
                     { { "lim_target", want } }, 26);
                if (! rep.proposals.empty() && rep.proposals.back().area == "LOUDNESS") rep.proposals.back().runMasterAutoLevel = true;
            }
            const float d = master->f.lufs - targetIn.lufs;
            rep.scores.push_back ({ "Loudness", juce::jlimit (0, 100, (int) std::round (100 - std::abs (d) * 15)), "Mix " + juce::String (master->f.lufs, 1) + " LUFS, references " + juce::String (targetIn.lufs, 1) });
        }
        else
            rep.scores.push_back ({ "Loudness", juce::jlimit (0, 100, (int) std::round (100 - std::abs (master->f.lufs - curTarget) * 15)), "Mix " + juce::String (master->f.lufs, 1) + " LUFS, target " + juce::String (curTarget, 1) });
        const Features& in = master->in.activeFrames > 0 ? master->in : master->f;
        if (in.lowSideDb > -15.0f && master->p ("mono_bass") < 1.5f)
            add (*master, "LOW END", "Make the bass mono below 120 Hz",
                 "There's stereo bass in your mix (side only " + juce::String (-in.lowSideDb, 0) + " dB under the middle). It weakens the low end on club systems and mono speakers.",
                 { { "mono_bass", 2 } }, 18);
        lowScore = std::min (lowScore, in.lowSideDb > -15.0f ? 60 : 100);
        if (haveRef)
        {
            const float wd = in.widthDb - targetIn.widthDb;
            const float w = master->p ("width", 100);
            if (wd < -3.0f && w < 140)
                add (*master, "WIDTH", "Widen the master: " + juce::String (juce::roundToInt (w)) + "% -> " + juce::String (juce::roundToInt (std::min (140.0f, w + 15))) + "%",
                     "Your mix is " + juce::String (-wd, 1) + " dB narrower than " + rep.targetName + ".", { { "width", std::min (140.0f, w + 15) } }, 35);
            else if (wd > 4.0f && w > 70)
                add (*master, "WIDTH", "Narrow the master a little: " + juce::String (juce::roundToInt (w)) + "% -> " + juce::String (juce::roundToInt (w - 10)) + "%",
                     "Your mix is " + juce::String (wd, 1) + " dB wider than " + rep.targetName + "; it can sound hollow in mono.", { { "width", w - 10 } }, 35);
        }
    }
    rep.scores.push_back ({ "Low end", lowScore, kick != nullptr && ! lows.empty() ? "kick vs bass overlap + mono bass" : "mono bass check" });
    if (vocalScore >= 0) rep.scores.push_back ({ "Vocal clarity", vocalScore, "lead vocal vs the beat in the presence range" });
    if (balanceN > 0) rep.scores.push_back ({ "Balance", balanceN == 0 ? 100 : 100 * balanceOk / balanceN, juce::String (balanceOk) + " of " + juce::String (balanceN) + " tracks within 2 dB of their target" });
    std::stable_sort (rep.proposals.begin(), rep.proposals.end(), [] (const Proposal& a, const Proposal& b) { return a.priority < b.priority; });
    if (rep.proposals.empty()) rep.notes.insert (0, "Nothing big to fix. This mix is close to " + rep.targetName + ".");
    return rep;
}

/** Song energy map: short-term loudness over the whole song -> does the hook lift? */
struct EnergyReport { float liftDb = 0; bool ok = true; juce::String text; };
inline EnergyReport energyMap (const std::vector<float>& st)
{
    EnergyReport r;
    std::vector<float> v; for (float x : st) if (x > -60) v.push_back (x);
    if (v.size() < 60) { r.text = "Play at least 30 seconds of the song for the energy map."; return r; }
    // smooth over ~4 s (values come every 0.5 s)
    std::vector<float> s (v.size());
    for (size_t i = 0; i < v.size(); ++i) { float a = 0; int c = 0; for (int d = -4; d <= 4; ++d) { const long j = (long) i + d; if (j >= 0 && j < (long) v.size()) { a += v[(size_t) j]; ++c; } } s[i] = a / c; }
    std::vector<float> sorted (s); std::sort (sorted.begin(), sorted.end());
    const float med = sorted[sorted.size() / 2], top = sorted[sorted.size() * 85 / 100];
    r.liftDb = top - med;
    r.ok = r.liftDb >= 1.0f;
    r.text = r.ok ? "Your loudest sections (likely the hooks) lift " + juce::String (r.liftDb, 1) + " dB over the rest. Good contrast."
                  : "Your loudest sections only lift " + juce::String (r.liftDb, 1) + " dB over the rest, so the hook may not hit harder than the verse. "
                    "Try adding a layer on the hook (backing vocals, open hats, a pad), widening the backs, or pulling something out of the verse.";
    return r;
}
} // namespace gm::assist
