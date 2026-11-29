// GhostDub headless tests. Usage: GhostDubTest [--shots <dir>]
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <iostream>
#include <iomanip>
#include <set>
#include <deque>

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { ++failures; std::cout << "  FAIL: " << msg << "\n"; } } while (0)

struct FakeHead : juce::AudioPlayHead
{
    double bpm = 120, ppq = 0; bool playing = false;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (playing); return p; }
};

static double mtof (double m) { return 440.0 * std::pow (2.0, (m - 69.0) / 12.0); }

// ------------------------------------------------------------------ synthetic singer
// Additive glottal source (harmonics falling ~12 dB/oct) shaped by 3 formants, with vibrato, jitter,
// shimmer, breath noise and a little room noise. Vowels: 0 'ah', 1 'ee', 2 'oo', 3 hum 'mm'.
struct Singer
{
    double sr = 48000, phase = 0; juce::Random rnd { 7 };
    double vibRate = 5.5, vibCents = 30, detuneCents = 0, level = 0.25, breath = 0.05, room = 0.001, mains = 0; double mainsPh = 0;
    int vowel = 0; double vibPhase = 0, jit = 0;
    static void formants (int v, double* F, double* B, double* A)
    {
        static const double t[4][3][3] = {
            { { 800, 80, 1.0 }, { 1150, 90, 0.5 }, { 2900, 120, 0.15 } },  // ah
            { { 270, 60, 1.0 }, { 2300, 100, 0.35 }, { 3000, 120, 0.25 } }, // ee
            { { 300, 60, 1.0 }, { 870, 80, 0.3 }, { 2240, 100, 0.06 } },   // oo
            { { 250, 50, 1.0 }, { 1100, 200, 0.04 }, { 2500, 200, 0.02 } } // mm (nasal hum)
        };
        for (int k = 0; k < 3; ++k) { F[k] = t[v][k][0]; B[k] = t[v][k][1]; A[k] = t[v][k][2]; }
    }
    static double env (int v, double f)
    {
        double F[3], B[3], A[3]; formants (v, F, B, A);
        double g = 0.03; // floor so every harmonic exists
        for (int k = 0; k < 3; ++k) g += A[k] / (1.0 + std::pow ((f - F[k]) / B[k], 2.0));
        return g;
    }
    /** Renders `n` samples of a held note (midi may be fractional). attack/release in seconds, 0 = none. */
    void sing (std::vector<float>& out, double midi, double secs, double attack = 0.03, double release = 0.03)
    {
        const int n = (int) (secs * sr);
        const double f0base = mtof (midi + detuneCents / 100.0);
        // normalise so every note/vowel has the same voiced RMS (real singers don't get 20 dB quieter on high 'ee's)
        double pw = 0; for (int k = 1; f0base * k < std::min (5000.0, sr * 0.45); ++k) pw += 0.5 * std::pow (env (vowel, f0base * k) / k, 2.0);
        const double norm = 1.0 / std::sqrt (std::max (1e-12, pw));
        for (int i = 0; i < n; ++i)
        {
            vibPhase += vibRate / sr;
            jit += (rnd.nextDouble() - 0.5) * 0.002; jit *= 0.999;               // slow pitch wander (~ a few cents)
            const double f0 = f0base * std::pow (2.0, (vibCents / 1200.0) * std::sin (juce::MathConstants<double>::twoPi * vibPhase) + jit / 12.0);
            phase += f0 / sr; if (phase > 1) phase -= 1;
            double s = 0;
            for (int k = 1; f0 * k < std::min (5000.0, sr * 0.45); ++k)
                s += std::sin (juce::MathConstants<double>::twoPi * phase * k) / (double) (k) * env (vowel, f0 * k);
            const double t = i / sr;
            double a = 1.0;
            if (attack > 0 && t < attack) a = t / attack;
            if (release > 0 && t > secs - release) a = std::max (0.0, (secs - t) / release);
            const double shimmer = 1.0 + (rnd.nextDouble() - 0.5) * 0.05;
            mainsPh += 60.0 / sr;
            out.push_back ((float) (s * norm * level * a * shimmer + (rnd.nextDouble() * 2 - 1) * 1.7 * breath * level * a + (rnd.nextDouble() * 2 - 1) * room
                                    + mains * std::sin (juce::MathConstants<double>::twoPi * mainsPh)));
        }
    }
    void rest (std::vector<float>& out, double secs) { for (int i = 0; i < (int) (secs * sr); ++i) { mainsPh += 60.0 / sr; out.push_back ((float) ((rnd.nextDouble() * 2 - 1) * room + mains * std::sin (juce::MathConstants<double>::twoPi * mainsPh))); } }
};

