#pragma once
// GhostTheory: the music theory engine. Everything the lessons show, play and grade is computed here, with real
// spelling (letter + accidental), so "the 3rd of E major" is G#, never Ab. Octaves use scientific pitch notation
// (middle C = C4 = MIDI 60). FL Studio labels that same key "C5"; see flName().
#include <juce_core/juce_core.h>
#include <vector>
#include <array>
#include <algorithm>
#include <cmath>

namespace gth
{
inline int mod12 (int x) { return ((x % 12) + 12) % 12; }
inline int mod7 (int x) { return ((x % 7) + 7) % 7; }
inline const char* letterChars() { return "CDEFGAB"; }
inline int naturalPc (int letter) { static const int p[7] = { 0, 2, 4, 5, 7, 9, 11 }; return p[mod7 (letter)]; }

// =================================================================================================== notes
struct Note
{
    int letter = 0;   // 0 C, 1 D, 2 E, 3 F, 4 G, 5 A, 6 B
    int acc = 0;      // -2 double flat .. +2 double sharp
    int oct = 4;      // scientific octave of the LETTER (B#3 sounds like C4: midi 60)

    int pc() const { return mod12 (naturalPc (letter) + acc); }
    int midi() const { return 12 * (oct + 1) + naturalPc (letter) + acc; }
    /** Letter index counted from C0 (for staff positions and interval numbers). */
    int diatonic() const { return oct * 7 + letter; }
    bool operator== (const Note& o) const { return letter == o.letter && acc == o.acc && oct == o.oct; }
    bool sameSpelling (const Note& o) const { return letter == o.letter && acc == o.acc; }

    static juce::String accText (int a, bool pretty = false)
    {
        if (pretty)
        {
            switch (a) { case -2: return juce::CharPointer_UTF8 ("\xf0\x9d\x84\xab"); case -1: return juce::CharPointer_UTF8 ("\xe2\x99\xad");
                         case 1: return juce::CharPointer_UTF8 ("\xe2\x99\xaf"); case 2: return juce::CharPointer_UTF8 ("\xf0\x9d\x84\xaa"); default: return {}; }
        }
        switch (a) { case -2: return "bb"; case -1: return "b"; case 1: return "#"; case 2: return "x"; default: return {}; }
    }
    juce::String name (bool withOct = false, bool pretty = false) const
    {
        juce::String s = juce::String::charToString ((juce::juce_wchar) letterChars()[letter]) + accText (acc, pretty);
        if (withOct) s << oct;
        return s;
    }
    /** FL Studio's label for this key (octave one higher: MIDI 60 = "C5"). */
    juce::String flName() const { return name() + juce::String (oct + 1); }

    /** Parses "C", "C#", "Db4", "F##3", "Bbb", "Fx5", "E♭4". Returns false on garbage. */
    static bool parse (juce::String s, Note& out, bool needOctave = false)
    {
        s = s.trim().replace (juce::CharPointer_UTF8 ("\xe2\x99\xaf"), "#").replace (juce::CharPointer_UTF8 ("\xe2\x99\xad"), "b")
                    .replace (juce::CharPointer_UTF8 ("\xf0\x9d\x84\xaa"), "x").replace (juce::CharPointer_UTF8 ("\xf0\x9d\x84\xab"), "bb");
        if (s.isEmpty()) return false;
        const auto c = juce::CharacterFunctions::toUpperCase (s[0]);
        const char* L = letterChars();
        int letter = -1;
        for (int i = 0; i < 7; ++i) if (L[i] == c) letter = i;
        if (letter < 0) return false;
        int i = 1, acc = 0;
        while (i < s.length())
        {
            if (s[i] == '#') ++acc;
            else if (s[i] == 'x') acc += 2;
            else if (s[i] == 'b') --acc;
            else break;
            ++i;
        }
        if (acc < -2 || acc > 2) return false;
        int oct = out.oct;
        const auto rest = s.substring (i);
        if (rest.isNotEmpty())
        {
            if (! rest.containsOnly ("-0123456789")) return false;
            oct = rest.getIntValue();
        }
        else if (needOctave) return false;
        out = { letter, acc, oct };
        return true;
    }
    static Note of (const char* s) { Note n; parse (s, n); return n; }
    /** The plain spelling of a MIDI note (sharps or flats). */
    static Note fromMidi (int m, bool preferFlats = false)
    {
        static const int sharpL[12] = { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 }, sharpA[12] = { 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0 };
        static const int flatL[12]  = { 0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6 }, flatA[12]  = { 0, -1, 0, -1, 0, 0, -1, 0, -1, 0, -1, 0 };
        const int pc = mod12 (m), oct = (m - pc) / 12 - 1;
        return preferFlats ? Note { flatL[pc], flatA[pc], oct } : Note { sharpL[pc], sharpA[pc], oct };
    }
};

// =================================================================================================== intervals
struct Interval
{
    int number = 1;   // 1 unison, 2 second ... 8 octave, 9 ninth ...
    int semis = 0;

