#pragma once
// GhostChords music theory: chord qualities, scales, mood palettes, "what goes next" suggestions, voice leading.
// Chords are stored RELATIVE to the key root (root = 0..11 semitones above the tonic), so changing the key
// transposes everything automatically.
#include <juce_core/juce_core.h>
#include <vector>
#include <string>
#include <algorithm>
#include <cmath>

namespace gc
{
// ------------------------------------------------------------------------------------------- qualities
struct Quality
{
    const char* id;      // used in preset strings, e.g. "m9"
    const char* suffix;  // shown after the root, e.g. "m9"
    std::vector<int> iv; // intervals from the root (can go past 12 for extensions)
    bool minorish;       // lowercase roman numeral
    bool dominant;       // has a major 3rd + minor 7th, wants to resolve down a 5th
};

inline const std::vector<Quality>& qualities()
{
    static const std::vector<Quality> q = {
        { "maj",     "",        { 0, 4, 7 },            false, false },
        { "m",       "m",       { 0, 3, 7 },            true,  false },
        { "dim",     "dim",     { 0, 3, 6 },            true,  false },
        { "aug",     "aug",     { 0, 4, 8 },            false, false },
        { "sus2",    "sus2",    { 0, 2, 7 },            false, false },
        { "sus4",    "sus4",    { 0, 5, 7 },            false, false },
        { "5",       "5",       { 0, 7, 12 },           false, false },
        { "maj7",    "maj7",    { 0, 4, 7, 11 },        false, false },
        { "7",       "7",       { 0, 4, 7, 10 },        false, true  },
        { "m7",      "m7",      { 0, 3, 7, 10 },        true,  false },
        { "m7b5",    "m7b5",    { 0, 3, 6, 10 },        true,  false },
        { "dim7",    "dim7",    { 0, 3, 6, 9 },         true,  false },
        { "mMaj7",   "mMaj7",   { 0, 3, 7, 11 },        true,  false },
        { "6",       "6",       { 0, 4, 7, 9 },         false, false },
        { "m6",      "m6",      { 0, 3, 7, 9 },         true,  false },
        { "add9",    "add9",    { 0, 4, 7, 14 },        false, false },
        { "madd9",   "m(add9)", { 0, 3, 7, 14 },        true,  false },
        { "maj9",    "maj9",    { 0, 4, 7, 11, 14 },    false, false },
        { "9",       "9",       { 0, 4, 7, 10, 14 },    false, true  },
        { "m9",      "m9",      { 0, 3, 7, 10, 14 },    true,  false },
        { "11",      "11",      { 0, 7, 10, 14, 17 },   false, false },
        { "m11",     "m11",     { 0, 3, 7, 10, 14, 17 },true,  false },
        { "13",      "13",      { 0, 4, 10, 14, 21 },   false, true  },
        { "7sus4",   "7sus4",   { 0, 5, 7, 10 },        false, false },
        { "7b9",     "7b9",     { 0, 4, 7, 10, 13 },    false, true  },
        { "7#9",     "7#9",     { 0, 4, 7, 10, 15 },    false, true  },
        { "maj7#11", "maj7#11", { 0, 4, 7, 11, 18 },    false, false },
        { "69",      "6/9",     { 0, 4, 7, 9, 14 },     false, false },
        { "maj7#5",  "maj7#5",  { 0, 4, 8, 11 },        false, false },
    };
    return q;
}

inline int qualityIndex (const std::string& id)
{
    const auto& q = qualities();
    for (int i = 0; i < (int) q.size(); ++i)
        if (id == q[(size_t) i].id) return i;
    jassertfalse;
    return 0;
}

// ------------------------------------------------------------------------------------------- scales
struct Scale { const char* name; int steps[7]; int relMajorOffset; };

inline const std::vector<Scale>& scales()
{
    static const std::vector<Scale> s = {
        { "Major",          { 0, 2, 4, 5, 7, 9, 11 }, 0 },
        { "Minor",          { 0, 2, 3, 5, 7, 8, 10 }, 3 },
        { "Dorian",         { 0, 2, 3, 5, 7, 9, 10 }, 10 },
        { "Phrygian",       { 0, 1, 3, 5, 7, 8, 10 }, 8 },
        { "Lydian",         { 0, 2, 4, 6, 7, 9, 11 }, 7 },
        { "Mixolydian",     { 0, 2, 4, 5, 7, 9, 10 }, 5 },
        { "Harmonic Minor", { 0, 2, 3, 5, 7, 8, 11 }, 3 },
    };
    return s;
}
enum ScaleId { Major = 0, Minor, Dorian, Phrygian, Lydian, Mixolydian, HarmonicMinor };

inline bool scaleIsMinorish (int s) { return s == Minor || s == Dorian || s == Phrygian || s == HarmonicMinor; }

inline bool inScale (int pcRel, int scale)
{
    pcRel = ((pcRel % 12) + 12) % 12;
    for (int st : scales()[(size_t) scale].steps) if (st == pcRel) return true;
    return false;
}

// ------------------------------------------------------------------------------------------- names
inline bool keyUsesFlats (int keyRoot, int scale)
{
    const int rel = (keyRoot + scales()[(size_t) scale].relMajorOffset) % 12;
    return rel == 5 || rel == 10 || rel == 3 || rel == 8 || rel == 1;
}

inline juce::String noteName (int pc, bool flats)
{
    static const char* sh[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static const char* fl[] = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
    pc = ((pc % 12) + 12) % 12;
    return flats ? fl[pc] : sh[pc];
}

inline juce::String keyName (int keyRoot) { return noteName (keyRoot, keyRoot == 1 || keyRoot == 3 || keyRoot == 8 || keyRoot == 10); }

struct Chord
{
    int root = 0; // semitones above the key root
    int q = 0;    // index into qualities()
    bool operator== (const Chord& o) const { return root == o.root && q == o.q; }
    bool operator!= (const Chord& o) const { return ! (*this == o); }
};

/** Correct letter spelling of a note `rel` semitones above the key root (Bb not A# in A minor, F# in D major...). */
inline juce::String spell (int keyRoot, int scale, int rel)
{
    rel = ((rel % 12) + 12) % 12;
    const bool flats = keyUsesFlats (keyRoot, scale);
    const int pc = (keyRoot + rel) % 12;
    const juce::String tonic = noteName (keyRoot, flats);
    static const char* letters = "CDEFGAB";
    static const int letterPc[7] = { 0, 2, 4, 5, 7, 9, 11 };
    static const int degOf[12] = { 0, 1, 1, 2, 2, 3, 3, 4, 5, 5, 6, 6 }; // b2, b3, #4, b6, b7 spelled from the degree below/above
    int L = 0;
    while (L < 7 && letters[L] != tonic[0]) ++L;
    int deg = degOf[rel];
    if (rel == 6 && scaleIsMinorish (scale)) deg = 4; // b5 in minor keys
    const int letter = (L + deg) % 7;
    int acc = ((pc - letterPc[letter]) % 12 + 12) % 12;
    if (acc > 6) acc -= 12;
    if (acc < -1 || acc > 1) return noteName (pc, flats);
    return juce::String::charToString (letters[letter]) + (acc == 1 ? "#" : (acc == -1 ? "b" : ""));
}

inline juce::String chordName (const Chord& c, int keyRoot, int scale)
{
    return spell (keyRoot, scale, c.root) + qualities()[(size_t) c.q].suffix;
}

/** Roman numeral relative to the key root, e.g. "bVImaj7", "ii°", "iv9". */
inline juce::String roman (const Chord& c, int scale = 0)
{
    static const char* up[] = { "I", "bII", "II", "bIII", "III", "IV", "#IV", "V", "bVI", "VI", "bVII", "VII" };
    const auto& q = qualities()[(size_t) c.q];
    const int rr = ((c.root % 12) + 12) % 12;
    juce::String r = (rr == 6 && scaleIsMinorish (scale)) ? juce::String ("bV") : juce::String (up[rr]);
    if (q.minorish) r = r.toLowerCase();
    const juce::String deg = juce::String::fromUTF8 ("\xc2\xb0");
    const std::string id = q.id;
    juce::String suf;
    if      (id == "maj")   suf = "";
    else if (id == "m")     suf = "";
    else if (id == "dim")   suf = deg;
    else if (id == "aug")   suf = "+";
    else if (id == "m7b5")  suf = juce::String::fromUTF8 ("\xc3\xb8") + "7";
    else if (id == "dim7")  suf = deg + "7";
    else if (id == "mMaj7") suf = "(maj7)";
    else if (id == "madd9") suf = "add9";
    else if (q.minorish && id.size() > 1 && id[0] == 'm') suf = juce::String (id.substr (1));
    else suf = q.suffix;
    return r + suf;
}

/** Parse "bVI:maj7", "i:m9", "IV", "v" (lowercase = minor triad, uppercase = major triad). */
inline Chord parseRoman (const std::string& s)
{
    size_t p = 0; int acc = 0;
    while (p < s.size() && (s[p] == 'b' || s[p] == '#')) { acc += s[p] == 'b' ? -1 : 1; ++p; }
    std::string num;
    while (p < s.size() && std::string ("IViv").find (s[p]) != std::string::npos) num += s[p++];
    std::string upper = num;
    for (auto& ch : upper) ch = (char) std::toupper ((unsigned char) ch);
    int deg = 0;
    if      (upper == "I")   deg = 0;
    else if (upper == "II")  deg = 2;
    else if (upper == "III") deg = 4;
    else if (upper == "IV")  deg = 5;
    else if (upper == "V")   deg = 7;
    else if (upper == "VI")  deg = 9;
    else if (upper == "VII") deg = 11;
    else jassertfalse;
    const bool lower = ! num.empty() && std::islower ((unsigned char) num[0]);
    std::string qid = lower ? "m" : "maj";
    if (p < s.size() && s[p] == ':' && p + 1 < s.size()) qid = s.substr (p + 1);
    return { ((deg + acc) % 12 + 12) % 12, qualityIndex (qid) };
}

/** Pitch classes (relative to key root, 0..11) of a chord. */
inline std::vector<int> chordPcs (const Chord& c)
{
    std::vector<int> pcs;
    for (int i : qualities()[(size_t) c.q].iv)
    {
        const int pc = (c.root + i) % 12;
        if (std::find (pcs.begin(), pcs.end(), pc) == pcs.end()) pcs.push_back (pc);
    }
    return pcs;
}

/** Identify a chord quality from an interval set (used to build diatonic chords for any scale). */
inline int qualityFromIntervals (std::vector<int> iv)
{
    std::sort (iv.begin(), iv.end());
    const auto& q = qualities();
    for (int i = 0; i < (int) q.size(); ++i)
    {
        std::vector<int> t;
        for (int x : q[(size_t) i].iv) t.push_back (x % 12);
        std::sort (t.begin(), t.end());
        t.erase (std::unique (t.begin(), t.end()), t.end());
        if (t == iv) return i;
    }
    return -1;
}

/** Diatonic chord on scale degree d (0..6). sevenths=true gives the 7th chord. */
inline Chord diatonic (int scale, int d, bool sevenths)
{
    const auto& st = scales()[(size_t) scale].steps;
    const int root = st[d % 7];
    std::vector<int> iv;
    for (int k = 0; k < (sevenths ? 4 : 3); ++k)
        iv.push_back (((st[(d + 2 * k) % 7] - root) % 12 + 12) % 12);
    int q = qualityFromIntervals (iv);
    if (q < 0) q = 0;
    return { root, q };
}

// ------------------------------------------------------------------------------------------- moods
struct Progression { const char* name; std::vector<std::string> chords; };

struct Mood
{
    const char* name;
    juce::uint32 colour;
    int scale;
    const char* blurb;
    std::vector<std::string> palette;
    std::vector<Progression> progs;
    int rhythm, bassStyle, melStyle, melDensity, sound; // defaults that fit the mood
};

// rhythm ids (see Generate.h): 0 Sustain 1 Quarters 2 8th Pulse 3 Offbeat Stabs 4 Syncopated 5 Bounce 6 Strum
//                              7 Arp Up 8 Arp Up/Down 9 Arp 16ths 10 Broken
// bass ids: 0 Root 1 Root 8ths 2 Octave Bounce 3 Root + Fifth 4 Walking 5 808 Trap 6 Syncopated 7 Follow Chords
// melody styles: 0 Hook 1 Simple 2 Flowing 3 Call & Response   densities: 0 Sparse 1 Medium 2 Busy
// sounds: 0 Keys 1 Pad 2 Pluck
inline const std::vector<Mood>& moods()
{
    static const std::vector<Mood> m = {
        { "Sad", 0xff6b8cff, Minor, "Minor key - heavy, emotional, late-night",
          { "i", "i:m9", "i:madd9", "iv:m7", "iv:m9", "bVI:maj7", "bVI:add9", "bIII:maj7", "bIII", "bVII", "bVII:sus2", "v:m7", "ii:m7b5", "V:7b9" },
          { { "Heartbreak", { "i", "bVI", "bIII", "bVII" } },
            { "Lonely Nights", { "i:m9", "bVI:maj7", "bIII:maj7", "bVII" } },
            { "Rainy Window", { "i", "iv", "bVI", "V:7b9" } },
            { "Falling Apart", { "bVI", "bVII", "i", "i" } },
            { "Empty Room", { "i:madd9", "v:m7", "bVI:maj7", "iv:m9" } },
            { "Let Go", { "iv:m7", "i", "bVI", "bVII" } } },
          0, 0, 1, 0, 0 },
        { "Hopeful", 0xff5ce1e6, Major, "Major key - uplifting, rising, new start",
          { "I", "I:add9", "I:maj7", "I:sus2", "ii:m7", "ii:m9", "iii:m7", "IV", "IV:maj7", "IV:add9", "V", "V:sus4", "vi:m7", "vi:m9" },
          { { "Rise Up", { "I", "V", "vi", "IV" } },
            { "New Day", { "IV", "I", "V", "vi" } },
            { "Sunrise", { "I:add9", "iii:m7", "vi:m7", "IV:maj7" } },
            { "Keep Going", { "vi", "IV", "I", "V" } },
            { "Open Road", { "IV:maj7", "V", "iii:m7", "vi:m7" } },
            { "Hold On", { "I", "V:sus4", "vi:m7", "IV:add9" } } },
          2, 1, 0, 1, 2 },
        { "Happy", 0xffffd166, Major, "Major key - bright, bouncy, feel-good",
          { "I", "I:6", "I:maj7", "I:69", "ii", "ii:m7", "iii", "IV", "IV:6", "V", "V:7", "vi", "II:7", "III:7" },
          { { "Feel Good", { "I", "IV", "V", "IV" } },
            { "Doo-Wop", { "I", "vi", "IV", "V" } },
            { "Summer", { "I", "IV", "vi", "V" } },
            { "Bright Side", { "I", "II:7", "IV", "I" } },
            { "Jazz Smile", { "ii:m7", "V:7", "I:maj7", "I:6" } },
            { "Bounce", { "I", "III:7", "vi", "IV" } } },
          3, 6, 0, 1, 2 },
        { "Angry", 0xffff4d5e, Phrygian, "Phrygian - aggressive, drill, rage",
          { "i:5", "i", "i:m7", "bII", "bII:5", "bII:maj7", "iv", "v:dim", "bVI", "bVI:5", "bVII:5", "bVII", "V:7b9", "vii:dim7" },
          { { "Rage", { "i", "bII", "i", "bII" } },
            { "War Path", { "i:5", "bVI:5", "bVII:5", "i:5" } },
            { "Drill", { "i", "bVI", "bII", "V:7b9" } },
            { "Menace", { "i", "iv", "bII", "V:7b9" } },
            { "Snap", { "i", "vii:dim7", "i", "bII" } },
            { "Fury", { "i", "bVII", "bVI", "bII" } } },
          4, 5, 3, 1, 2 },
        { "Hyper", 0xffff5cd6, Major, "Major key - high energy, festival, hyperpop",
          { "I", "I:sus2", "I:5", "ii:m7", "iii", "IV", "IV:add9", "IV:5", "V", "V:sus4", "vi", "vi:m7", "bVII", "bVI" },
          { { "Festival", { "vi", "IV", "I", "V" } },
            { "Hyperdrive", { "I", "V", "vi", "IV" } },
            { "Rush", { "I", "bVII", "IV", "I" } },
            { "Jump", { "IV", "V", "vi", "vi" } },
            { "Glitch Run", { "vi", "V", "IV", "V" } },
            { "Stadium", { "I", "bVI", "bVII", "I" } } },
          2, 2, 0, 2, 2 },
        { "Dark", 0xff9b5cff, Minor, "Minor key - trap, menacing, underground",
          { "i", "i:m7", "i:m11", "i:mMaj7", "i:m6", "ii:dim", "bII", "bII:maj7", "bIII:aug", "iv", "iv:m6", "v", "bVI", "V:7b9" },
          { { "Shadows", { "i", "bII", "bVI", "v" } },
            { "Midnight", { "i", "bVI", "iv", "v" } },
            { "Line Cliche", { "i", "i:mMaj7", "i:m7", "i:m6" } },
            { "Underground", { "i", "iv", "bVI", "bII" } },
            { "Trap House", { "i", "v", "bVI", "iv" } },
            { "Haunted", { "i", "bIII:aug", "bVI", "V:7b9" } } },
          0, 5, 1, 0, 1 },
        { "Dreamy", 0xffb8a4ff, Lydian, "Lydian - floating, airy, spaced out",
          { "I:maj7", "I:maj9", "I:maj7#11", "I:69", "II", "II:add9", "iii:m7", "IV:maj7", "V:sus4", "vi:m9", "vii:m7", "bVI:maj7", "iv:m6", "I:sus2" },
          { { "Float", { "I:maj7", "II", "I:maj7", "II" } },
            { "Cloud 9", { "I:maj9", "IV:maj7", "iii:m7", "vi:m9" } },
            { "Starlight", { "I:maj7", "bVI:maj7", "IV:maj7", "iv:m6" } },
            { "Daydream", { "IV:maj7", "iii:m7", "vi:m9", "II:add9" } },
            { "Drift", { "I:maj7#11", "vii:m7", "iii:m7", "II:add9" } } },
          8, 0, 2, 0, 1 },
        { "Chill", 0xff7ee0a1, Major, "Jazzy lo-fi - smooth 7ths and 9ths",
          { "I:maj7", "I:maj9", "I:69", "ii:m7", "ii:m9", "iii:m7", "IV:maj7", "IV:maj9", "V:9", "V:13", "V:7sus4", "vi:m9", "VI:7", "III:7" },
          { { "Lo-fi Classic", { "ii:m9", "V:13", "I:maj9", "vi:m9" } },
            { "Coffee", { "IV:maj7", "iii:m7", "ii:m7", "I:maj7" } },
            { "Late Study", { "I:maj9", "vi:m9", "ii:m9", "V:9" } },
            { "Rooftop", { "ii:m7", "V:7sus4", "iii:m7", "VI:7" } },
            { "Sunday", { "IV:maj9", "V:13", "iii:m7", "vi:m9" } },
            { "Jazz Turn", { "I:69", "VI:7", "ii:m9", "V:13" } } },
          6, 4, 2, 1, 0 },
        { "Romantic", 0xffff8fab, Major, "R&B - lush, warm, slow jam",
          { "I:maj9", "I:maj7", "ii:m9", "ii:m11", "iii:m7", "IV:maj7", "IV:maj9", "iv:m6", "V:7sus4", "V:9", "vi:m9", "vi:m11", "VI:7", "III:7" },
          { { "Slow Jam", { "I:maj7", "vi:m9", "ii:m9", "V:7sus4" } },
            { "Candlelight", { "I:maj9", "iii:m7", "IV:maj7", "iv:m6" } },
            { "Neo Soul", { "ii:m9", "V:9", "I:maj9", "VI:7" } },
            { "After Hours", { "IV:maj7", "III:7", "vi:m9", "vi:m11" } },
            { "Velvet", { "vi:m11", "ii:m9", "IV:maj9", "I:maj9" } },
            { "Forever", { "IV:maj9", "iii:m7", "ii:m11", "I:maj9" } } },
          6, 0, 2, 1, 0 },
        { "Epic", 0xffff9f43, Minor, "Cinematic minor - huge, heroic, trailer",
          { "i", "i:5", "i:sus2", "iv", "V", "bIII", "bIII:add9", "bVI", "bVI:add9", "bVI:maj7", "bVII", "bVII:sus4", "IV", "bII" },
          { { "Battle", { "i", "bVI", "bIII", "bVII" } },
            { "Andalusian", { "i", "bVII", "bVI", "V" } },
            { "Ascend", { "bVI", "bVII", "i", "i" } },
            { "Titan", { "i", "iv", "bVI", "V" } },
            { "Heroes", { "i", "bIII", "bVII", "IV" } },
            { "Finale", { "bVI", "bIII", "bVII", "i" } } },
          2, 1, 1, 1, 1 },
        { "Mysterious", 0xff4dd0a0, HarmonicMinor, "Harmonic minor - eerie, suspense, secrets",
          { "i:mMaj7", "i", "i:m9", "ii:m7b5", "ii:dim", "bIII:aug", "iv", "iv:m7", "V", "V:7b9", "bVI", "bVI:maj7#11", "vii:dim7", "bII:maj7" },
          { { "Secrets", { "i", "bIII:aug", "bVI", "V:7b9" } },
            { "Fog", { "i:mMaj7", "ii:m7b5", "V:7b9", "i" } },
            { "Riddle", { "i", "vii:dim7", "i", "bII:maj7" } },
            { "Labyrinth", { "i", "iv", "bVI:maj7#11", "V" } },
            { "Witching Hour", { "i", "bVI", "ii:m7b5", "V:7b9" } } },
          7, 0, 2, 0, 1 },
        { "Nostalgic", 0xffe3b27a, Major, "Major with borrowed chords - bittersweet memories",
          { "I", "I:maj7", "ii:m7", "iii", "iii:m7", "III", "IV", "IV:maj7", "iv", "iv:m6", "V", "V:7", "vi:m7", "bVII" },
          { { "Old Photos", { "I", "iii", "IV", "iv" } },
            { "Hometown", { "I", "III", "IV", "iv" } },
            { "Fade Away", { "IV", "iv", "I", "I" } },
            { "Canon", { "I", "V", "vi", "iii", "IV", "I", "IV", "V" } },
            { "Summer '09", { "I:maj7", "vi:m7", "ii:m7", "V:7" } },
            { "Throwback", { "I", "bVII", "IV", "I" } } },
          10, 3, 0, 1, 0 },
        { "Emo", 0xffd96bff, Minor, "Minor key - emo rap, pop punk, Lil Peep energy",
          { "i", "i:madd9", "i:m7", "bIII", "bIII:add9", "iv", "iv:m7", "v", "bVI", "bVI:add9", "bVI:maj7", "bVII", "bVII:sus2", "IV" },
          { { "Emo Anthem", { "i", "bVI", "bIII", "bVII" } },
            { "Diary", { "i", "bVII", "bVI", "bVII" } },
            { "Pop Punk", { "bVI", "bVII", "i", "i" } },
            { "Lil Peep", { "i:madd9", "bVI:add9", "bIII:add9", "bVII" } },
            { "Sad Boy", { "iv:m7", "bVI:maj7", "i:m7", "bVII" } },
            { "Midwest", { "bVI:maj7", "i:m7", "bIII:add9", "IV" } } },
          8, 5, 0, 1, 2 },
    };
    return m;
}

// ------------------------------------------------------------------------------------------- suggestions
struct Suggestion
{
    Chord c;
    float score = 0;
    int kind = 0; // 0 safe (in key), 1 color (borrowed / extended), 2 surprise
    juce::String reason;
};

inline int countShared (const Chord& a, const Chord& b)
{
    int n = 0;
    const auto pa = chordPcs (a), pb = chordPcs (b);
    for (int x : pa) if (std::find (pb.begin(), pb.end(), x) != pb.end()) ++n;
    return n;
}

inline int outOfScale (const Chord& c, int scale)
{
    int n = 0;
    for (int pc : chordPcs (c)) if (! inScale (pc, scale)) ++n;
    return n;
}

/** Chords that sound good after `cur`, best first. `mood` = -1 for none. */
inline std::vector<Suggestion> suggest (const Chord& cur, int scale, int mood, int maxCount = 16)
{
    struct Cand { Chord c; int tag; Chord target; }; // tag: 0 diatonic, 1 palette, 2 borrowed, 3 secondary dom, 4 mediant, 5 tritone sub, 6 same-root color
    std::vector<Cand> pool;
    auto add = [&] (Chord c, int tag, Chord target = {})
    {
        if (c == cur) return;
        for (auto& p : pool) if (p.c == c) return;
        pool.push_back ({ c, tag, target });
    };

    const bool minorKey = scaleIsMinorish (scale);
    for (int d = 0; d < 7; ++d)
    {
        add (diatonic (scale, d, false), 0);
        const Chord s7 = diatonic (scale, d, true);
        add (s7, 0);
        const std::string id = qualities()[(size_t) s7.q].id;
        if (id == "maj7") add ({ s7.root, qualityIndex ("maj9") }, 0);
        if (id == "m7")   add ({ s7.root, qualityIndex ("m9") }, 0);
        if (id == "7")    add ({ s7.root, qualityIndex ("9") }, 0);
    }
    std::vector<Chord> palette;
    if (mood >= 0)
        for (auto& s : moods()[(size_t) mood].palette) { palette.push_back (parseRoman (s)); add (palette.back(), 1); }

    const int par = minorKey ? Major : Minor;
    for (int d = 0; d < 7; ++d)
    {
        add (diatonic (par, d, false), 2);
        add (diatonic (par, d, true), 2);
    }
    for (int d = 1; d < 7; ++d) // V7 of each diatonic chord
    {
        const Chord t = diatonic (scale, d, false);
        if (qualities()[(size_t) t.q].iv[1] == 3 && qualities()[(size_t) t.q].iv[2] == 6) continue; // no V/dim
        add ({ (t.root + 7) % 12, qualityIndex ("7") }, 3, t);
    }
    add ({ (cur.root + 3) % 12, 0 }, 4); add ({ (cur.root + 9) % 12, 0 }, 4);
    add ({ (cur.root + 4) % 12, 0 }, 4); add ({ (cur.root + 8) % 12, 0 }, 4);
    add ({ 1, qualityIndex ("7") }, 5);
    add ({ 1, qualityIndex ("maj7") }, 5);
    {
        const bool curMinor = qualities()[(size_t) cur.q].minorish;
        const char* colors[] = { "maj7", "add9", "sus4", "sus2", "6", "maj9" };
        const char* mcolors[] = { "m7", "m9", "madd9", "m11", "m6" };
        if (curMinor) for (auto* c : mcolors) add ({ cur.root, qualityIndex (c) }, 6);
        else if (! qualities()[(size_t) cur.q].dominant) for (auto* c : colors) add ({ cur.root, qualityIndex (c) }, 6);
    }

    const auto& Q = qualities();
    std::vector<Suggestion> out;
    for (auto& p : pool)
    {
        const Chord& c = p.c;
        const int motion = ((c.root - cur.root) % 12 + 12) % 12;
        const int shared = countShared (cur, c);
        const int outside = outOfScale (c, scale);
        const bool inPal = std::find (palette.begin(), palette.end(), c) != palette.end();
        float s = 0;
        juce::String why;

        switch (motion)
        {
            case 5:  s += 3.0f; why = "Strong move - down a 5th"; break;
            case 8: case 9: s += 2.0f; why = "Smooth - shares " + juce::String (shared) + " notes"; break;
            case 2:  s += 1.6f; why = "Steps up - builds"; break;
            case 10: s += 1.6f; why = "Steps down - relaxes"; break;
            case 7:  s += 1.4f; why = "Lifts up a 5th"; break;
            case 3: case 4: s += 1.0f; why = "Up a 3rd - fresh color"; break;
            case 1: case 11: s += 0.6f; why = "Half-step slide"; break;
            case 0:  s += 0.4f; why = "Same root, new color"; break;
            default: s += 0.2f; why = "Tritone jump - tension"; break;
        }
        s += 0.7f * (float) std::min (shared, 3);
        if (outside == 0) s += 2.0f; else if (outside == 1) s += 0.2f; else s -= 1.2f;
        if (inPal) s += 2.2f;
        if (Q[(size_t) cur.q].dominant && motion == 5) { s += 3.0f; why = c.root == 0 ? "Resolves home" : "Resolves - V to I pull"; }
        if (c.root == 0 && Q[(size_t) c.q].minorish == minorKey && motion != 0) { s += 0.8f; if (! Q[(size_t) cur.q].dominant) why = "Back home"; }
        // keep extensions from crowding out the plain chords
        if (Q[(size_t) c.q].iv.size() >= 5) s -= 0.5f;

        int kind = outside == 0 ? 0 : 1;
        switch (p.tag)
        {
            case 2: why = minorKey ? "Borrowed from major - lift" : "Borrowed from minor - bittersweet"; s -= 0.4f; kind = 1; break;
            case 3: why = "Secondary dominant, leads to " + roman (p.target, scale); s -= 0.6f; if (outside) kind = 1; break;
            case 4: if (! inPal && outside > 0) { why = "Chromatic mediant - cinematic"; kind = 2; s -= 1.0f; } break;
            case 5: if (! inPal && outside > 0) { why = "Tritone sub - jazzy slide"; kind = 2; s -= 1.2f; } break;
            case 6: why = "Same root, new color"; kind = outside ? 1 : 0; s -= 0.3f; break;
            default: break;
        }
        out.push_back ({ c, s, kind, why });
    }

    std::sort (out.begin(), out.end(), [] (const Suggestion& a, const Suggestion& b) { return a.score > b.score; });
    std::vector<Suggestion> res;
    for (auto& s : out) if ((int) res.size() < maxCount - 3) res.push_back (s);
    int surprises = 0;
    for (auto& s : res) if (s.kind == 2) ++surprises;
    for (auto& s : out)
    {
        if ((int) res.size() >= maxCount) break;
        if (s.kind == 2 && surprises < 3 && std::find_if (res.begin(), res.end(), [&] (auto& r) { return r.c == s.c; }) == res.end())
        { res.push_back (s); ++surprises; }
    }
    for (auto& s : out)
    {
        if ((int) res.size() >= maxCount) break;
        if (std::find_if (res.begin(), res.end(), [&] (auto& r) { return r.c == s.c; }) == res.end()) res.push_back (s);
    }
    return res;
}

// ------------------------------------------------------------------------------------------- voicing
enum Voicing { VSmooth = 0, VRoot, VOpen, VWide };

/** MIDI notes for a chord. `prev` (may be empty) is the previous voicing for smooth voice leading. */
inline std::vector<int> voiceChord (const Chord& c, int keyRoot, int mode, int centre, const std::vector<int>& prev)
{
    const auto& q = qualities()[(size_t) c.q];
    const int rootPc = (keyRoot + c.root) % 12;
    const bool power = std::string (q.id) == "5";

    std::vector<int> ivs;
    for (int i : q.iv) { const int m = i % 12; if (std::find (ivs.begin(), ivs.end(), m) == ivs.end()) ivs.push_back (m); }
    std::sort (ivs.begin(), ivs.end());

    if (power)
    {
        int r = rootPc + 12 * ((centre - 6 - rootPc) / 12);
        while (r < centre - 9) r += 12;
        return { r, r + 7, r + 12 };
    }

    if (mode == VWide)
    {
        int bass = rootPc + 12 * ((centre - 14 - rootPc) / 12);
        while (bass < centre - 18) bass += 12;
        while (bass > centre - 7) bass -= 12;
        std::vector<int> v { bass };
        // upper structure: everything but the root, 3rd/7th/extensions, stacked from just under the centre
        std::vector<int> up;
        for (int i : q.iv) if (i % 12 != 0) up.push_back (i % 12);
        if (q.iv.size() <= 3) up.push_back (12); // triad: double the root on top
        int base = rootPc + 12 * ((centre - 3 - rootPc) / 12);
        while (base + up.front() < centre - 4) base += 12;
        std::sort (up.begin(), up.end());
        for (int i : up) v.push_back (base + i);
        std::sort (v.begin(), v.end());
        return v;
    }

    const int n = (int) ivs.size();
    std::vector<int> best; double bestCost = 1e9;
    for (int inv = 0; inv < (mode == VRoot ? 1 : n); ++inv)
    {
        std::vector<int> shape;
        for (int k = 0; k < n; ++k) shape.push_back (ivs[(size_t) ((k + inv) % n)] + (k + inv >= n ? 12 : 0));
        const int off = shape.front();
        for (auto& x : shape) x -= off;
        for (int oct = -3; oct <= 3; ++oct)
        {
            const int low = rootPc + ivs[(size_t) inv] + 12 * (centre / 12 + oct) - 12;
            std::vector<int> v;
            for (int x : shape) v.push_back (low + x);
            double mean = 0; for (int x : v) mean += x; mean /= (double) v.size();
            if (v.front() < 36 || v.back() > 96) continue;
            double cost;
            if (! prev.empty() && mode != VRoot)
            {
                cost = 0;
                for (int x : v) { int dmin = 99; for (int p : prev) dmin = std::min (dmin, std::abs (x - p)); cost += dmin; }
                cost += 0.35 * std::abs (mean - centre);
            }
            else
                cost = std::abs (mean - centre) + (inv != 0 ? 1.5 : 0.0);
            if (cost < bestCost) { bestCost = cost; best = v; }
        }
    }
    if (mode == VOpen && best.size() >= 3) // drop 2
    {
        best[best.size() - 2] -= 12;
        std::sort (best.begin(), best.end());
    }
    return best;
}
} // namespace gc