// ------------------------------------------------------------------ helpers
struct Out { std::vector<std::pair<double, juce::MidiMessage>> ev; };

static void prime (GhostDubProcessor& p, FakeHead& head, double sr = 48000, int block = 256)
{
    p.setPlayHead (&head);
    p.setPlayConfigDetails (1, 2, sr, block);
    p.prepareToPlay (sr, block);
    p.setParam ("sound", 5); // MIDI only
}

static Out run (GhostDubProcessor& p, FakeHead& head, const std::vector<float>& in, double sr = 48000, int block = 256, int startSample = 0)
{
    Out o;
    juce::AudioBuffer<float> buf (2, block);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < (int) in.size(); pos += block)
    {
        const int n = std::min (block, (int) in.size() - pos);
        juce::AudioBuffer<float> b (buf.getArrayOfWritePointers(), 2, n);
        b.clear();
        for (int i = 0; i < n; ++i) b.setSample (0, i, in[(size_t) (pos + i)]);
        midi.clear();
        p.processBlock (b, midi);
        for (const auto m : midi) o.ev.push_back ({ (startSample + pos + m.samplePosition) / sr, m.getMessage() });
        if (head.playing) head.ppq += n / sr * head.bpm / 60.0;
    }
    return o;
}

static std::vector<std::pair<double, int>> noteOns (const Out& o)
{
    std::vector<std::pair<double, int>> v;
    for (auto& e : o.ev) if (e.second.isNoteOn()) v.push_back ({ e.first, e.second.getNoteNumber() });
    return v;
}

static juce::String nn (int m) { return gdbui::noteName (m); }