    static int majorOrPerfectSemis (int number)
    {
        static const int s[7] = { 0, 2, 4, 5, 7, 9, 11 };   // P1 M2 M3 P4 P5 M6 M7
        const int n = number - 1;
        return s[n % 7] + 12 * (n / 7);
    }
    static bool isPerfectClass (int number) { const int n = (number - 1) % 7; return n == 0 || n == 3 || n == 4; }
    /** -2 dd, -1 d/m, 0 P/M, +1 A, +2 AA (with m = -1 for major-class intervals: d is then -2). */
    int offset() const { return semis - majorOrPerfectSemis (number); }
    juce::String quality (bool longForm = false) const
    {
        const int o = offset();
        if (isPerfectClass (number))
        {
            switch (o) { case 0: return longForm ? "perfect" : "P"; case 1: return longForm ? "augmented" : "A"; case -1: return longForm ? "diminished" : "d";
                         case 2: return longForm ? "doubly augmented" : "AA"; case -2: return longForm ? "doubly diminished" : "dd"; default: return "?"; }
        }
        switch (o) { case 0: return longForm ? "major" : "M"; case -1: return longForm ? "minor" : "m"; case 1: return longForm ? "augmented" : "A";
                     case -2: return longForm ? "diminished" : "d"; case 2: return longForm ? "doubly augmented" : "AA"; case -3: return longForm ? "doubly diminished" : "dd";
                     default: return "?"; }
    }
    static juce::String ordinal (int n)
    {
        if (n == 1) return "unison";
        if (n == 8) return "octave";
        const int t = n % 100;
        const char* suf = (t >= 11 && t <= 13) ? "th" : (n % 10 == 1 ? "st" : n % 10 == 2 ? "nd" : n % 10 == 3 ? "rd" : "th");
        return juce::String (n) + suf;
    }
    juce::String shortName() const { return quality() + juce::String (number); }
    juce::String longName() const
    {
        if (number == 6 && semis == 6 && false) return {};
        return quality (true) + " " + ordinal (number);
    }
    bool valid() const { return number >= 1 && quality() != "?"; }
    bool operator== (const Interval& o) const { return number == o.number && semis == o.semis; }

    /** "P5", "m3", "A4", "d7", "M9", "P8". */
    static bool parse (juce::String s, Interval& out)
    {
        s = s.trim();
        int i = 0;
        while (i < s.length() && ! juce::CharacterFunctions::isDigit (s[i])) ++i;
        const auto q = s.substring (0, i);
        const int number = s.substring (i).getIntValue();
        if (number < 1 || q.isEmpty()) return false;
        const int base = majorOrPerfectSemis (number);
        int off;
        if (isPerfectClass (number))
        {
            if (q == "P") off = 0; else if (q == "A") off = 1; else if (q == "d") off = -1; else if (q == "AA") off = 2; else if (q == "dd") off = -2; else return false;
        }
        else
        {
            if (q == "M") off = 0; else if (q == "m") off = -1; else if (q == "A") off = 1; else if (q == "d") off = -2; else if (q == "AA") off = 2; else if (q == "dd") off = -3; else return false;
        }
        out = { number, base + off };
        return true;
    }
    static Interval of (const char* s) { Interval v; parse (s, v); return v; }

