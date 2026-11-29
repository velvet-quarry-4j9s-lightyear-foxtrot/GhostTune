#pragma once
// GhostDub note engine: turns the pitch stream into clean MIDI notes (key lock, stability, speed, velocity, bends),
// maps sung notes to chords, and finds the key you're humming in.
#include "Pitch.h"
#include "../../GhostChords/Source/Theory.h"
#include <array>
#include <deque>

namespace gdb
{
struct Scale { const char* name; std::vector<int> steps; int chordScale; }; // chordScale = gc::scales() index used for chords
inline const std::vector<Scale>& scales()
{
    static const std::vector<Scale> s = {
        { "Major", { 0, 2, 4, 5, 7, 9, 11 }, gc::Major },
        { "Minor", { 0, 2, 3, 5, 7, 8, 10 }, gc::Minor },
        { "Dorian", { 0, 2, 3, 5, 7, 9, 10 }, gc::Dorian },
        { "Phrygian", { 0, 1, 3, 5, 7, 8, 10 }, gc::Phrygian },
        { "Lydian", { 0, 2, 4, 6, 7, 9, 11 }, gc::Lydian },
        { "Mixolydian", { 0, 2, 4, 5, 7, 9, 10 }, gc::Mixolydian },
        { "Harmonic Minor", { 0, 2, 3, 5, 7, 8, 11 }, gc::HarmonicMinor },
        { "Major Pentatonic", { 0, 2, 4, 7, 9 }, gc::Major },
        { "Minor Pentatonic", { 0, 3, 5, 7, 10 }, gc::Minor },
        { "Blues", { 0, 3, 5, 6, 7, 10 }, gc::Minor },
        { "Chromatic", { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 }, gc::Major },
    };
    return s;
}
inline juce::StringArray scaleNames() { juce::StringArray a; for (auto& s : scales()) a.add (s.name); return a; }
inline bool inScale (int pc, int key, int scale)
{
    const int rel = ((pc - key) % 12 + 12) % 12;
    for (int st : scales()[(size_t) scale].steps) if (st == rel) return true;
    return false;
}

struct NoteParams
{
    float gateDb = -45;
    int key = 0, scale = 1;
    bool lock = true;
    float stability = 0.5f;   // 0..1: how far you have to move before it switches notes
    float speedMs = 25;       // how long a new pitch must hold before it fires (lower = faster, higher = cleaner)
    int octave = 0, transpose = 0;
    float velSens = 0.7f;
    bool bend = false; int bendRange = 2;
    bool legato = false;
    float minClarity = 0.6f;
};

/** Output events from the trackers (sample offset within the current block). */
struct Ev { int offset; int type; int note; int value; float lateMs = 0; }; // lateMs: how long ago it really happened (for recordings) // type 0 note-on (value = vel), 1 note-off, 2 pitch bend (value 0..16383), 3 CC (note = cc#)

class NoteTracker
{
public:
    void reset() { cur = -1; curRaw = -1; cand = -1; candHops = 0; gateOpen = false; closedHops = 0; unvoicedHops = 0; hist.clear(); lastBend = 8192; }
    int current() const { return cur; }
    float smoothed() const { return smooth; }

    /** Quantise a fractional MIDI pitch into the key (or chromatic), favouring the note we're already on. */
    int quantise (float m, const NoteParams& p) const
    {
        if (! p.lock || p.scale == (int) scales().size() - 1) return (int) std::lround (m);
        int best = (int) std::lround (m); float bestD = 99;
        for (int n = (int) std::floor (m) - 2; n <= (int) std::ceil (m) + 2; ++n)
        {
            if (! inScale (n % 12, p.key, p.scale)) continue;
            float dd = std::abs (m - (float) n);
            // stay on the current note unless another key note is clearly closer (stops F/G flicker when
            // someone sings an out-of-key F# with vibrato in C major)
            if (n == curRaw) dd -= 0.1f + 0.4f * p.stability;
            if (dd < bestD) { bestD = dd; best = n; }
        }
        return best;
    }