// ------------------------------------------------------------------ 1. raw pitch accuracy
static void testPitchAccuracy()
{
    std::cout << "[pitch] accuracy over E2..C6, 4 vowels, vibrato, detune\n";
    const double sr = 48000;
    const char* vowelNames[] = { "ah", "ee", "oo", "mm" };
    int frames = 0, good = 0, octaveErr = 0, medBad = 0, medFrames = 0;
    double worst = 0; juce::String worstAt;
    for (int range = 0; range < 3; ++range)
    {
        float lo, hi; gdb::rangeHz (range, lo, hi);
        const int mLo = (int) std::ceil (12 * std::log2 (lo * 1.15 / 440.0) + 69), mHi = (int) std::floor (12 * std::log2 (hi / 1.15 / 440.0) + 69);
        for (int m = std::max (40, mLo); m <= std::min (84, mHi); m += 1)
            for (int v = 0; v < 4; ++v)
            {
                gdb::PitchTracker t; t.prepare (sr); t.setRange (lo, hi);
                Singer s; s.sr = sr; s.vowel = v; s.detuneCents = ((m * 7 + v * 13) % 41) - 20; // -20..+20 cents off
                std::vector<float> x; s.sing (x, m, 0.6, 0.02, 0);
                const int W = t.windowSize(), hop = 192;
                std::deque<float> med;
                for (int end = W; end <= (int) x.size(); end += hop)
                {
                    if (end < (int) (0.1 * sr)) continue; // skip the first 100 ms (attack)
                    auto f = t.analyse (x.data() + end - W);
                    ++frames;
                    // what the note tracker sees: a 5-frame median of the voiced readings
                    if (f.midi > 0) { med.push_back (f.midi); if (med.size() > 5) med.pop_front(); }
                    if (med.size() >= 3)
                    {
                        std::vector<float> mm (med.begin(), med.end()); std::sort (mm.begin(), mm.end());
                        ++medFrames; if (std::abs (mm[mm.size() / 2] - (m + s.detuneCents / 100.0)) > 0.5) ++medBad;
                    }
                    // the truth: centre of the window (vibrato makes the instantaneous pitch move ±30 ct)
                    const double truth = m + s.detuneCents / 100.0;
                    const double err = f.midi > 0 ? (f.midi - truth) * 100.0 : 9999;
                    if (std::abs (err) <= 50) ++good;
                    else if (std::abs (std::abs (err) - 1200) < 150 || std::abs (std::abs (err) - 1900) < 150 || std::abs (err) == 9999) ++octaveErr;
                    if (std::abs (err) > 50 && getenv ("GDB_DIAG")) std::cout << "    bad " << nn (m) << " v" << v << " r" << range << " det " << s.detuneCents << " got " << f.midi << " clar " << f.clarity << " t " << end / sr << "\n";
                    if (std::abs (err) > worst) { worst = std::abs (err); worstAt = nn (m) + " '" + vowelNames[v] + "' range " + juce::String (range) + (f.midi > 0 ? " got " + juce::String (f.midi, 2) : juce::String (" unvoiced")); }
                }
            }
    }
    const double pct = 100.0 * good / frames;
    std::cout << "  frames " << frames << ", within +-50 ct (incl. +-30 ct vibrato): " << std::fixed << std::setprecision (2) << pct << "%, octave/missed: " << octaveErr << "\n";
    std::cout << "  worst: " << worst << " ct at " << worstAt << "\n";
    std::cout << "  after the tracker's 5-frame median: " << medBad << " of " << medFrames << " frames off by more than 50 ct\n";
    CHECK (pct > 99.9, "pitch accuracy " << pct << "%");
    CHECK (octaveErr <= frames / 2000, "octave errors " << octaveErr);
    CHECK (medBad == 0, "median-filtered errors " << medBad);
}