    /** Interval from lo up to hi (if hi is below lo, they are swapped). */
    static Interval between (Note a, Note b)
    {
        if (b.diatonic() < a.diatonic() || (b.diatonic() == a.diatonic() && b.midi() < a.midi())) std::swap (a, b);
        return { b.diatonic() - a.diatonic() + 1, b.midi() - a.midi() };
    }
    /** Simple form (compound intervals reduced by octaves, an octave stays an octave). */
    Interval simple() const
    {
        if (number <= 8) return *this;
        Interval r = *this;
        while (r.number > 8) { r.number -= 7; r.semis -= 12; }
        return r;
    }
    /** Inversion of a simple interval: numbers add to 9, M<->m, A<->d, P stays P. */
    Interval inverted() const
    {
        const auto s = simple();
        return { 9 - s.number, 12 - s.semis };
    }
};

inline Note transpose (const Note& n, const Interval& iv, bool up = true)
{
    const int steps = (iv.number - 1) * (up ? 1 : -1);
    const int d = n.diatonic() + steps;
    Note r;
    r.letter = mod7 (d);
    r.oct = (d - r.letter) / 7;
    const int target = n.midi() + (up ? iv.semis : -iv.semis);
    r.acc = target - (12 * (r.oct + 1) + naturalPc (r.letter));
    return r;
}
inline Note transpose (const Note& n, const char* iv, bool up = true) { return transpose (n, Interval::of (iv), up); }

// =================================================================================================== scales
struct ScaleType { const char* name; std::vector<const char*> steps; const char* aliases; };

inline const std::vector<ScaleType>& scaleTypes()
{
    static const std::vector<ScaleType> t {
        { "major",            { "P1", "M2", "M3", "P4", "P5", "M6", "M7" }, "ionian" },
        { "natural minor",    { "P1", "M2", "m3", "P4", "P5", "m6", "m7" }, "minor|aeolian" },
        { "harmonic minor",   { "P1", "M2", "m3", "P4", "P5", "m6", "M7" }, "" },
        { "melodic minor",    { "P1", "M2", "m3", "P4", "P5", "M6", "M7" }, "jazz minor" },
        { "dorian",           { "P1", "M2", "m3", "P4", "P5", "M6", "m7" }, "" },
        { "phrygian",         { "P1", "m2", "m3", "P4", "P5", "m6", "m7" }, "" },
        { "lydian",           { "P1", "M2", "M3", "A4", "P5", "M6", "M7" }, "" },
        { "mixolydian",       { "P1", "M2", "M3", "P4", "P5", "M6", "m7" }, "" },
        { "locrian",          { "P1", "m2", "m3", "P4", "d5", "m6", "m7" }, "" },
        { "major pentatonic", { "P1", "M2", "M3", "P5", "M6" }, "" },
        { "minor pentatonic", { "P1", "m3", "P4", "P5", "m7" }, "" },
        { "blues",            { "P1", "m3", "P4", "d5", "P5", "m7" }, "minor blues" },
        { "major blues",      { "P1", "M2", "m3", "M3", "P5", "M6" }, "" },
        { "phrygian dominant",{ "P1", "m2", "M3", "P4", "P5", "m6", "m7" }, "spanish phrygian" },
        { "lydian dominant",  { "P1", "M2", "M3", "A4", "P5", "M6", "m7" }, "" },
        { "altered",          { "P1", "m2", "m3", "d4", "d5", "m6", "m7" }, "super locrian" },
        { "dorian b2",        { "P1", "m2", "m3", "P4", "P5", "M6", "m7" }, "phrygian #6" },
        { "lydian augmented", { "P1", "M2", "M3", "A4", "A5", "M6", "M7" }, "" },
        { "mixolydian b6",    { "P1", "M2", "M3", "P4", "P5", "m6", "m7" }, "aeolian dominant" },
        { "locrian #2",       { "P1", "M2", "m3", "P4", "d5", "m6", "m7" }, "half-diminished" },
        { "whole tone",       { "P1", "M2", "M3", "A4", "A5", "m7" }, "" },
        { "half-whole diminished", { "P1", "m2", "m3", "M3", "A4", "P5", "M6", "m7" }, "octatonic|dominant diminished" },
        { "whole-half diminished", { "P1", "M2", "m3", "P4", "d5", "m6", "M6", "M7" }, "diminished" },
        { "hungarian minor",  { "P1", "M2", "m3", "A4", "P5", "m6", "M7" }, "double harmonic minor" },
        { "double harmonic",  { "P1", "m2", "M3", "P4", "P5", "m6", "M7" }, "byzantine" },
    };
    return t;
}

inline const ScaleType* findScale (juce::String name)
{
    name = name.trim().toLowerCase();
    for (auto& s : scaleTypes())
    {
        if (name == s.name) return &s;
        for (auto& a : juce::StringArray::fromTokens (s.aliases, "|", "")) if (a.isNotEmpty() && name == a) return &s;
    }
    return nullptr;
}

inline std::vector<Note> scale (const Note& tonic, const ScaleType& t)
{
    std::vector<Note> r;
    for (auto* s : t.steps) r.push_back (transpose (tonic, s));
    return r;
}
inline std::vector<Note> scale (const Note& tonic, const char* name) { if (auto* t = findScale (name)) return scale (tonic, *t); return {}; }

// =================================================================================================== keys
struct Key
{
    Note tonic;
    bool minor = false;

    /** Position on the circle of fifths: C major = 0, G = 1, F = -1 ... (minor keys use their relative major). */
    int fifths() const
    {
        static const int letterFifths[7] = { 0, 2, 4, -1, 1, 3, 5 };   // C D E F G A B
        Note major = minor ? transpose (tonic, "m3") : tonic;
        return letterFifths[major.letter] + 7 * major.acc;
    }
    int sharps() const { return std::max (0, fifths()); }
    int flats() const { return std::max (0, -fifths()); }
    bool theoretical() const { return std::abs (fifths()) > 7; }
    /** The accidentals of the key signature, in order (F# C# G#... or Bb Eb Ab...). */
    std::vector<Note> signature() const
    {
        std::vector<Note> r;
        const int f = fifths();
        static const int sharpOrder[7] = { 3, 0, 4, 1, 5, 2, 6 };   // F C G D A E B
        static const int flatOrder[7] = { 6, 2, 5, 1, 4, 0, 3 };    // B E A D G C F
        if (f > 0) for (int i = 0; i < std::min (f, 14); ++i) r.push_back ({ sharpOrder[i % 7], i < 7 ? 1 : 2, 4 });
        if (f < 0) for (int i = 0; i < std::min (-f, 14); ++i) r.push_back ({ flatOrder[i % 7], i < 7 ? -1 : -2, 4 });
        return r;
    }
    std::vector<Note> notes() const { return scale (tonic, minor ? "natural minor" : "major"); }
    Key relative() const { return minor ? Key { transpose (tonic, "m3"), false } : Key { transpose (tonic, "m3", false), true }; }
    Key parallel() const { return { tonic, ! minor }; }
    juce::String name (bool pretty = false) const { return tonic.name (false, pretty) + (minor ? " minor" : " major"); }
    juce::String shortName() const { return tonic.name() + (minor ? "m" : ""); }