    void process (const PitchFrame& f, int offset, double hopMs, const NoteParams& p, std::vector<Ev>& out)
    {
        // gate with hysteresis
        if (f.rmsDb > p.gateDb) { if (! gateOpen) sinceOpen = 0; gateOpen = true; closedHops = 0; }
        else if (f.rmsDb < p.gateDb - 4.0f && ++closedHops * hopMs > 25) gateOpen = false;
        ++sinceOpen;
        const bool voiced = f.midi > 0 && f.clarity >= p.minClarity && gateOpen;
        if (voiced)
        {
            unvoicedHops = 0;
            hist.push_back (f.midi);
            if (hist.size() > 5) hist.pop_front();
            std::vector<float> h (hist.begin(), hist.end());
            std::nth_element (h.begin(), h.begin() + (long) h.size() / 2, h.end());
            smooth = h[h.size() / 2];
        }
        else if (++unvoicedHops * hopMs > 60 || ! gateOpen)
        {
            if (cur >= 0) { out.push_back ({ offset, 1, cur, 0, (float) ((gateOpen ? unvoicedHops : closedHops) * hopMs) }); cur = -1; curRaw = -1; }
            cand = -1; candHops = 0; hist.clear();
            return;
        }
        if (! voiced) return;

        // keep the current note while we're near it (stability = hysteresis)
        if (cur >= 0 && std::abs (smooth - (float) curRaw) < 0.5f + 0.4f * p.stability)
        {
            cand = -1; candHops = 0;
            sendBend (offset, p, out);
            return;
        }
        const int q = quantise (smooth, p);
        if (q == curRaw && cur >= 0) { sendBend (offset, p, out); return; }
        if (q != cand) { cand = q; candHops = 0; candLevel = f.rmsDb; }
        candLevel = std::max (candLevel, f.rmsDb);
        ++candHops;
        // the first note of a phrase fires sooner: its pitch already passed the onset octave check in the tracker
        const double need = cur < 0 ? std::max (8.0, p.speedMs * 0.4) : p.speedMs;
        if (candHops * hopMs >= need)
        {
            const int outNote = juce::jlimit (0, 127, cand + 12 * p.octave + p.transpose);
            // when did this note really start? first note of a phrase: when the voice came in; a note change:
            // when the new pitch first appeared (plus the median filter's delay)
            const float late = (float) (cur < 0 && sinceOpen * hopMs < 200 ? sinceOpen * hopMs : (candHops + 2) * hopMs);
            const float over = juce::jlimit (0.0f, 1.0f, (candLevel - p.gateDb) / 30.0f);
            const int vel = juce::jlimit (1, 127, (int) std::round (127.0f * ((1.0f - p.velSens) * 0.8f + p.velSens * (0.25f + 0.75f * over))));
            if (cur >= 0 && ! p.legato) out.push_back ({ offset, 1, cur, 0, late });
            if (p.bend) { lastBend = 8192; out.push_back ({ offset, 2, 0, 8192, late }); }
            out.push_back ({ offset, 0, outNote, vel, late });
            if (cur >= 0 && p.legato) out.push_back ({ offset, 1, cur, 0, late * 0.5f }); // overlap so mono synths glide
            cur = outNote; curRaw = cand;
            cand = -1; candHops = 0;
        }
    }

    void allOff (int offset, std::vector<Ev>& out) { if (cur >= 0) out.push_back ({ offset, 1, cur, 0 }); cur = -1; curRaw = -1; }

private:
    void sendBend (int offset, const NoteParams& p, std::vector<Ev>& out)
    {
        if (! p.bend || cur < 0) return;
        const float semis = juce::jlimit (-(float) p.bendRange, (float) p.bendRange, smooth - (float) curRaw);
        const int v = juce::jlimit (0, 16383, 8192 + (int) std::round (semis / (float) p.bendRange * 8191.0f));
        if (std::abs (v - lastBend) > 40) { out.push_back ({ offset, 2, 0, v }); lastBend = v; }
    }