// ------------------------------------------------------------------ 2. melody -> correct notes, latency
static void testMelody()
{
    std::cout << "[notes] sung melodies -> MIDI notes\n";
    const double sr = 48000;
    struct Case { const char* name; int range; int vowel; std::vector<int> mel; bool noisy = false; bool legato = false; };
    const std::vector<Case> cases = {
        { "low male, 'ah'", 0, 0, { 45, 48, 50, 52, 55, 52, 50, 45 } },
        { "mid, 'ee'", 1, 1, { 57, 60, 62, 64, 67, 69, 67, 64 } },
        { "high female, 'oo'", 2, 2, { 69, 72, 74, 76, 79, 81, 79, 76 } },
        { "hum 'mm' with leaps", 1, 3, { 57, 69, 52, 64, 60, 72, 57 } },
        { "noisy room + 60Hz hum", 1, 0, { 50, 53, 57, 60, 62, 57, 53, 50 }, true },
        { "legato, no gaps", 1, 0, { 57, 59, 60, 62, 64, 62, 60, 69, 57 }, false, true },
    };
    double latSum = 0; int latN = 0; double latMax = 0;
    for (auto& c : cases)
    {
        GhostDubProcessor p; FakeHead head; prime (p, head, sr);
        p.setParam ("range", (float) c.range); p.setParam ("key", 9); p.setParam ("scale", 1); p.setParam ("lock", 0);
        Singer s; s.sr = sr; s.vowel = c.vowel;
        if (c.noisy) { s.room = 0.006; s.mains = 0.008; p.calibrate(); std::vector<float> q; s.rest (q, 2.2); run (p, head, q, sr); p.service(); }
        std::vector<float> x; std::vector<double> onsets;
        s.rest (x, 0.3);
        for (size_t i = 0; i < c.mel.size(); ++i)
        {
            s.detuneCents = (i % 2 ? 22 : -18); // singers are never perfectly in tune
            onsets.push_back (x.size() / sr);
            if (c.legato) s.sing (x, c.mel[i], 0.3, i == 0 ? 0.015 : 0.0, i + 1 == c.mel.size() ? 0.02 : 0.0);
            else { s.sing (x, c.mel[i], 0.35, 0.015, 0.02); s.rest (x, 0.08); }
        }
        s.rest (x, 0.3);
        auto o = run (p, head, x, sr);
        auto on = noteOns (o);
        juce::String got; for (auto& n : on) got << nn (n.second) << " ";
        juce::String want; for (int n : c.mel) want << nn (n) << " ";
        std::cout << "  " << std::left << std::setw (22) << c.name << " want " << want << "\n" << std::setw (24) << "" << " got  " << got << "\n";
        CHECK (on.size() == c.mel.size(), c.name << ": note count " << on.size());
        double cl = 0; for (size_t i = 0; i < std::min (on.size(), c.mel.size()); ++i) cl += (on[i].first - onsets[i]) * 1000.0;
        std::cout << std::setw (24) << "" << " latency avg " << std::fixed << std::setprecision (1) << cl / std::max<size_t> (1, on.size()) << " ms\n";
        for (size_t i = 0; i < std::min (on.size(), c.mel.size()); ++i)
        {
            CHECK (on[i].second == c.mel[i], c.name << ": note " << i << " got " << nn (on[i].second) << " want " << nn (c.mel[i]));
            const double lat = (on[i].first - onsets[i]) * 1000.0;
            latSum += lat; ++latN; latMax = std::max (latMax, lat);
        }
        // every note-on must have a note-off
        int ons = 0, offs = 0; for (auto& e : o.ev) { ons += e.second.isNoteOn(); offs += e.second.isNoteOff(); }
        CHECK (ons == offs, c.name << ": unmatched note-offs " << ons << "/" << offs);
    }
    std::cout << "  latency (voice start -> MIDI note): avg " << std::setprecision (1) << latSum / latN << " ms, max " << latMax << " ms\n";
    CHECK (latSum / latN < 45, "average latency " << latSum / latN);
    CHECK (latMax < 60, "max latency " << latMax);
}

// ------------------------------------------------------------------ 3. key lock, vibrato stability, transpose
static void testKeyLockAndStability()
{
    std::cout << "[notes] key snapping, vibrato, octave/transpose\n";
    const double sr = 48000;
    auto sing = [&] (bool lock, double midi, double vib, int scale = 0, int key = 0)
    {
        GhostDubProcessor p; FakeHead head; prime (p, head, sr);
        p.setParam ("key", (float) key); p.setParam ("scale", (float) scale); p.setParam ("lock", lock ? 1.0f : 0.0f);
        Singer s; s.sr = sr; s.vibCents = vib; s.vibRate = 6;
        std::vector<float> x; s.rest (x, 0.2); s.sing (x, midi, 1.2); s.rest (x, 0.2);
        return noteOns (run (p, head, x, sr));
    };
    auto a = sing (true, 60.6, 10);  // C4 + 60 ct in C major -> C (C# isn't in the key)
    CHECK (a.size() == 1 && a[0].second == 60, "lock: C+60ct -> C, got " << (a.empty() ? juce::String ("none") : nn (a[0].second)));
    auto b = sing (false, 60.6, 10); // no lock -> C#
    CHECK (b.size() == 1 && b[0].second == 61, "no lock: C+60ct -> C#");
    auto c = sing (true, 66.0, 10);  // F# in C major -> F or G (never F#)
    CHECK (c.size() == 1 && (c[0].second == 65 || c[0].second == 67), "lock: F# not in key, got " << (int) c.size() << " notes: " << (c.empty() ? juce::String() : nn (c[0].second)) << (c.size() > 1 ? " " + nn (c[1].second) : juce::String()));
    auto d = sing (false, 64.0, 70); // big ±70 ct vibrato around E must stay ONE note
    CHECK (d.size() == 1 && d[0].second == 64, "wide vibrato stays one note, got " << (int) d.size() << " notes");
    std::cout << "  C+60ct locked->" << (a.empty() ? "-" : nn (a[0].second)) << "  unlocked->" << (b.empty() ? "-" : nn (b[0].second))
              << "  F# in C->" << (c.empty() ? "-" : nn (c[0].second)) << "  E with +-70ct vibrato -> " << d.size() << " note(s)\n";

    GhostDubProcessor p; FakeHead head; prime (p, head, sr);
    p.setParam ("lock", 0); p.setParam ("octave", -1); p.setParam ("transpose", 7);
    Singer s; s.sr = sr; std::vector<float> x; s.rest (x, 0.2); s.sing (x, 60, 0.6); s.rest (x, 0.2);
    auto e = noteOns (run (p, head, x, sr));
    CHECK (e.size() == 1 && e[0].second == 60 - 12 + 7, "octave -1 transpose +7");
}