    /** "C", "Am", "F# minor", "Bb major", "ebm". */
    static bool parse (juce::String s, Key& out)
    {
        s = s.trim();
        bool minor = false;
        auto lower = s.toLowerCase();
        if (lower.endsWith (" minor")) { minor = true; s = s.dropLastCharacters (6); }
        else if (lower.endsWith (" major")) { s = s.dropLastCharacters (6); }
        else if (lower.endsWith ("min")) { minor = true; s = s.dropLastCharacters (3); }
        else if (s.endsWith ("m")) { minor = true; s = s.dropLastCharacters (1); }
        Note t; t.oct = 4;
        if (! Note::parse (s, t)) return false;
        out = { t, minor };
        return true;
    }
};

/** The 15 named major keys around the circle, from 7 flats to 7 sharps. */
inline std::vector<Key> circleMajors()
{
    std::vector<Key> r;
    Note n = Note::of ("Cb");
    for (int i = 0; i < 15; ++i) { r.push_back ({ n, false }); n = transpose (n, "P5"); n.oct = 4; }
    return r;
}

// =================================================================================================== chords
struct ChordType { const char* suffix; std::vector<const char*> iv; const char* name; const char* aliases; };

inline const std::vector<ChordType>& chordTypes()
{
    static const std::vector<ChordType> t {
        { "",       { "P1", "M3", "P5" }, "major triad", "maj|M" },
        { "m",      { "P1", "m3", "P5" }, "minor triad", "min|-" },
        { "dim",    { "P1", "m3", "d5" }, "diminished triad", "\xc2\xb0|o" },
        { "aug",    { "P1", "M3", "A5" }, "augmented triad", "+" },
        { "sus2",   { "P1", "M2", "P5" }, "suspended 2nd", "" },
        { "sus4",   { "P1", "P4", "P5" }, "suspended 4th", "sus" },
        { "5",      { "P1", "P5" }, "power chord", "" },
        { "6",      { "P1", "M3", "P5", "M6" }, "major 6th", "" },
        { "m6",     { "P1", "m3", "P5", "M6" }, "minor 6th", "" },
        { "7",      { "P1", "M3", "P5", "m7" }, "dominant 7th", "dom7" },
        { "maj7",   { "P1", "M3", "P5", "M7" }, "major 7th", "M7|\xce\x94|\xce\x94" "7" },
        { "m7",     { "P1", "m3", "P5", "m7" }, "minor 7th", "min7|-7" },
        { "m7b5",   { "P1", "m3", "d5", "m7" }, "half-diminished 7th", "\xc3\xb8|\xc3\xb8" "7" },
        { "dim7",   { "P1", "m3", "d5", "d7" }, "diminished 7th", "\xc2\xb0" "7|o7" },
        { "mMaj7",  { "P1", "m3", "P5", "M7" }, "minor-major 7th", "m(maj7)|mM7" },
        { "aug7",   { "P1", "M3", "A5", "m7" }, "augmented 7th", "7#5|+7" },
        { "maj7#5", { "P1", "M3", "A5", "M7" }, "augmented major 7th", "+maj7" },
        { "7sus4",  { "P1", "P4", "P5", "m7" }, "dominant 7 sus4", "7sus" },
        { "add9",   { "P1", "M3", "P5", "M9" }, "add 9", "add2" },
        { "madd9",  { "P1", "m3", "P5", "M9" }, "minor add 9", "m(add9)" },
        { "6/9",    { "P1", "M3", "P5", "M6", "M9" }, "6/9", "69" },
        { "9",      { "P1", "M3", "P5", "m7", "M9" }, "dominant 9th", "" },
        { "maj9",   { "P1", "M3", "P5", "M7", "M9" }, "major 9th", "M9" },
        { "m9",     { "P1", "m3", "P5", "m7", "M9" }, "minor 9th", "" },
        { "7b9",    { "P1", "M3", "P5", "m7", "m9" }, "dominant 7 flat 9", "" },
        { "7#9",    { "P1", "M3", "P5", "m7", "A9" }, "dominant 7 sharp 9", "" },
        { "7b5",    { "P1", "M3", "d5", "m7" }, "dominant 7 flat 5", "" },
        { "7#11",   { "P1", "M3", "P5", "m7", "M9", "A11" }, "dominant 7 sharp 11", "9#11" },
        { "7b13",   { "P1", "M3", "P5", "m7", "m13" }, "dominant 7 flat 13", "" },
        { "7alt",   { "P1", "M3", "m7", "A9", "m13" }, "altered dominant (7#9b13 voicing)", "alt" },
        { "11",     { "P1", "P5", "m7", "M9", "P11" }, "dominant 11th (3rd left out)", "" },
        { "m11",    { "P1", "m3", "P5", "m7", "M9", "P11" }, "minor 11th", "" },
        { "maj7#11",{ "P1", "M3", "P5", "M7", "M9", "A11" }, "major 7 sharp 11 (lydian)", "maj9#11" },
        { "13",     { "P1", "M3", "P5", "m7", "M9", "M13" }, "dominant 13th (11th left out)", "" },
        { "m13",    { "P1", "m3", "P5", "m7", "M9", "M13" }, "minor 13th (11th left out)", "" },
        { "maj13",  { "P1", "M3", "P5", "M7", "M9", "M13" }, "major 13th (11th left out)", "" },
    };
    return t;
}

struct Chord
{
    Note root;
    const ChordType* type = nullptr;
    bool hasBass = false;
    Note bass;
    juce::String label;   // optional display label (Roman numeral etc.)
    std::vector<Note> customNotes;   // chords not built from a root (augmented sixths): bass first

