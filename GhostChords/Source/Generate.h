#pragma once
// GhostChords note generation: chord rhythms, bass lines, top lines (melodies) and MIDI files.
#include "Theory.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <map>

namespace gc
{
struct Note { int pitch; double start, len; int vel; int part; }; // part 0 chords, 1 bass, 2 melody (times in beats)
struct Slot { Chord c; int beats = 4; };

inline const juce::StringArray& rhythmNames()
{
    static const juce::StringArray n { "Sustain", "Quarters", "8th Pulse", "Offbeat Stabs", "Syncopated", "Bounce",
                                       "Strum", "Arp Up", "Arp Up/Down", "Arp 16ths", "Broken (Alberti)" };
    return n;
}
inline const juce::StringArray& bassNames()
{
    static const juce::StringArray n { "Root (long)", "Root 8ths", "Octave Bounce", "Root + Fifth", "Walking", "808 Trap", "Syncopated", "Follow Chords" };
    return n;
}
inline const juce::StringArray& melStyleNames()  { static const juce::StringArray n { "Hook (repeats)", "Simple", "Flowing", "Call & Response" }; return n; }
inline const juce::StringArray& densityNames()   { static const juce::StringArray n { "Sparse", "Medium", "Busy" }; return n; }
inline const juce::StringArray& voicingNames()   { static const juce::StringArray n { "Smooth (auto)", "Root position", "Open", "Wide (bass + top)" }; return n; }
inline const juce::StringArray& soundNames()     { static const juce::StringArray n { "Keys", "Pad", "Pluck" }; return n; }

struct Options
{
    int keyRoot = 0, scale = Minor;
    int rhythm = 0, voicing = VSmooth, octave = 0;
    bool humanize = true, chordBassNote = false;
    bool melodyOn = false; int melStyle = 0, melDensity = 1, melOctave = 0; juce::uint32 melSeed = 1;
    bool bassOn = false;   int bassStyle = 0, bassOctave = 0;
};

inline double totalBeats (const std::vector<Slot>& slots) { double t = 0; for (auto& s : slots) t += s.beats; return t; }

/** Absolute pitch classes of the key scale bent to fit the chord (chord tones replace clashing scale notes). */
inline std::vector<int> chordScale (const Chord& c, int keyRoot, int scale)
{
    std::vector<int> sc;
    for (int st : scales()[(size_t) scale].steps) sc.push_back ((keyRoot + st) % 12);
    std::vector<int> ct;
    for (int pc : chordPcs (c)) ct.push_back ((keyRoot + pc) % 12);
    for (int pc : ct)
        if (std::find (sc.begin(), sc.end(), pc) == sc.end())
        {
            sc.erase (std::remove_if (sc.begin(), sc.end(), [pc] (int x) { int d = std::abs (x - pc); d = std::min (d, 12 - d); return d == 1; }), sc.end());
            sc.push_back (pc);
        }
    std::sort (sc.begin(), sc.end());
    return sc;
}

// ============================================================================================ chords
inline void genChords (const std::vector<Slot>& slots, const Options& o, std::vector<Note>& out, juce::Random& rnd)
{
    std::vector<int> prev;
    double t = 0;
    const int centre = 62 + 12 * o.octave;
    for (auto& s : slots)
    {
        auto v = voiceChord (s.c, o.keyRoot, o.voicing, centre, prev);
        prev = v;
        if (o.chordBassNote && o.voicing != VWide)
        {
            int b = (o.keyRoot + s.c.root) % 12 + 36 + 12 * o.octave;
            while (b > v.front() - 7) b -= 12;
            v.insert (v.begin(), b);
        }
        const double L = s.beats;
        auto hit = [&] (double st, double len, const std::vector<int>& notes, int vel)
        {
            if (st >= L - 1e-6) return;
            len = std::min (len, L - st);
            for (int n : notes) out.push_back ({ n, t + st, len, vel, 0 });
        };
        auto arp = [&] (const std::vector<int>& seq, double step, double gate)
        {
            int i = 0;
            for (double st = 0; st < L - 1e-6; st += step, ++i)
                hit (st, step * gate, { seq[(size_t) i % seq.size()] }, std::fmod (st, 1.0) < 1e-6 ? 96 : 80);
        };
        std::vector<int> up = v;
        switch (o.rhythm)
        {
            default:
            case 0: hit (0, L, v, 90); break;
            case 1: for (double b = 0; b < L; b += 1) hit (b, 0.9, v, std::fmod (b, 2.0) < 1e-6 ? 96 : 84); break;
            case 2: for (double b = 0; b < L; b += 0.5) hit (b, 0.42, v, std::fmod (b, 1.0) < 1e-6 ? 96 : 78); break;
            case 3: hit (0, 0.4, v, 96); for (double b = 0.5; b < L; b += 1) hit (b, 0.35, v, 88); break;
            case 4: for (double bar = 0; bar < L; bar += 4) { hit (bar, 1.4, v, 98); hit (bar + 1.5, 1.4, v, 86); hit (bar + 3.0, 0.9, v, 90); } break;
            case 5: for (double bar = 0; bar < L; bar += 4)
                    { hit (bar, 0.6, v, 100); hit (bar + 0.75, 0.6, v, 84); hit (bar + 1.5, 0.9, v, 92); hit (bar + 2.5, 0.4, v, 82); hit (bar + 3.0, 0.9, v, 94); }
                    break;
            case 6: for (size_t i = 0; i < v.size(); ++i) hit (0.035 * (double) i, L - 0.035 * (double) i, { v[i] }, 92 - (int) i * 3); break;
            case 7: up.push_back (v[std::min ((size_t) 1, v.size() - 1)] + 12); arp (up, 0.5, 0.95); break;
            case 8: { auto ud = v; for (int i = (int) v.size() - 2; i >= 1; --i) ud.push_back (v[(size_t) i]); arp (ud, 0.5, 0.95); break; }
            case 9: up.push_back (v.front() + 12); arp (up, 0.25, 0.9); break;
            case 10:
            {
                const int lo = v.front(), hi = v.back(), mid = v[v.size() / 2];
                arp ({ lo, hi, mid, hi }, 0.5, 0.95); break;
            }
        }
        t += L;
    }
    if (o.humanize)
        for (auto& n : out)
            if (n.part == 0) n.vel = juce::jlimit (1, 127, n.vel + rnd.nextInt (13) - 6);
}

// ============================================================================================ bass
inline void genBass (const std::vector<Slot>& slots, const Options& o, const std::vector<Note>& chordNotes, std::vector<Note>& out, juce::Random& rnd)
{
    const int base = 36 + 12 * o.bassOctave; // C2..B2 by default; -1 = C1 (808 range)
    auto rootOf = [&] (const Chord& c) { return base + (o.keyRoot + c.root) % 12; };
    auto fifthOf = [&] (const Chord& c)
    {
        const auto& iv = qualities()[(size_t) c.q].iv;
        int f = 7; for (int i : iv) if (i == 6 || i == 8) f = i;
        return rootOf (c) + f;
    };
    double t = 0;
    for (size_t si = 0; si < slots.size(); ++si)
    {
        const auto& s = slots[si];
        const auto& next = slots[(si + 1) % slots.size()];
        const double L = s.beats;
        const int r = rootOf (s.c), nr = rootOf (next.c);
        auto hit = [&] (double st, double len, int p, int vel)
        {
            if (st >= L - 1e-6) return;
            len = std::min (len, L - st);
            out.push_back ({ p, t + st, len, vel, 1 });
        };
        switch (o.bassStyle)
        {
            default:
            case 0: hit (0, L, r, 100); break;
            case 1: for (double b = 0; b < L; b += 0.5) hit (b, 0.45, r, std::fmod (b, 1.0) < 1e-6 ? 100 : 84); break;
            case 2: { int i = 0; for (double b = 0; b < L; b += 0.5, ++i) hit (b, 0.45, i % 2 ? r + 12 : r, i % 2 ? 86 : 100); break; }
            case 3: for (double b = 0; b < L; b += 2) hit (b, 1.9, std::fmod (b, 4.0) < 1e-6 ? r : fifthOf (s.c), 96); break;
            case 4:
            {
                const auto pcs = chordPcs (s.c);
                const int beats = std::max (1, (int) L);
                int last = r;
                for (int b = 0; b < beats; ++b)
                {
                    int p;
                    if (b == 0) p = r;
                    else if (b == beats - 1) p = nr + (rnd.nextBool() ? 1 : -1) + (nr - r > 6 ? -12 : (r - nr > 6 ? 12 : 0)); // chromatic approach
                    else
                    {
                        const int pc = pcs[(size_t) (1 + rnd.nextInt ((int) pcs.size() - 1))];
                        p = base + (o.keyRoot + pc) % 12;
                        if (p < last - 7) p += 12;
                    }
                    p = juce::jlimit (base - 5, base + 16, p);
                    hit (b, 0.92, p, b == 0 ? 100 : 88);
                    last = p;
                }
                break;
            }
            case 5:
                for (double bar = 0; bar < L; bar += 4)
                {
                    const bool lastBar = bar + 4 >= L;
                    hit (bar, 1.5, r, 110);
                    hit (bar + 1.75, 0.25, r, 92);
                    hit (bar + 2.5, 1.0, r, 104);
                    hit (bar + 3.5, 0.5, lastBar && nr != r ? nr : r + 12, 90); // last bar: anticipate the next root
                }
                break;
            case 6:
                for (double bar = 0; bar < L; bar += 4)
                {
                    hit (bar, 0.4, r, 104); hit (bar + 0.75, 0.25, r, 86); hit (bar + 1.5, 0.4, fifthOf (s.c), 92);
                    hit (bar + 2.5, 0.4, r + 12, 90); hit (bar + 3.25, 0.25, r, 84); hit (bar + 3.5, 0.4, fifthOf (s.c), 88);
                }
                break;
            case 7:
            {
                std::vector<std::pair<double, double>> hits;
                for (auto& n : chordNotes)
                    if (n.part == 0 && n.start >= t - 1e-6 && n.start < t + L - 1e-6)
                    {
                        bool dup = false;
                        for (auto& h : hits) if (std::abs (h.first - (n.start - t)) < 0.06) { dup = true; break; }
                        if (! dup) hits.push_back ({ n.start - t, n.len });
                    }
                if (hits.empty()) hits.push_back ({ 0.0, L });
                std::sort (hits.begin(), hits.end());
                for (auto& h : hits) hit (h.first < 0.06 ? 0.0 : h.first, h.second, r, 96);
                break;
            }
        }
        t += L;
    }
    if (o.humanize)
        for (auto& n : out)
            if (n.part == 1) n.vel = juce::jlimit (1, 127, n.vel + rnd.nextInt (9) - 4);
}

// ============================================================================================ top line
inline std::vector<std::pair<double, double>> rhythmCells (int density, juce::Random& r, double length)
{
    // returns (start, len) pairs covering [0, length)
    std::vector<std::pair<double, double>> res;
    double t = 0;
    while (t < length - 1e-6)
    {
        const double left = length - t;
        if (density == 0)
        {
            static const std::vector<std::vector<std::pair<double, double>>> cells {
                { { 0, 2 } }, { { 0, 1.5 }, { 1.5, 0.5 } }, { { 0, 1 }, { 1, 1 } }, { { 0.5, 1.5 } }, { { 0, 1 } } };
            const auto& c = cells[(size_t) r.nextInt ((int) cells.size())];
            for (auto& x : c) if (x.first < left) res.push_back ({ t + x.first, std::min (x.second, left - x.first) });
            t += 2;
        }
        else if (density == 1)
        {
            static const std::vector<std::vector<std::pair<double, double>>> cells {
                { { 0, 1 } }, { { 0, 0.5 }, { 0.5, 0.5 } }, { { 0, 0.75 }, { 0.75, 0.25 } }, { { 0.5, 0.5 } }, { { 0, 0.5 } }, { { 0, 0.5 }, { 0.5, 0.5 } } };
            const auto& c = cells[(size_t) r.nextInt ((int) cells.size())];
            for (auto& x : c) if (x.first < left) res.push_back ({ t + x.first, std::min (x.second, left - x.first) });
            t += 1;
        }
        else
        {
            static const std::vector<std::vector<std::pair<double, double>>> cells {
                { { 0, 0.25 }, { 0.25, 0.25 }, { 0.5, 0.5 } }, { { 0, 0.5 }, { 0.5, 0.25 }, { 0.75, 0.25 } },
                { { 0, 0.25 }, { 0.25, 0.25 }, { 0.5, 0.25 }, { 0.75, 0.25 } }, { { 0.25, 0.25 }, { 0.5, 0.5 } },
                { { 0, 0.5 }, { 0.5, 0.5 } }, { { 0, 0.75 }, { 0.75, 0.25 } } };
            const auto& c = cells[(size_t) r.nextInt ((int) cells.size())];
            for (auto& x : c) if (x.first < left) res.push_back ({ t + x.first, std::min (x.second, left - x.first) });
            t += 1;
        }
    }
    return res;
}

inline void genMelody (const std::vector<Slot>& slots, const Options& o, std::vector<Note>& out, int baseLo = 64)
{
    juce::Random rnd ((juce::int64) o.melSeed * 7919 + 17);
    const double T = totalBeats (slots);
    if (T <= 0) return;
    const int lo = baseLo + 12 * o.melOctave, hi = lo + 17;

    auto slotAt = [&] (double t) -> const Slot&
    {
        double a = 0;
        for (auto& s : slots) { if (t < a + s.beats - 1e-6) return s; a += s.beats; }
        return slots.back();
    };
    auto chordTones = [&] (const Chord& c) { std::vector<int> v; for (int pc : chordPcs (c)) v.push_back ((o.keyRoot + pc) % 12); return v; };
    auto nearestIn = [&] (int from, const std::vector<int>& pcs, int bias) // bias: -1 down, 0 any, 1 up
    {
        int best = from, bestD = 99;
        for (int p = lo; p <= hi; ++p)
        {
            if (std::find (pcs.begin(), pcs.end(), p % 12) == pcs.end()) continue;
            int d = std::abs (p - from);
            if (bias > 0 && p < from) d += 3;
            if (bias < 0 && p > from) d += 3;
            if (d == 0) d = 1; // allow repeats but prefer motion slightly less than a step
            if (d < bestD || (d == bestD && rnd.nextBool())) { bestD = d; best = p; }
        }
        return best;
    };
    auto stepScale = [&] (int from, const std::vector<int>& sc, int steps)
    {
        int p = from;
        const int dir = steps > 0 ? 1 : -1;
        for (int n = 0; n < std::abs (steps); ++n)
        {
            do { p += dir; } while (std::find (sc.begin(), sc.end(), ((p % 12) + 12) % 12) == sc.end());
        }
        if (p > hi) p -= 12;
        if (p < lo) p += 12;
        return p;
    };

    // ---- rhythm
    std::vector<std::pair<double, double>> rh;
    const int style = o.melStyle;
    if (style == 0) // Hook: a 2-bar motif repeated, last pass gets a new ending
    {
        const double M = std::min (8.0, T);
        auto motif = rhythmCells (o.melDensity, rnd, M);
        for (double off = 0; off < T - 1e-6; off += M)
            for (auto& x : motif) if (off + x.first < T - 1e-6) rh.push_back ({ off + x.first, std::min (x.second, T - off - x.first) });
    }
    else if (style == 3) // Call & response: busy bar, then an answer that leaves space
    {
        auto call = rhythmCells (o.melDensity, rnd, 4.0);
        auto resp = rhythmCells (std::max (0, o.melDensity - 1), rnd, 3.0);
        for (double off = 0; off < T - 1e-6; off += 8)
        {
            for (auto& x : call) if (off + x.first < T - 1e-6) rh.push_back ({ off + x.first, std::min (x.second, T - off - x.first) });
            for (auto& x : resp) if (off + 4 + x.first < T - 1e-6) rh.push_back ({ off + 4 + x.first, std::min (x.second, T - off - 4 - x.first) });
        }
    }
    else
        rh = rhythmCells (o.melDensity, rnd, T);
    std::sort (rh.begin(), rh.end());
    if (rh.empty()) return;

    // ---- pitches
    const double M = std::min (8.0, T);
    std::vector<int> motifPitch;
    int prev = nearestIn (lo + 7, chordTones (slots.front().c), 0);
    double phase = rnd.nextDouble() * 6.28;
    for (size_t i = 0; i < rh.size(); ++i)
    {
        const double t = rh[i].first;
        const auto& s = slotAt (t);
        const auto ct = chordTones (s.c);
        const auto sc = chordScale (s.c, o.keyRoot, o.scale);
        const bool strong = std::fmod (t, 1.0) < 1e-6 && (std::fmod (t, 2.0) < 1e-6 || rh[i].second >= 1.0);
        const bool isLast = i + 1 == rh.size();
        // gentle phrase arc: rise through the first half of each 4 bars, fall back after
        const double arc = std::sin (phase + t / 16.0 * 6.283);
        const int bias = arc > 0.3 ? 1 : (arc < -0.3 ? -1 : 0);

        int p;
        const bool repeatPass = style == 0 && t >= M - 1e-6 && ! (t >= T - 2.0 - 1e-6 && T > M);
        if (repeatPass)
        {
            // find the motif note at the same position in the first pass
            const double pos = std::fmod (t, M);
            size_t j = 0;
            while (j + 1 < motifPitch.size() && rh[j + 1].first <= pos + 1e-6) ++j;
            p = motifPitch.empty() ? prev : motifPitch[std::min (j, motifPitch.size() - 1)];
            if (strong && std::find (ct.begin(), ct.end(), p % 12) == ct.end()) p = nearestIn (p, ct, 0);
            else if (std::find (sc.begin(), sc.end(), p % 12) == sc.end()) p = nearestIn (p, sc, 0);
        }
        else if (isLast)
        {
            // land on the root or 3rd of the last chord
            std::vector<int> land { ct[0], ct.size() > 1 ? ct[1] : ct[0] };
            p = nearestIn (prev, land, 0);
        }
        else if (strong || rnd.nextFloat() < (style == 2 ? 0.15f : 0.35f))
            p = nearestIn (prev, ct, bias);
        else
        {
            const int stepSize = style == 2 ? 1 : (rnd.nextFloat() < 0.75f ? 1 : 2);
            int dir = bias != 0 ? bias : (rnd.nextBool() ? 1 : -1);
            if (rnd.nextFloat() < 0.25f) dir = -dir;
            p = stepScale (prev, sc, dir * stepSize);
        }
        // avoid big leaps
        if (p - prev > 9) p -= 12;
        if (prev - p > 9) p += 12;
        p = juce::jlimit (lo, hi, p);
        if (style == 0 && t < M - 1e-6) motifPitch.push_back (p);

        double len = rh[i].second;
        if (i + 1 < rh.size()) len = std::min (len, rh[i + 1].first - t);
        if (isLast) len = std::max (len, std::min (2.0, T - t));
        int vel = strong ? 100 : 86;
        if (o.humanize) vel = juce::jlimit (1, 127, vel + rnd.nextInt (11) - 5);
        out.push_back ({ p, t, std::max (0.1, len * 0.95), vel, 2 });
        prev = p;
    }
}

/** Everything (chords + optional bass + optional top line), sorted by start time. */
inline std::vector<Note> generateAll (const std::vector<Slot>& slots, const Options& o)
{
    std::vector<Note> notes;
    if (slots.empty()) return notes;
    juce::Random rnd ((juce::int64) o.melSeed * 31 + 5);
    genChords (slots, o, notes, rnd);
    if (o.bassOn)   genBass (slots, o, notes, notes, rnd);
    if (o.melodyOn)
    {
        // sit the top line just above the chords: average of the highest chord note at each hit
        std::map<double, int> tops;
        for (auto& n : notes) if (n.part == 0) { auto& t = tops[std::round (n.start * 8) / 8]; t = std::max (t, n.pitch); }
        double avg = 0; for (auto& t : tops) avg += t.second;
        avg = tops.empty() ? 66 : avg / (double) tops.size();
        genMelody (slots, o, notes, juce::jlimit (60, 72, (int) std::round (avg) - 1));
    }
    std::stable_sort (notes.begin(), notes.end(), [] (const Note& a, const Note& b) { return a.start < b.start; });
    return notes;
}

// ============================================================================================ progressions
inline std::vector<Slot> slotsFromProgression (const Progression& p)
{
    std::vector<Slot> v;
    const int beats = p.chords.size() > 4 ? 2 : 4;
    for (auto& s : p.chords) v.push_back ({ parseRoman (s), beats });
    return v;
}

/** A fresh progression for a mood: either a signature one or a walk through the suggestion engine. */
inline std::vector<Slot> randomProgression (int mood, int scale, juce::Random& r, int count = 4)
{
    const auto& m = moods()[(size_t) mood];
    if (r.nextFloat() < 0.4f) return slotsFromProgression (m.progs[(size_t) r.nextInt ((int) m.progs.size())]);

    std::vector<Slot> v;
    std::vector<Chord> pal;
    for (auto& s : m.palette) pal.push_back (parseRoman (s));
    // start on a tonic-ish chord most of the time
    std::vector<Chord> starts;
    for (auto& c : pal) if (c.root == 0) starts.push_back (c);
    Chord cur = (! starts.empty() && r.nextFloat() < 0.75f) ? starts[(size_t) r.nextInt ((int) starts.size())] : pal[(size_t) r.nextInt ((int) pal.size())];
    v.push_back ({ cur, 4 });
    for (int i = 1; i < count; ++i)
    {
        auto sug = suggest (cur, scale, mood, 16);
        std::vector<Suggestion> ok;
        for (auto& s : sug)
        {
            if (s.kind == 2) continue;
            int used = 0; for (auto& x : v) if (x.c == s.c) ++used;
            if (used >= 1 && r.nextFloat() < 0.8f) continue;
            const bool inPal = std::find (pal.begin(), pal.end(), s.c) != pal.end();
            if (! inPal && r.nextFloat() < 0.6f) continue;
            if (s.c.root == cur.root) continue;
            ok.push_back (s);
            if (ok.size() >= 6) break;
        }
        if (ok.empty()) ok.push_back (sug.front());
        // weighted pick (earlier = more likely)
        float total = 0; for (size_t k = 0; k < ok.size(); ++k) total += 1.0f / (1.0f + (float) k);
        float x = r.nextFloat() * total; size_t pick = 0;
        for (size_t k = 0; k < ok.size(); ++k) { x -= 1.0f / (1.0f + (float) k); if (x <= 0) { pick = k; break; } }
        cur = ok[pick].c;
        v.push_back ({ cur, 4 });
    }
    return v;
}

// ============================================================================================ MIDI files
inline juce::MidiFile toMidiFile (const std::vector<Note>& notes, int partMask, double bpm, const juce::String& trackName)
{
    constexpr int ppq = 960;
    juce::MidiMessageSequence seq;
    seq.addEvent (juce::MidiMessage::textMetaEvent (3, trackName), 0);
    seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::round (60000000.0 / juce::jlimit (30.0, 300.0, bpm))), 0);
    seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0);
    for (auto& n : notes)
    {
        if (! (partMask & (1 << n.part))) continue;
        const double on = std::round (n.start * ppq), off = std::round ((n.start + n.len) * ppq);
        seq.addEvent (juce::MidiMessage::noteOn (1, n.pitch, (juce::uint8) n.vel), on);
        seq.addEvent (juce::MidiMessage::noteOff (1, n.pitch), std::max (on + 1, off - 1));
    }
    seq.updateMatchedPairs();
    juce::MidiFile f;
    f.setTicksPerQuarterNote (ppq);
    f.addTrack (seq);
    return f;
}

inline bool writeMidi (const juce::File& file, const std::vector<Note>& notes, int partMask, double bpm, const juce::String& trackName)
{
    auto mf = toMidiFile (notes, partMask, bpm, trackName);
    file.deleteFile();
    juce::FileOutputStream os (file);
    if (! os.openedOk()) return false;
    return mf.writeTo (os, 1);
}
} // namespace gc