// ------------------------------------------------------------------ 4. chords
static void testChords()
{
    std::cout << "[chords] sung note -> chord in key\n";
    const double sr = 48000;
    auto chordFor = [&] (int sung, int type, int key, int scale)
    {
        GhostDubProcessor p; FakeHead head; prime (p, head, sr);
        p.setParam ("mode", 1); p.setParam ("key", (float) key); p.setParam ("scale", (float) scale); p.setParam ("chord_type", (float) type);
        p.setParam ("bass", 0);
        Singer s; s.sr = sr; std::vector<float> x; s.rest (x, 0.2); s.sing (x, sung, 0.6); s.rest (x, 0.05);
        auto on = noteOns (run (p, head, x, sr));
        std::set<int> pcs; juce::String names;
        for (auto& n : on) { pcs.insert (n.second % 12); names << nn (n.second) << " "; }
        return std::make_pair (pcs, names);
    };
    auto c = chordFor (60, 0, 0, 0); // C in C major -> C E G
    CHECK ((c.first == std::set<int> { 0, 4, 7 }), "C -> C major triad, got " << c.second);
    auto d = chordFor (62, 0, 0, 0); // D -> D F A
    CHECK ((d.first == std::set<int> { 2, 5, 9 }), "D -> D minor, got " << d.second);
    auto g7 = chordFor (67, 1, 0, 0); // G with sevenths -> G B D F
    CHECK ((g7.first == std::set<int> { 7, 11, 2, 5 }), "G -> G7, got " << g7.second);
    auto am = chordFor (57, 0, 9, 1); // A in A minor -> A C E
    CHECK ((am.first == std::set<int> { 9, 0, 4 }), "A in A minor -> Am, got " << am.second);
    std::cout << "  C->" << c.second << "| D->" << d.second << "| G(7ths)->" << g7.second << "| A in Am->" << am.second << "\n";

    // bass note below + chord change when the sung note changes
    GhostDubProcessor p; FakeHead head; prime (p, head, sr);
    p.setParam ("mode", 1); p.setParam ("key", 0); p.setParam ("scale", 0); p.setParam ("bass", 1);
    Singer s; s.sr = sr; std::vector<float> x; s.rest (x, 0.2); s.sing (x, 60, 0.5); s.rest (x, 0.1); s.sing (x, 65, 0.5); s.rest (x, 0.3);
    auto o = run (p, head, x, sr);
    auto on = noteOns (o);
    int lowestFirst = 127; for (size_t i = 0; i < on.size() && on[i].first < 0.75; ++i) lowestFirst = std::min (lowestFirst, on[i].second);
    CHECK (lowestFirst % 12 == 0 && lowestFirst < 60, "bass note C below the chord, got " << nn (lowestFirst));
    int ons = 0, offs = 0; for (auto& e : o.ev) { ons += e.second.isNoteOn(); offs += e.second.isNoteOff(); }
    CHECK (ons == offs && ons >= 8, "chord notes all released (" << ons << "/" << offs << ")");
}