    bool valid() const { return type != nullptr || ! customNotes.empty(); }
    std::vector<Note> notes() const
    {
        if (! customNotes.empty()) return customNotes;
        std::vector<Note> r;
        if (type == nullptr) return r;
        for (auto* i : type->iv) r.push_back (transpose (root, i));
        return r;
    }
    std::vector<int> pcs() const { std::vector<int> r; for (auto& n : notes()) r.push_back (n.pc()); if (hasBass) r.push_back (bass.pc()); std::sort (r.begin(), r.end()); r.erase (std::unique (r.begin(), r.end()), r.end()); return r; }
    juce::String symbol (bool pretty = false) const
    {
        if (! customNotes.empty()) return label;
        if (type == nullptr) return "?";
        juce::String s = root.name (false, pretty) + type->suffix;
        if (hasBass) s << "/" << bass.name (false, pretty);
        return s;
    }
    int bassPc() const { return hasBass ? bass.pc() : root.pc(); }

    /** Close-position MIDI notes: root near `rootMidiLow` (or the slash bass in the bass), the rest stacked above. */
    std::vector<int> voicing (int lowest = 48, bool addBassOctave = false) const
    {
        std::vector<int> r;
        auto ns = notes();
        if (ns.empty()) return r;
        int base = ns[0].midi();
        while (base < lowest) base += 12;
        while (base >= lowest + 12) base -= 12;
        for (auto& n : ns) r.push_back (base + (n.midi() - ns[0].midi()));
        if (hasBass)
        {
            int b = bass.midi();
            while (b >= r.front()) b -= 12;
            while (b < r.front() - 12) b += 12;
            r.insert (r.begin(), b);
        }
        else if (addBassOctave) r.insert (r.begin(), r.front() - 12);
        return r;
    }

    /** "C", "F#m7", "Bbmaj9", "G/B", "Ebm7b5", "C°7". */
    static bool parse (juce::String s, Chord& out)
    {
        s = s.trim();
        Chord c;
        const int slash = s.lastIndexOfChar ('/');
        if (slash > 0)
        {
            const auto after = s.substring (slash + 1);
            Note b; b.oct = 3;
            if (Note::parse (after, b) && after.trim().length() <= 3) { c.hasBass = true; c.bass = b; s = s.substring (0, slash); }
        }
        if (s.isEmpty()) return false;
        int i = 1;
        while (i < s.length() && (s[i] == '#' || s[i] == 'b' || s[i] == juce::juce_wchar (0x266F) || s[i] == juce::juce_wchar (0x266D))) ++i;
        // "b" right after the letter is a flat unless what follows only works as a suffix (never the case here)
        Note r; r.oct = 4;
        if (! Note::parse (s.substring (0, i), r)) return false;
        const auto suf = s.substring (i);
        const ChordType* best = nullptr;
        for (auto& t : chordTypes())
        {
            if (suf == t.suffix) { best = &t; break; }
            for (auto& a : juce::StringArray::fromTokens (juce::CharPointer_UTF8 (t.aliases), "|", ""))
                if (a.isNotEmpty() && suf == a) best = &t;
            if (best != nullptr) break;
        }
        if (best == nullptr) return false;
        c.root = r; c.type = best;
        if (c.hasBass) { c.bass.oct = 3; }
        out = c;
        return true;
    }
    static Chord of (const char* s) { Chord c; parse (juce::CharPointer_UTF8 (s), c); return c; }