    int cur = -1, curRaw = -1, cand = -1, candHops = 0, closedHops = 0, unvoicedHops = 0, lastBend = 8192, sinceOpen = 0;
    float candLevel = -100, smooth = 0;
    bool gateOpen = false;
    std::deque<float> hist;
};

// ================================================================================================ chords
inline const juce::StringArray& chordTypeNames()
{
    static const juce::StringArray n { "Triads (in key)", "7ths (in key)", "9ths (in key)", "Power chords", "Sus2", "Sus4", "Always major", "Always minor", "Custom per degree" };
    return n;
}
inline const juce::StringArray& paletteNames()
{
    static const juce::StringArray n { "In key", "Major", "Minor", "maj7", "m7", "7", "m9", "maj9", "sus2", "sus4", "add9", "dim", "5 (power)" };
    return n;
}
inline int paletteQuality (int i) // -1 = diatonic
{
    static const char* ids[] = { "", "maj", "m", "maj7", "m7", "7", "m9", "maj9", "sus2", "sus4", "add9", "dim", "5" };
    return i <= 0 ? -1 : gc::qualityIndex (ids[juce::jlimit (1, 12, i)]);
}

struct ChordParams
{
    int type = 0, voicing = gc::VSmooth, octave = 0, bass = 1; // bass: 0 off, 1 one octave down, 2 two octaves down
    float strumMs = 0; bool strumDown = false; bool melodyTop = false;
    std::array<int, 7> palette { 0, 0, 0, 0, 0, 0, 0 };
};

/** Chord (MIDI notes, low to high) for a sung note in a key. */
inline std::vector<int> chordFor (int sung, int key, int scale, const ChordParams& cp, std::vector<int>& prevVoicing)
{
    const int pc = ((sung % 12) + 12) % 12;
    const int rel = ((pc - key) % 12 + 12) % 12;
    const auto& sc = scales()[(size_t) scale];
    const int cs = sc.chordScale;
    // which degree of the (7-note) chord scale is this?
    int degree = -1;
    for (int d = 0; d < 7; ++d) if (gc::scales()[(size_t) cs].steps[d] == rel) degree = d;
    gc::Chord ch { rel, 0 };
    auto diat = [&] (bool sev) { return degree >= 0 ? gc::diatonic (cs, degree, sev) : gc::Chord { rel, 0 }; };
    switch (cp.type)
    {
        case 0: ch = diat (false); break;
        case 1: ch = diat (true); break;
        case 2:
        {
            ch = diat (true);
            const std::string id = gc::qualities()[(size_t) ch.q].id;
            if (id == "maj7") ch.q = gc::qualityIndex ("maj9");
            else if (id == "m7") ch.q = gc::qualityIndex ("m9");
            else if (id == "7") ch.q = gc::qualityIndex ("9");
            break;
        }
        case 3: ch = { rel, gc::qualityIndex ("5") }; break;
        case 4: ch = { rel, gc::qualityIndex ("sus2") }; break;
        case 5: ch = { rel, gc::qualityIndex ("sus4") }; break;
        case 6: ch = { rel, gc::qualityIndex ("maj") }; break;
        case 7: ch = { rel, gc::qualityIndex ("m") }; break;
        default:
        {
            const int q = degree >= 0 ? paletteQuality (cp.palette[(size_t) degree]) : -1;
            ch = q < 0 ? diat (false) : gc::Chord { rel, q };
            break;
        }
    }
    const int centre = 60 + 12 * cp.octave;
    auto v = gc::voiceChord (ch, key, cp.voicing, centre, prevVoicing);
    prevVoicing = v;
    if (cp.bass > 0 && ! v.empty())
    {
        const int rootPc = (key + ch.root) % 12;
        int b = v.front() - ((v.front() - rootPc) % 12 + 12) % 12; // root at or below the lowest chord note
        if (b >= v.front() - 2) b -= 12;
        b -= 12 * (cp.bass - 1);
        v.insert (v.begin(), b);
    }
    if (cp.melodyTop && ! v.empty())
    {
        int m = sung;
        while (m <= v.back()) m += 12;
        while (m - 12 > v.back()) m -= 12;
        v.push_back (m);
    }
    for (auto& n : v) n = juce::jlimit (0, 127, n);
    return v;
}

// ================================================================================================ key finder
class KeyFinder
{
public:
    void add (int note, double seconds) { if (note >= 0) hist[(size_t) (note % 12)] += seconds; total += seconds; }
    void clear() { hist.fill (0); total = 0; }
    double seconds() const { return total; }
    struct Result { int key = 0; bool minor = false; float confidence = 0; };
    Result find() const
    {
        static const double maj[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
        static const double mnr[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
        Result r; double best = -2, second = -2;
        for (int t = 0; t < 12; ++t)
            for (int m = 0; m < 2; ++m)
            {
                const double* pr = m ? mnr : maj;
                double mx = 0, my = 0;
                for (int i = 0; i < 12; ++i) { mx += hist[(size_t) ((i + t) % 12)]; my += pr[i]; }
                mx /= 12; my /= 12;
                double sxy = 0, sxx = 0, syy = 0;
                for (int i = 0; i < 12; ++i) { const double a = hist[(size_t) ((i + t) % 12)] - mx, b = pr[i] - my; sxy += a * b; sxx += a * a; syy += b * b; }
                const double c = sxx > 0 ? sxy / std::sqrt (sxx * syy) : 0;
                if (c > best) { second = best; best = c; r.key = t; r.minor = m == 1; } else if (c > second) second = c;
            }
        r.confidence = (float) juce::jlimit (0.0, 1.0, (best - second) * 5.0 + 0.3) * (float) juce::jlimit (0.0, 1.0, total / 8.0);
        return r;
    }
    std::array<double, 12> hist {};
private:
    double total = 0;
};
} // namespace gdb