// ------------------------------------------------------------------ 5. beatbox
enum { KICK, SNARE, HAT };
static void beatboxHit (std::vector<float>& x, int type, juce::Random& r, double sr = 48000)
{
    const double len = 0.22;
    const double var = 0.85 + 0.3 * r.nextDouble(); // performance variation
    const double lvl = 0.3 + 0.4 * r.nextDouble();
    double ph = 0, lp = 0, hp = 0, prev = 0, bp1 = 0, bp2 = 0;
    for (int i = 0; i < (int) (len * sr); ++i)
    {
        const double t = i / sr, n = r.nextDouble() * 2 - 1;
        double s = 0;
        if (type == KICK)       // lip "b" / "dum": low thump with a quick downward sweep, little noise
        {
            ph += (60 * var + 160 * std::exp (-t / 0.015)) / sr;
            s = std::sin (juce::MathConstants<double>::twoPi * ph) * std::exp (-t / (0.07 * var));
            lp += (n - lp) * 0.05; s += lp * 0.15 * std::exp (-t / 0.01);
        }
        else if (type == SNARE) // "pff" / "k": broadband noise burst + a 200 Hz body
        {
            ph += 190 * var / sr;
            bp1 += (n - bp1) * 0.5; bp2 += (bp1 - bp2) * 0.5; // mid band noise
            s = (bp1 - bp2 * 0.5) * 0.9 * std::exp (-t / (0.06 * var)) + std::sin (juce::MathConstants<double>::twoPi * ph) * 0.4 * std::exp (-t / 0.03);
        }
        else                    // "ts": bright short hiss
        {
            hp = 0.9 * (hp + n - prev); prev = n;
            s = hp * std::exp (-t / (0.025 * var)) * 0.8;
        }
        x.push_back ((float) (s * lvl + n * 0.001));
    }
    for (int i = 0; i < (int) (0.08 * sr); ++i) x.push_back ((float) ((r.nextDouble() * 2 - 1) * 0.001));
}

static void testBeatbox()
{
    std::cout << "[beatbox] trained kick / snare / hat recognition\n";
    const double sr = 48000;
    juce::Random r (11);
    auto runSet = [&] (bool trained, double& accOut, std::vector<int>& seqOut, std::vector<int>& gotOut)
    {
        GhostDubProcessor p; FakeHead head; prime (p, head, sr);
        p.setParam ("mode", 2);
        if (trained)
            for (int slot : { KICK, SNARE, HAT })
            {
                p.trainSlot (slot, 8);
                std::vector<float> x; for (int k = 0; k < 8; ++k) beatboxHit (x, slot, r);
                run (p, head, x, sr);
                CHECK (p.trainCount (slot) == 8, "trained " << slot << " got " << p.trainCount (slot));
            }
        std::vector<float> x; std::vector<int> seq;
        for (int k = 0; k < 60; ++k) { const int t = r.nextInt (3); seq.push_back (t); beatboxHit (x, t, r); }
        auto on = noteOns (run (p, head, x, sr));
        std::vector<int> got; for (auto& n : on) got.push_back (n.second == 36 ? KICK : n.second == 38 ? SNARE : n.second == 42 ? HAT : 9);
        int ok = 0; for (size_t i = 0; i < std::min (got.size(), seq.size()); ++i) ok += got[i] == seq[i];
        accOut = 100.0 * ok / seq.size(); seqOut = seq; gotOut = got;
        return (int) on.size();
    };
    double accT, accU; std::vector<int> s1, g1, s2, g2;
    const int nT = runSet (true, accT, s1, g1);
    const int nU = runSet (false, accU, s2, g2);
    std::cout << "  trained: " << nT << "/60 hits detected, " << std::setprecision (1) << accT << "% correct   untrained (built-in guess): " << nU << "/60, " << accU << "%\n";
    CHECK (nT == 60, "beatbox hits detected " << nT);
    CHECK (accT >= 90, "trained beatbox accuracy " << accT);
}