    /** Name a set of pitch classes (lowest note first matters for inversions). Returns false if no match. */
    static bool identify (const std::vector<int>& midiNotes, Chord& out, const Key* key = nullptr)
    {
        if (midiNotes.empty()) return false;
        std::vector<int> pcs;
        for (int m : midiNotes) pcs.push_back (mod12 (m));
        std::sort (pcs.begin(), pcs.end()); pcs.erase (std::unique (pcs.begin(), pcs.end()), pcs.end());
        const int bassPc = mod12 (*std::min_element (midiNotes.begin(), midiNotes.end()));
        int bestScore = -1;
        for (int root = 0; root < 12; ++root)
            for (auto& t : chordTypes())
            {
                std::vector<int> want;
                Note rn = Note::fromMidi (60 + root, key != nullptr && key->fifths() < 0);
                for (auto* iv : t.iv) want.push_back (mod12 (root + Interval::of (iv).semis));
                std::sort (want.begin(), want.end()); want.erase (std::unique (want.begin(), want.end()), want.end());
                if (want != pcs) continue;
                const int score = (root == bassPc ? 10 : 0) + (int) (20 - std::strlen (t.suffix));
                if (score > bestScore)
                {
                    bestScore = score;
                    Chord c; c.root = rn; c.type = &t;
                    if (root != bassPc) { c.hasBass = true; c.bass = Note::fromMidi (bassPc + 48, key != nullptr && key->fifths() < 0); }
                    out = c;
                }
            }
        return bestScore >= 0;
    }
};

// =================================================================================================== Roman numerals
/** Parses Roman numerals in a key: I ii iii IV V vi vii°, with 7 / maj7 / ø7 / °7, inversion figures (6 64 65 43 42 2),
    accidentals (bVII, #iv°7), applied chords (V7/V, viio7/vi), and N6, It+6, Fr+6, Ger+6. */
inline bool parseRoman (juce::String s, const Key& key, Chord& out)
{
    s = s.trim();
    const auto original = s;
    // applied chords
    const int slash = s.indexOfChar ('/');
    if (slash > 0 && ! s.startsWith ("Ger") && ! s.startsWith ("Fr") && ! s.startsWith ("It"))
    {
        Chord target;
        if (! parseRoman (s.substring (slash + 1), key, target)) return false;
        const bool targetMinor = target.type != nullptr && juce::String (target.type->suffix).startsWith ("m") && ! juce::String (target.type->suffix).startsWith ("maj");
        Key tk { target.root, targetMinor };
        if (! parseRoman (s.substring (0, slash), tk, out)) return false;
        out.label = original;
        return true;
    }
    auto tonic = key.tonic;
    auto deg = [&] (int d) { return key.notes()[(size_t) d]; };
    auto build = [&] (std::vector<Note> ns, Note bass) -> bool
    {
        // find a chord type matching these notes from their first note
        std::vector<int> want; for (auto& n : ns) want.push_back (mod12 (n.pc() - ns[0].pc()));
        std::sort (want.begin(), want.end());
        for (auto& t : chordTypes())
        {
            std::vector<int> have; for (auto* iv : t.iv) have.push_back (mod12 (Interval::of (iv).semis));
            std::sort (have.begin(), have.end());
            if (have == want) { out.root = ns[0]; out.type = &t; break; }
        }
        out.hasBass = bass.pc() != ns[0].pc(); out.bass = bass; out.label = original;
        return out.type != nullptr;
    };
    if (s.startsWith ("It+6") || s.startsWith ("Ger+6") || s.startsWith ("Fr+6"))
    {
        // built on le (flat 6) in the bass, with fi (raised 4) making the augmented 6th above it:
        // It+6 = le do fi, Fr+6 = le do re fi, Ger+6 = le do me fi (in C: Ab C F#, Ab C D F#, Ab C Eb F#)
        Note le = transpose (tonic, "m6"); le.oct = tonic.oct - 1;
        const Note doN = transpose (le, "M3"), fi = transpose (tonic, "A4");
        std::vector<Note> ns { le, doN, fi };
        if (s.startsWith ("Fr")) ns = { le, doN, transpose (tonic, "M2"), fi };
        if (s.startsWith ("Ger")) ns = { le, doN, transpose (le, "P5"), fi };
        out = {};
        out.root = le; out.customNotes = ns; out.label = original;
        return true;
    }
    bool neapolitan = false;
    if (s.startsWith ("N")) { neapolitan = true; s = "bII" + s.substring (1); }
    int acc = 0;
    while (s.startsWith ("b") || s.startsWith ("#")) { acc += s.startsWith ("#") ? 1 : -1; s = s.substring (1); }
    static const char* nums[7] = { "VII", "III", "IV", "VI", "II", "V", "I" };
    static const int vals[7] = { 7, 3, 4, 6, 2, 5, 1 };
    int degree = 0, len = 0; bool upper = false;
    for (int i = 0; i < 7 && degree == 0; ++i)
    {
        const juce::String n (nums[i]);
        if (s.startsWith (n)) { degree = vals[i]; len = n.length(); upper = true; }
        else if (s.startsWith (n.toLowerCase())) { degree = vals[i]; len = n.length(); upper = false; }
    }
    if (degree == 0) return false;
    auto rest = s.substring (len);
    Note root = deg (degree - 1);
    if (key.minor && degree == 7 && ! upper) root = transpose (tonic, "M7");     // vii° in minor uses the leading tone
    root.acc += acc;
    // quality + seventh
    juce::String q = upper ? "M" : "m";
    if (rest.startsWith (juce::CharPointer_UTF8 ("\xc2\xb0")) || rest.startsWith ("o")) { q = "d"; rest = rest.substring (1); }
    else if (rest.startsWith (juce::CharPointer_UTF8 ("\xc3\xb8"))) { q = "h"; rest = rest.substring (1); }
    else if (rest.startsWith ("+") && ! rest.startsWith ("+6")) { q = "A"; rest = rest.substring (1); }
    bool seventh = false, maj7 = false;
    if (rest.startsWith ("maj7") || rest.startsWith ("M7")) { seventh = maj7 = true; rest = rest.substring (rest.startsWith ("maj7") ? 4 : 2); }
    juce::String fig = rest;
    if (fig == "7" || fig == "65" || fig == "43" || fig == "42" || fig == "2") seventh = true;
    std::vector<const char*> iv;
    if (q == "M") iv = { "P1", "M3", "P5" }; else if (q == "m") iv = { "P1", "m3", "P5" }; else if (q == "d" || q == "h") iv = { "P1", "m3", "d5" }; else iv = { "P1", "M3", "A5" };
    if (seventh)
    {
        if (maj7) iv.push_back ("M7");
        else if (q == "d") iv.push_back ("d7");
        else if (q == "A") iv.push_back ("m7");
        else iv.push_back ("m7");   // V7 = dominant, ii7 = minor 7, viiø7 = half-diminished
    }
    std::vector<Note> ns; for (auto* i : iv) ns.push_back (transpose (root, i));
    int inv = 0;
    if (fig == "6" || fig == "65") inv = 1; else if (fig == "64" || fig == "43") inv = 2; else if (fig == "42" || fig == "2") inv = 3;
    if (neapolitan && fig.isEmpty()) inv = 0;
    const Note bass = ns[(size_t) std::min (inv, (int) ns.size() - 1)];
    return build (ns, bass);
}

/** The diatonic triad / seventh numerals of a key (lower case = minor, ° = diminished, + = augmented). */
inline juce::StringArray diatonicNumerals (bool minor, bool sevenths, bool harmonicMinorDominant = true)
{
    if (! minor) return sevenths ? juce::StringArray { "Imaj7", "ii7", "iii7", "IVmaj7", "V7", "vi7", juce::CharPointer_UTF8 ("vii\xc3\xb8" "7") }
                                 : juce::StringArray { "I", "ii", "iii", "IV", "V", "vi", juce::CharPointer_UTF8 ("vii\xc2\xb0") };
    if (sevenths) return { "i7", juce::CharPointer_UTF8 ("ii\xc3\xb8" "7"), "IIImaj7", "iv7", harmonicMinorDominant ? "V7" : "v7", "VImaj7",
                           harmonicMinorDominant ? juce::String (juce::CharPointer_UTF8 ("vii\xc2\xb0" "7")) : juce::String ("VII7") };
    return { "i", juce::CharPointer_UTF8 ("ii\xc2\xb0"), "III", "iv", harmonicMinorDominant ? "V" : "v", "VI", harmonicMinorDominant ? juce::String (juce::CharPointer_UTF8 ("vii\xc2\xb0")) : juce::String ("VII") };
}

// =================================================================================================== voice leading
/** Voices a chord so it moves as little as possible from `prev` (upper voices), keeping a bass note below. */
inline std::vector<int> voiceLead (const Chord& c, const std::vector<int>& prev, int center = 62, int bassLow = 36)
{
    std::vector<int> pcs; for (auto& n : c.notes()) pcs.push_back (n.pc());
    if (pcs.size() > 4) { // leave out the 5th first on big chords
        std::vector<int> keep; const int fifth = mod12 (c.root.pc() + 7);
        for (int p : pcs) if (p != fifth || pcs.size() <= 4) keep.push_back (p);
        if (keep.size() >= 3) pcs = keep;
    }
    std::vector<int> best; double bestCost = 1e9;
    const int n = (int) pcs.size();
    // try every inversion and two octaves
    for (int inv = 0; inv < n; ++inv)
        for (int base = center - 14; base <= center + 2; ++base)
        {
            if (mod12 (base) != pcs[(size_t) inv]) continue;
            std::vector<int> v { base };
            for (int k = 1; k < n; ++k)
            {
                int m = v.back() + 1;
                while (mod12 (m) != pcs[(size_t) ((inv + k) % n)]) ++m;
                v.push_back (m);
            }
            double cost = 0;
            if (prev.empty()) { double avg = 0; for (int m : v) avg += m; avg /= v.size(); cost = std::abs (avg - center); }
            else for (int m : v) { int d = 99; for (int p : prev) d = std::min (d, std::abs (m - p)); cost += d; }
            if (v.front() < 52) cost += (52 - v.front()) * 2.0;   // no muddy close voicings low down
            if (cost < bestCost) { bestCost = cost; best = v; }
        }
    int b = c.bassPc();
    int bm = bassLow + mod12 (b - bassLow);
    best.insert (best.begin(), bm);
    return best;
}

// =================================================================================================== pitch-class sets
/** Normal order (Rahn / Straus convention). */
inline std::vector<int> normalOrder (std::vector<int> pcs)
{
    for (auto& p : pcs) p = mod12 (p);
    std::sort (pcs.begin(), pcs.end()); pcs.erase (std::unique (pcs.begin(), pcs.end()), pcs.end());
    const int n = (int) pcs.size();
    if (n <= 1) return pcs;
    std::vector<int> best;
    for (int r = 0; r < n; ++r)
    {
        std::vector<int> rot;
        for (int k = 0; k < n; ++k) rot.push_back (pcs[(size_t) ((r + k) % n)]);
        if (best.empty()) { best = rot; continue; }
        // compare spans from first to last, then first to second-to-last, ...
        bool better = false, decided = false;
        for (int k = n - 1; k >= 1 && ! decided; --k)
        {
            const int a = mod12 (rot[(size_t) k] - rot[0]), b = mod12 (best[(size_t) k] - best[0]);
            if (a != b) { better = a < b; decided = true; }
        }
        if (! decided) better = rot[0] < best[0];
        if (better) best = rot;
    }
    return best;
}
/** Prime form: the more packed of normal order and its inversion, transposed to start on 0. */
inline std::vector<int> primeForm (const std::vector<int>& pcs)
{
    auto zero = [] (std::vector<int> v) { const int f = v.empty() ? 0 : v[0]; for (auto& x : v) x = mod12 (x - f); return v; };
    auto a = zero (normalOrder (pcs));
    std::vector<int> invd; for (int p : pcs) invd.push_back (mod12 (-p));
    auto b = zero (normalOrder (invd));
    for (size_t k = a.size(); k-- > 1;) if (a[k] != b[k]) return a[k] < b[k] ? a : b;
    return a;
}
inline juce::String setText (const std::vector<int>& v)
{
    juce::String s = "(";
    for (auto x : v) s << (x == 10 ? "t" : x == 11 ? "e" : juce::String (x));
    return s + ")";
}

/** Negative harmony: mirror pitch classes around the axis between the tonic and its fifth. */
inline int negative (int pc, int tonicPc) { return mod12 (2 * tonicPc + 7 - pc); }

// =================================================================================================== rhythm
struct RhythmEvent { double beat = 0, length = 1; bool rest = false; };
/** "q q e e q", "h. q", "e e e3 e3 e3", "s s s s", dotted '.', triplets '3'. Units: w h q e s t(32nd). Rests: r prefix (rq). */
inline std::vector<RhythmEvent> parseRhythm (const juce::String& text)
{
    std::vector<RhythmEvent> r;
    double t = 0;
    for (auto tok : juce::StringArray::fromTokens (text, " ", ""))
    {
        tok = tok.trim();
        if (tok.isEmpty()) continue;
        bool rest = false, tie = false;
        if (tok.startsWith ("r")) { rest = true; tok = tok.substring (1); }
        if (tok.startsWith ("_")) { tie = true; tok = tok.substring (1); }
        double len = 0;
        switch (tok[0]) { case 'w': len = 4; break; case 'h': len = 2; break; case 'q': len = 1; break; case 'e': len = 0.5; break; case 's': len = 0.25; break; case 't': len = 0.125; break; default: len = 0; }
        if (len == 0) continue;
        auto mods = tok.substring (1);
        if (mods.contains ("..")) len *= 1.75; else if (mods.contains (".")) len *= 1.5;
        if (mods.contains ("3")) len *= 2.0 / 3.0;
        if (tie && ! r.empty()) { r.back().length += len; t += len; continue; }
        r.push_back ({ t, len, rest });
        t += len;
    }
    return r;
}
/** Step grid "x..x..x.x...x..." (16ths by default): x = hit, X = accent, . = rest. */
inline std::vector<RhythmEvent> parseGrid (const juce::String& g, double stepBeats = 0.25)
{
    std::vector<RhythmEvent> r;
    int i = 0;
    for (auto c : g)
    {
        if (c == ' ' || c == '|') continue;
        if (c == 'x' || c == 'X') r.push_back ({ i * stepBeats, stepBeats, false });
        ++i;
    }
    return r;
}
} // namespace gth