// ------------------------------------------------------------------ 6. recording + export + state
static void testTakeAndState()
{
    std::cout << "[take] record in time with the host, export MIDI, save/restore\n";
    const double sr = 48000;
    GhostDubProcessor p; FakeHead head; prime (p, head, sr);
    p.setParam ("lock", 0); p.setParam ("key", 0); p.setParam ("scale", 0);
    head.bpm = 120; head.ppq = 8.0; head.playing = true; // starts at bar 3
    p.setRecording (true);
    Singer s; s.sr = sr; std::vector<float> x;
    const int mel[] = { 60, 62, 64, 67 };
    for (int m : mel) { s.sing (x, m, 0.4, 0.01, 0.02); s.rest (x, 0.1); } // one note per beat at 120 BPM
    s.rest (x, 0.2);
    run (p, head, x, sr);
    p.setRecording (false);
    p.service();
    auto t = p.take();
    std::sort (t.begin(), t.end(), [] (auto& a, auto& b) { return a.start < b.start; });
    CHECK (t.size() == 4, "take has 4 notes, got " << t.size());
    for (size_t i = 0; i < std::min<size_t> (4, t.size()); ++i)
    {
        CHECK (t[i].note == mel[i], "take note " << i);
        CHECK (std::abs (t[i].start - (double) i) < 0.06, "take note " << i << " at beat " << t[i].start << " (bar-aligned, expect " << i << ")");
    }
    p.setParam ("quant", 2);
    auto f = p.exportTake();
    juce::FileInputStream is (f); juce::MidiFile mf; const bool ok = mf.readFrom (is);
    CHECK (ok && mf.getNumTracks() == 1, "take MIDI readable");
    if (ok)
    {
        int ons = 0; bool onGrid = true;
        for (auto* e : *mf.getTrack (0)) if (e->message.isNoteOn()) { ++ons; onGrid &= std::fmod (e->message.getTimeStamp(), 240.0) == 0; }
        CHECK (ons == 4 && onGrid, "exported 4 notes quantized to 1/16");
    }
    std::cout << "  take: "; for (auto& n : t) std::cout << nn (n.note) << "@" << std::setprecision (2) << n.start << " "; std::cout << "-> " << f.getFileName() << "\n";

    // state with beatbox training
    p.setParam ("mode", 2); p.setParam ("key", 4);
    juce::Random r (3);
    p.trainSlot (SNARE, 5);
    std::vector<float> y; for (int k = 0; k < 5; ++k) beatboxHit (y, SNARE, r);
    run (p, head, y, sr);
    juce::MemoryBlock mb; p.getStateInformation (mb);
    GhostDubProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
    CHECK ((int) q.p ("mode") == 2 && (int) q.p ("key") == 4 && q.trainCount (SNARE) == 5, "state round trip (params + training)");
}

// ------------------------------------------------------------------ 7. key finder
static void testKeyFinder()
{
    std::cout << "[key] key finder from a sung line\n";
    const double sr = 48000;
    GhostDubProcessor p; FakeHead head; prime (p, head, sr);
    p.setParam ("lock", 0);
    Singer s; s.sr = sr; std::vector<float> x;
    const int line[] = { 57, 60, 64, 69, 67, 64, 65, 64, 62, 60, 59, 57, 64, 60, 57, 57 }; // a minor-key phrase that starts and ends on A
    for (int k = 0; k < 2; ++k) for (int m : line) { s.sing (x, m, 0.35); s.rest (x, 0.05); }
    run (p, head, x, sr);
    auto g = p.keyGuess();
    std::cout << "  guessed " << gdb::keyNames[g.key] << (g.minor ? " minor" : " major") << " (" << (int) (g.confidence * 100) << "%) after " << std::setprecision (1) << p.keySeconds() << " s\n";
    CHECK ((g.key == 9 && g.minor) || (g.key == 0 && ! g.minor), "key guess A minor / C major");
}

// ------------------------------------------------------------------ screenshots
static void shots (const juce::File& dir)
{
    dir.createDirectory();
    const double sr = 48000;
    const char* names[] = { "1-notes.png", "2-chords.png", "3-beatbox.png" };
    for (int mode = 0; mode < 3; ++mode)
    {
        GhostDubProcessor p; FakeHead head; prime (p, head, sr);
        p.setParam ("mode", (float) mode); p.setParam ("key", 9); p.setParam ("scale", 1);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto* e = dynamic_cast<GhostDubEditor*> (ed.get());
        std::vector<float> x; Singer s; s.sr = sr;
        juce::Random r (2);
        if (mode == 2)
        {
            for (int k = 0; k < 8; ++k) { p.trainSlot (k % 3, 1); beatboxHit (x, k % 3, r); run (p, head, x, sr); x.clear(); }
            for (int k = 0; k < 12; ++k) beatboxHit (x, k % 3, r);
        }
        else
        {
            p.setRecording (true);
            const int mel[] = { 57, 60, 62, 64, 67, 64, 62, 60, 57, 55, 57, 60, 64 };
            for (int m : mel) { s.detuneCents = r.nextInt (30) - 15; s.sing (x, m, 0.3); s.rest (x, 0.06); }
            s.sing (x, 64.15, 0.4, 0.02, 0);
        }
        run (p, head, x, sr);
        p.service();
        for (int k = 0; k < 3; ++k) e->refresh();
        // pump the editor timer manually so the trace has data
        e->pump();
        auto img = e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f);
        auto f = dir.getChildFile (names[mode]); f.deleteFile();
        juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc >= 2 && juce::String (argv[1]) == "--trace")
    {
        gdb::PitchTracker t; t.prepare (48000); float lo, hi; gdb::rangeHz (1, lo, hi); t.setRange (lo, hi);
        Singer s; std::vector<float> x; juce::Random r (2);
        const int mel[] = { 57, 60, 62, 64, 67, 64, 62, 60, 57, 55, 57, 60, 64 };
        for (int m : mel) { s.detuneCents = r.nextInt (30) - 15; s.sing (x, m, 0.3); s.rest (x, 0.06); }
        for (int end = 2048; end <= (int) x.size(); end += 192)
        {
            auto f = t.analyse (x.data() + end - 2048);
            if (f.midi > 0 && f.clarity > 0.5f && f.rmsDb > -45)
            {
                const int idx = std::min (12, (int) ((end / 48000.0) / 0.36));
                if (std::abs (f.midi - mel[idx]) > 1.0f && std::abs (f.midi - mel[std::max (0, idx - 1)]) > 1.0f)
                    std::cout << end / 48000.0 << " s  midi " << f.midi << " clar " << f.clarity << " db " << f.rmsDb << " start " << t.dbg.start << " near note " << mel[idx] << "\n";
            }
        }
        return 0;
    }
    if (argc >= 3 && juce::String (argv[1]) == "--onset")
    {
        const double m = juce::String (argv[2]).getDoubleValue();
        gdb::PitchTracker t; t.prepare (48000); float lo, hi; gdb::rangeHz (argc > 3 ? atoi (argv[3]) : 1, lo, hi); t.setRange (lo, hi);
        Singer s; if (argc > 4) s.vowel = atoi (argv[4]); if (argc > 5) s.detuneCents = atof (argv[5]);
        std::vector<float> x; s.rest (x, 0.2); s.sing (x, m, 0.6, 0.02, 0);
        for (int end = 2048; end <= (int) x.size(); end += 192)
        {
            auto f = t.analyse (x.data() + end - 2048);
            if (end / 48000.0 > 0.19) std::cout << std::setprecision (3) << (end / 48000.0 - 0.2) * 1000 << " ms  midi " << f.midi << "  clar " << f.clarity << "  db " << f.rmsDb
                                                << "  start " << t.dbg.start << " gtau " << t.dbg.gtau << " gmin " << t.dbg.gmin << " tauMax " << t.dbg.tauMax << "\n";
        }
        return 0;
    }
    testPitchAccuracy();
    testMelody();
    testKeyLockAndStability();
    testChords();
    testBeatbox();
    testTakeAndState();
    testKeyFinder();
    if (argc >= 3 && juce::String (argv[1]) == "--shots") shots (juce::File (argv[2]));
    std::cout << (failures == 0 ? "ALL TESTS PASSED\n" : "TESTS FAILED: " + std::to_string (failures) + "\n");
    return failures == 0 ? 0 : 1;
}
