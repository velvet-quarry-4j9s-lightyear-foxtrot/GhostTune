#pragma once
// Turns a QuizSpec into a concrete question (with fresh random values for generated ones) and grades answers.
#include "Theory.h"
#include "Lesson.h"
#include <juce_core/juce_core.h>
#include <set>

namespace gth
{
struct Question
{
    enum Input { choice, keysSet, keysSeq, taps };
    Input input = choice;
    juce::String prompt, explain, reveal, id;
    juce::StringArray options;
    int correct = -1;
    // what plays when you press LISTEN (each step is a set of MIDI notes)
    std::vector<std::vector<int>> steps;
    std::vector<double> stepBeats;
    double bpm = 90;
    bool rhythmClicks = false;   // play steps as percussion clicks (tap questions)
    bool autoPlay = false;
    // keyboard answers
    std::vector<int> wantPcs;    // set (keysSet) or ordered (keysSeq)
    int wantBassPc = -1;
    // tap answers
    std::vector<double> wantOnsets;  // beats
    // pictures
    std::vector<int> showKeys;
    std::vector<Note> showStaff;
    juce::String staffClef = "treble";
    bool valid = true;
};

namespace qz
{
inline const juce::StringArray& commonRoots() { static const juce::StringArray r { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" }; return r; }

inline juce::String noteList (const std::vector<Note>& ns, bool pretty = true)
{
    juce::StringArray a; for (auto& n : ns) a.add (n.name (false, pretty));
    return a.joinIntoString (" ");
}
inline std::vector<int> midiOf (const std::vector<Note>& ns) { std::vector<int> r; for (auto& n : ns) r.push_back (n.midi()); return r; }
template <typename T> void shuffleWithAnswer (juce::StringArray& opts, int& correct, juce::Random& rnd)
{
    const auto ans = opts[correct];
    for (int i = opts.size() - 1; i > 0; --i) { const int j = rnd.nextInt (i + 1); opts.getReference (i).swapWith (opts.getReference (j)); }
    correct = opts.indexOf (ans);
}
inline void finishChoices (Question& q, juce::StringArray opts, juce::Random& rnd, int maxOptions = 4)
{
    // opts[0] is the answer; remove duplicates, cap, shuffle
    juce::StringArray uniq;
    for (auto& o : opts) if (o.isNotEmpty() && ! uniq.contains (o)) uniq.add (o);
    while (uniq.size() > maxOptions) uniq.remove (uniq.size() - 1);
    int c = 0;
    shuffleWithAnswer<int> (uniq, c, rnd);
    q.options = uniq; q.correct = c;
}
inline juce::String intervalText (const Interval& iv) { return iv.longName() + " (" + iv.shortName() + ")"; }

inline const std::map<juce::String, juce::String>& earChordNames()
{
    static const std::map<juce::String, juce::String> m {
        { "major", "" }, { "minor", "m" }, { "dim", "dim" }, { "aug", "aug" }, { "sus2", "sus2" }, { "sus4", "sus4" },
        { "maj7", "maj7" }, { "7", "7" }, { "m7", "m7" }, { "m7b5", "m7b5" }, { "dim7", "dim7" }, { "mMaj7", "mMaj7" },
        { "6", "6" }, { "m6", "m6" }, { "add9", "add9" }, { "9", "9" }, { "maj9", "maj9" }, { "m9", "m9" }, { "power", "5" } };
    return m;
}
inline juce::String earChordLabel (const juce::String& k)
{
    static const std::map<juce::String, juce::String> m { { "major", "Major" }, { "minor", "Minor" }, { "dim", "Diminished" }, { "aug", "Augmented" },
        { "sus2", "Sus2" }, { "sus4", "Sus4" }, { "maj7", "Major 7th" }, { "7", "Dominant 7th" }, { "m7", "Minor 7th" }, { "m7b5", "Half-diminished (m7b5)" },
        { "dim7", "Diminished 7th" }, { "mMaj7", "Minor-major 7th" }, { "6", "Major 6th" }, { "m6", "Minor 6th" }, { "add9", "Add 9" }, { "9", "Dominant 9th" },
        { "maj9", "Major 9th" }, { "m9", "Minor 9th" }, { "power", "Power chord (5)" } };
    auto it = m.find (k); return it == m.end() ? k : it->second;
}
inline const ChordType* typeBySuffix (const juce::String& suf) { for (auto& t : chordTypes()) if (suf == t.suffix) return &t; return nullptr; }

inline Chord randomChord (const juce::StringArray& suffixes, juce::Random& rnd)
{
    Chord c;
    for (int tries = 0; tries < 20; ++tries)
    {
        juce::String sym = commonRoots()[rnd.nextInt (commonRoots().size())] + suffixes[rnd.nextInt (suffixes.size())];
        if (Chord::parse (sym, c)) return c;
    }
    Chord::parse ("C", c);
    return c;
}

/** Wrong spellings for a set of notes: enharmonic respelling, one chord tone a half step off (same letter), etc. */
inline juce::StringArray spellingDistractors (const std::vector<Note>& ns, juce::Random& rnd, bool isScale)
{
    juce::StringArray out;
    if (ns.size() < 2) return out;
    // 1) enharmonic respelling of one non-root note
    for (int tries = 0; tries < 10 && out.size() < 1; ++tries)
    {
        auto v = ns; const int i = 1 + rnd.nextInt ((int) v.size() - 1);
        Note& n = v[(size_t) i];
        Note alt = n.acc >= 0 ? transpose (n, "d2") : transpose (n, "d2", false);   // C# -> Db, Db -> C#
        if (std::abs (alt.acc) <= 2 && ! alt.sameSpelling (n)) { n = alt; out.add (noteList (v)); }
    }
    // 2) one note a half step off with the same letter
    for (int tries = 0; tries < 10 && out.size() < 3; ++tries)
    {
        auto v = ns; const int i = 1 + rnd.nextInt ((int) v.size() - 1);
        v[(size_t) i].acc += rnd.nextBool() ? 1 : -1;
        if (std::abs (v[(size_t) i].acc) <= 2) { auto s = noteList (v); if (! out.contains (s)) out.add (s); }
    }
    // 3) for scales: everything spelled with the opposite accidentals
    if (isScale)
    {
        auto v = ns;
        for (auto& n : v) if (n.acc != 0) n = n.acc > 0 ? transpose (n, "d2") : transpose (n, "d2", false);
        out.add (noteList (v));
    }
    return out;
}

/** Items separated by | or , only (for things with spaces in them: "D harmonic minor, E major"). */
inline juce::StringArray splitList (const juce::String& spec)
{
    juce::StringArray items;
    for (auto& s : juce::StringArray::fromTokens (spec, "|,", "\"")) if (s.trim().isNotEmpty()) items.add (s.trim().unquoted());
    if (items.isEmpty()) items.add (spec.trim());
    return items;
}
/** Parses "progression" items like "I-IV-V-I". */
inline juce::StringArray splitItems (const juce::String& spec)
{
    juce::StringArray items;
    if (spec.containsChar ('|')) { for (auto& s : juce::StringArray::fromTokens (spec, "|", "")) if (s.trim().isNotEmpty()) items.add (s.trim()); }
    else for (auto& s : juce::StringArray::fromTokens (spec, " ", "\"")) if (s.trim().isNotEmpty()) items.add (s.trim().unquoted());
    return items;
}

inline Question make (const QuizSpec& s, juce::Random& rnd)
{
    Question q;
    q.explain = s.explain;
    q.id = s.type + ":" + s.sub + ":" + s.spec + ":" + s.prompt.substring (0, 40);
    const auto& t = s.type;
    if (t == "mc")
    {
        q.prompt = s.prompt;
        juce::StringArray opts = s.options; int c = s.correct;
        if (s.arg ("fixed") != "1" && ! opts.joinIntoString ("|").containsIgnoreCase ("all of the above")) shuffleWithAnswer<int> (opts, c, rnd);
        q.options = opts; q.correct = c; q.reveal = s.options[s.correct];
        return q;
    }
    if (t == "spell")
    {
        if (s.sub == "chord")
        {
            Chord c;
            auto items = splitItems (s.spec);
            if (items[0] == "random") { items.remove (0); c = randomChord (items, rnd); }
            else if (! Chord::parse (items[rnd.nextInt (items.size())], c)) { q.valid = false; return q; }
            const auto ns = c.notes();
            q.prompt = s.prompt.isNotEmpty() ? s.prompt : "How is " + c.symbol (true) + " spelled?";
            auto opts = spellingDistractors (ns, rnd, false); opts.insert (0, noteList (ns));
            finishChoices (q, opts, rnd);
            q.reveal = noteList (ns);
            juce::StringArray why;
            for (size_t i = 1; i < ns.size(); ++i) why.add (ns[i].name (false, true) + " = " + Interval::between (ns[0], ns[i]).longName());
            if (q.explain.isEmpty()) q.explain = c.symbol (true) + " (" + c.type->name + "): from " + ns[0].name (false, true) + ", " + why.joinIntoString (", ") + ". Each chord tone uses its own letter.";
            q.steps = { c.voicing (52) }; q.stepBeats = { 3 };
            return q;
        }
        if (s.sub == "scale")
        {
            auto items = splitList (s.spec);
            juce::String pick = items[rnd.nextInt (items.size())];
            if (pick.startsWith ("random"))
            {
                auto type = pick.fromFirstOccurrenceOf (" ", false, false).trim();
                pick = commonRoots()[rnd.nextInt (commonRoots().size())] + " " + (type.isEmpty() ? "major" : type);
            }
            Note tonic; tonic.oct = 4;
            const auto tName = pick.upToFirstOccurrenceOf (" ", false, false), sName = pick.fromFirstOccurrenceOf (" ", false, false);
            if (! Note::parse (tName, tonic) || findScale (sName) == nullptr) { q.valid = false; return q; }
            auto ns = scale (tonic, sName.toRawUTF8());
            q.prompt = s.prompt.isNotEmpty() ? s.prompt : "Which is the " + tonic.name (false, true) + " " + sName + " scale?";
            auto opts = spellingDistractors (ns, rnd, true); opts.insert (0, noteList (ns));
            finishChoices (q, opts, rnd);
            q.reveal = noteList (ns);
            for (auto& n : ns) { q.steps.push_back ({ n.midi() }); q.stepBeats.push_back (0.5); }
            q.steps.push_back ({ tonic.midi() + 12 }); q.stepBeats.push_back (1);
            return q;
        }
        if (s.sub == "key")
        {
            Key k; auto items = splitList (s.spec);
            juce::String pick = items[rnd.nextInt (items.size())];
            if (pick == "random") { auto all = circleMajors(); k = all[(size_t) (1 + rnd.nextInt (13))]; if (rnd.nextBool()) k = k.relative(); }
            else if (! Key::parse (pick, k)) { q.valid = false; return q; }
            auto sig = k.signature();
            auto sigText = [] (const std::vector<Note>& v) { if (v.empty()) return juce::String ("no sharps or flats"); return noteList (v); };
            q.prompt = s.prompt.isNotEmpty() ? s.prompt : "What's in the key signature of " + k.name (true) + "?";
            juce::StringArray opts { sigText (sig) };
            Key a = k, b = k;
            { auto all = circleMajors(); }
            // neighbours on the circle
            Key up { transpose (k.tonic, "P5"), k.minor }, dn { transpose (k.tonic, "P5", false), k.minor };
            opts.add (sigText (up.signature())); opts.add (sigText (dn.signature()));
            Key par = k.parallel(); opts.add (sigText (par.signature()));
            (void) a; (void) b;
            finishChoices (q, opts, rnd);
            q.reveal = sigText (sig);
            if (q.explain.isEmpty()) q.explain = k.name (true) + (sig.empty() ? " has no sharps or flats." : " has " + juce::String ((int) sig.size()) + (k.fifths() > 0 ? " sharp" : " flat") + (sig.size() > 1 ? "s" : "") + ", always added in the order " + (k.fifths() > 0 ? "F C G D A E B." : "B E A D G C F."));
            return q;
        }
    }
    if (t == "build")
    {
        q.input = Question::keysSet;
        if (s.sub == "chord")
        {
            Chord c; auto items = splitItems (s.spec);
            if (items[0] == "random") { items.remove (0); c = randomChord (items, rnd); }
            else if (! Chord::parse (items[rnd.nextInt (items.size())], c)) { q.valid = false; return q; }
            q.prompt = s.prompt.isNotEmpty() ? s.prompt : "Play " + c.symbol (true) + " on the keyboard (any octave, any order).";
            for (auto& n : c.notes()) q.wantPcs.push_back (n.pc());
            if (c.hasBass) { q.wantBassPc = c.bass.pc(); q.wantPcs.push_back (c.bass.pc()); q.prompt = s.prompt.isNotEmpty() ? s.prompt : "Play " + c.symbol (true) + ": " + c.bass.name (false, true) + " must be the lowest note."; }
            q.reveal = noteList (c.notes()) + (c.hasBass ? " (" + c.bass.name (false, true) + " in the bass)" : juce::String());
            q.steps = { c.voicing (52) }; q.stepBeats = { 3 };
        }
        else if (s.sub == "scale")
        {
            auto items = splitList (s.spec);
            juce::String pick = items[rnd.nextInt (items.size())];
            Note tonic; tonic.oct = 4;
            const auto tName = pick.upToFirstOccurrenceOf (" ", false, false), sName = pick.fromFirstOccurrenceOf (" ", false, false);
            if (! Note::parse (tName, tonic) || findScale (sName) == nullptr) { q.valid = false; return q; }
            auto ns = scale (tonic, sName.toRawUTF8());
            q.prompt = s.prompt.isNotEmpty() ? s.prompt : "Play every note of " + tonic.name (false, true) + " " + sName + " (any order).";
            for (auto& n : ns) q.wantPcs.push_back (n.pc());
            q.reveal = noteList (ns);
            for (auto& n : ns) { q.steps.push_back ({ n.midi() }); q.stepBeats.push_back (0.5); }
        }
        else
        {
            std::vector<Note> ns;
            for (auto& tok : juce::StringArray::fromTokens (s.spec, " ", "")) { Note n; if (Note::parse (tok, n)) ns.push_back (n); }
            q.prompt = s.prompt.isNotEmpty() ? s.prompt : "Play " + noteList (ns) + ".";
            for (auto& n : ns) q.wantPcs.push_back (n.pc());
            q.reveal = noteList (ns);
        }
        std::sort (q.wantPcs.begin(), q.wantPcs.end()); q.wantPcs.erase (std::unique (q.wantPcs.begin(), q.wantPcs.end()), q.wantPcs.end());
        return q;
    }
    if (t == "ear")
    {
        q.autoPlay = true;
        auto items = splitItems (s.spec);
        if (items.isEmpty()) { q.valid = false; return q; }
        if (s.sub == "interval")
        {
            const auto dirArg = s.arg ("dir", s.prompt == "down" || s.prompt == "harmonic" || s.prompt == "up" ? s.prompt : "up");
            const int k = rnd.nextInt (items.size());
            Interval iv; if (! Interval::parse (items[k], iv)) { q.valid = false; return q; }
            const int lo = 52 + rnd.nextInt (12);
            const bool down = dirArg == "down" || (dirArg == "mixed" && rnd.nextBool());
            const bool harm = dirArg == "harmonic";
            if (harm) { q.steps = { { lo, lo + iv.semis } }; q.stepBeats = { 2 }; }
            else if (down) { q.steps = { { lo + iv.semis }, { lo } }; q.stepBeats = { 1, 1.5 }; }
            else { q.steps = { { lo }, { lo + iv.semis } }; q.stepBeats = { 1, 1.5 }; }
            q.prompt = s.prompt.isNotEmpty() && s.prompt != "up" && s.prompt != "down" && s.prompt != "harmonic" ? s.prompt
                     : juce::String ("Listen. Which interval is it?") + (harm ? " (played together)" : down ? " (going down)" : " (going up)");
            juce::StringArray opts; for (auto& it : items) opts.add (Interval::of (it.toRawUTF8()).longName());
            q.options = opts; q.correct = k; q.reveal = iv.longName();
            return q;
        }
        if (s.sub == "chord" || s.sub == "seventh")
        {
            const int k = rnd.nextInt (items.size());
            auto it = earChordNames().find (items[k]);
            if (it == earChordNames().end()) { q.valid = false; return q; }
            Chord c; Chord::parse (commonRoots()[rnd.nextInt (12)] + it->second, c);
            auto v = c.voicing (50 + rnd.nextInt (8));
            q.steps = { v }; q.stepBeats = { 1.5 };
            for (int m : v) { q.steps.push_back ({ m }); q.stepBeats.push_back (0.4); }
            q.steps.push_back (v); q.stepBeats.push_back (2);
            q.prompt = s.prompt.isNotEmpty() ? s.prompt : "Listen. What kind of chord is it?";
            juce::StringArray opts; for (auto& i : items) opts.add (earChordLabel (i));
            q.options = opts; q.correct = k; q.reveal = earChordLabel (items[k]) + " (this one was " + c.symbol (true) + ")";
            return q;
        }
        if (s.sub == "progression")
        {
            const int k = rnd.nextInt (items.size());
            const auto prog = juce::StringArray::fromTokens (items[k], "-", "");
            const bool minor = prog[0].trim().startsWith ("i") && ! prog[0].trim().startsWith ("I");
            Key key; key.tonic = Note::fromMidi (60 + rnd.nextInt (12), rnd.nextBool()); key.minor = minor;
            std::vector<int> prev;
            for (auto& r : prog)
            {
                Chord c; if (! parseRoman (r.trim(), key, c)) { q.valid = false; return q; }
                auto v = voiceLead (c, prev); prev = std::vector<int> (v.begin() + 1, v.end());
                q.steps.push_back (v); q.stepBeats.push_back (2);
            }
            q.bpm = 100;
            q.prompt = s.prompt.isNotEmpty() ? s.prompt : "Listen. Which progression is it?";
            juce::StringArray opts; for (auto& i : items) opts.add (i.replace ("-", " - "));
            q.options = opts; q.correct = k; q.reveal = opts[k] + " (in " + key.name (true) + ")";
            return q;
        }
        if (s.sub == "cadence")
        {
            // hand-voiced in C, then moved to a random key (bass | upper voices)
            static const std::map<juce::String, std::vector<std::vector<int>>> phr {
                { "PAC",       { { 48, 64, 67, 72 }, { 53, 65, 69, 72 }, { 55, 65, 71, 74 }, { 48, 64, 67, 72 } } },
                { "IAC",       { { 48, 64, 67, 72 }, { 53, 65, 69, 72 }, { 55, 67, 71, 74 }, { 48, 67, 72, 76 } } },
                { "HC",        { { 48, 64, 67, 72 }, { 45, 64, 69, 72 }, { 50, 65, 69, 74 }, { 43, 67, 71, 74 } } },
                { "deceptive", { { 48, 64, 67, 72 }, { 53, 65, 69, 72 }, { 55, 65, 71, 74 }, { 45, 64, 69, 72 } } },
                { "plagal",    { { 48, 64, 67, 72 }, { 55, 62, 67, 71 }, { 48, 64, 67, 72 }, { 53, 65, 69, 72 }, { 48, 64, 67, 72 } } } };
            static const std::map<juce::String, juce::String> label { { "PAC", "Perfect authentic (V-I, tonic on top)" }, { "IAC", "Imperfect authentic (V-I, 3rd on top)" },
                { "HC", "Half cadence (ends on V)" }, { "deceptive", "Deceptive (V-vi)" }, { "plagal", "Plagal (IV-I, \"amen\")" } };
            const int k = rnd.nextInt (items.size());
            auto it = phr.find (items[k]);
            if (it == phr.end()) { q.valid = false; return q; }
            const int tr = rnd.nextInt (10) - 4;
            for (auto& ch : it->second) { std::vector<int> v; for (int m : ch) v.push_back (m + tr); q.steps.push_back (v); q.stepBeats.push_back (1.5); }
            q.stepBeats.back() = 3;
            q.bpm = 90;
            q.prompt = s.prompt.isNotEmpty() ? s.prompt : "Listen to how the phrase ends. Which cadence is it?";
            juce::StringArray opts; for (auto& i : items) { auto l = label.find (i); opts.add (l != label.end() ? l->second : i); }
            q.options = opts; q.correct = k; q.reveal = opts[k];
            return q;
        }
        if (s.sub == "scale")
        {
            const int k = rnd.nextInt (items.size());
            Note tonic = Note::fromMidi (57 + rnd.nextInt (7));
            auto ns = scale (tonic, items[k].toRawUTF8());
            if (ns.empty()) { q.valid = false; return q; }
            for (auto& n : ns) { q.steps.push_back ({ n.midi() }); q.stepBeats.push_back (0.5); }
            q.steps.push_back ({ tonic.midi() + 12 }); q.stepBeats.push_back (0.5);
            for (int i = (int) ns.size() - 1; i >= 0; --i) { q.steps.push_back ({ ns[(size_t) i].midi() }); q.stepBeats.push_back (i == 0 ? 1.5 : 0.5); }
            q.bpm = 110;
            q.prompt = s.prompt.isNotEmpty() ? s.prompt : "Listen. Which scale is it?";
            juce::StringArray opts; for (auto& i : items) opts.add (i.substring (0, 1).toUpperCase() + i.substring (1));
            q.options = opts; q.correct = k; q.reveal = opts[k];
            return q;
        }
    }
    if (t == "name")
    {
        if (s.sub == "note")
        {
            // a note on the staff: name it
            const auto clef = s.spec.contains ("bass") ? juce::String ("bass") : juce::String ("treble");
            const bool ledger = s.spec.contains ("ledger");
            const int lo = clef == "bass" ? (ledger ? 2 * 7 + 0 : 2 * 7 + 4) : (ledger ? 4 * 7 - 2 : 4 * 7 + 2);   // diatonic index
            const int span = ledger ? 13 : 9;
            const int d = lo + rnd.nextInt (span);
            Note n { mod7 (d), 0, d / 7 };
            if (s.spec.contains ("accidentals") && rnd.nextInt (3) == 0) n.acc = rnd.nextBool() ? 1 : -1;
            q.prompt = s.prompt.isNotEmpty() ? s.prompt : "Name this note (" + clef + " clef).";
            q.showStaff = { n }; q.staffClef = clef;
            juce::StringArray opts { n.name (false, true) };
            for (int k : { 1, -1, 2, -2, 3 }) { Note x { mod7 (n.letter + k), n.acc, 4 }; opts.add (x.name (false, true)); }
            finishChoices (q, opts, rnd);
            q.reveal = n.name (true, true);
            q.explain = clef == "treble" ? "Treble clef lines bottom to top: E G B D F. Spaces: F A C E." : "Bass clef lines bottom to top: G B D F A. Spaces: A C E G.";
            q.steps = { { n.midi() } }; q.stepBeats = { 1.5 };
            return q;
        }
        if (s.sub == "interval")
        {
            auto toks = juce::StringArray::fromTokens (s.spec, " ", "");
            Note a, b;
            if (toks[0] == "random" || toks.isEmpty())
            {
                static const char* pool[] = { "m2", "M2", "m3", "M3", "P4", "A4", "d5", "P5", "m6", "M6", "m7", "M7", "P8" };
                const int lim = toks.size() > 1 ? juce::jlimit (2, 13, toks[1].getIntValue()) : 13;
                a = Note::of ((qz::commonRoots()[rnd.nextInt (12)] + "4").toRawUTF8());
                b = transpose (a, pool[rnd.nextInt (lim)]);
                if (std::abs (b.acc) > 1) b = transpose (a, "P5");
            }
            else if (! Note::parse (toks[0], a, true) || ! Note::parse (toks[1], b, true)) { q.valid = false; return q; }
            const auto iv = Interval::between (a, b);
            q.prompt = s.prompt.isNotEmpty() ? s.prompt : "Name the interval from " + a.name (true, true) + " up to " + b.name (true, true) + ".";
            juce::StringArray opts { iv.longName() };
            // same number, other qualities
            for (int d : { -1, 1, -2 }) { Interval x { iv.number, iv.semis + d }; if (x.valid()) opts.add (x.longName()); }
            // same sound, other number (enharmonic)
            for (int d : { -1, 1 }) { Interval x { iv.number + d, iv.semis }; if (x.number >= 1 && x.valid()) opts.add (x.longName()); }
            finishChoices (q, opts, rnd);
            q.reveal = iv.longName();
            if (q.explain.isEmpty()) q.explain = "Count letters: " + a.name (false, true) + " to " + b.name (false, true) + " spans " + juce::String (iv.number) + " letter names (a " + Interval::ordinal (iv.number) + "). Count half steps: " + juce::String (iv.semis) + ". So it's a " + iv.longName() + ".";
            q.showStaff = { a, b };
            q.steps = { { a.midi() }, { b.midi() }, { a.midi(), b.midi() } }; q.stepBeats = { 1, 1, 2 };
            return q;
        }
        if (s.sub == "chord")
        {
            std::vector<int> ms; std::vector<Note> ns;
            for (auto& tok : juce::StringArray::fromTokens (s.spec, " ", "")) { Note n; if (Note::parse (tok, n, true)) { ns.push_back (n); ms.push_back (n.midi()); } }
            Chord c;
            if (! Chord::identify (ms, c)) { q.valid = false; return q; }
            // keep the spelling of the written notes for the answer
            for (auto& n : ns) if (n.pc() == c.root.pc()) { c.root = n; break; }
            if (c.hasBass) for (auto& n : ns) if (n.pc() == c.bass.pc()) { c.bass = n; break; }
            q.prompt = s.prompt.isNotEmpty() ? s.prompt : "What chord is this? (" + noteList (ns) + ", lowest note first)";
            juce::StringArray opts { c.symbol (true) };
            Chord rootPos = c; rootPos.hasBass = false; if (c.hasBass) opts.add (rootPos.symbol (true));
            for (auto* alt : { "", "m", "dim", "aug", "7", "maj7", "m7" })
            {
                Chord x = c; x.type = typeBySuffix (alt);
                if (x.type != nullptr && x.type != c.type) opts.add (x.symbol (true));
            }
            finishChoices (q, opts, rnd);
            q.reveal = c.symbol (true);
            q.showStaff = ns; q.steps = { ms }; q.stepBeats = { 3 };
            return q;
        }
        if (s.sub == "roman")
        {
            Key k; if (! Key::parse (s.arg ("key", "C"), k)) { q.valid = false; return q; }
            auto items = splitItems (s.spec);
            Chord c; if (! Chord::parse (items[rnd.nextInt (items.size())], c)) { q.valid = false; return q; }
            const auto nums = diatonicNumerals (k.minor, c.notes().size() >= 4);
            juce::String answer;
            for (auto& n : nums) { Chord x; if (parseRoman (n, k, x) && x.pcs() == c.pcs()) answer = n; }
            if (answer.isEmpty()) { q.valid = false; return q; }
            q.prompt = s.prompt.isNotEmpty() ? s.prompt : "In " + k.name (true) + ", what's the Roman numeral for " + c.symbol (true) + "?";
            juce::StringArray opts { answer };
            for (int i = 0; i < 6; ++i) opts.add (nums[rnd.nextInt (nums.size())]);
            finishChoices (q, opts, rnd);
            q.reveal = answer;
            q.steps = { c.voicing (52) }; q.stepBeats = { 2 };
            return q;
        }
    }
    if (t == "playback")
    {
        q.input = Question::keysSeq; q.autoPlay = true;
        std::vector<int> mel;
        auto toks = juce::StringArray::fromTokens (s.spec, " ", "");
        if (toks[0] == "random")
        {
            Key k; Key::parse (s.arg ("key", "C"), k);
            const int len = juce::jlimit (2, 8, s.arg ("len", "4").getIntValue());
            auto ns = k.notes(); int idx = 0;
            for (int i = 0; i < len; ++i)
            {
                idx = juce::jlimit (0, 7, idx + (i == 0 ? 0 : rnd.nextInt (5) - 2));
                const auto n = idx == 7 ? transpose (ns[0], "P8") : ns[(size_t) idx];
                mel.push_back (n.midi());
            }
        }
        else for (auto& tok : toks) { Note n; if (Note::parse (tok.upToFirstOccurrenceOf (":", false, false), n, true)) mel.push_back (n.midi()); }
        for (int m : mel) { q.steps.push_back ({ m }); q.stepBeats.push_back (0.75); q.wantPcs.push_back (mod12 (m)); }
        q.bpm = 90;
        q.prompt = s.prompt.isNotEmpty() ? s.prompt : "Listen, then play it back on the keyboard (" + juce::String ((int) mel.size()) + " notes, any octave).";
        juce::StringArray names; for (int m : mel) names.add (Note::fromMidi (m).name (false, true));
        q.reveal = names.joinIntoString (" ");
        return q;
    }
    if (t == "tap")
    {
        q.input = Question::taps; q.autoPlay = true; q.rhythmClicks = true;
        q.bpm = s.arg ("bpm", "80").getDoubleValue();
        auto ev = s.spec.startsWith ("grid ") ? parseGrid (s.spec.substring (5)) : parseRhythm (s.spec);
        for (auto& e : ev) if (! e.rest) q.wantOnsets.push_back (e.beat);
        double total = 0; for (auto& e : ev) total = std::max (total, e.beat + e.length);
        // steps: one per event (hits are clicks at their beat)
        double t0 = 0;
        for (auto& e : ev) { q.steps.push_back (e.rest ? std::vector<int> {} : std::vector<int> { 76 }); q.stepBeats.push_back (e.length); t0 += e.length; }
        q.prompt = s.prompt.isNotEmpty() ? s.prompt : "Listen (4 clicks count you in), then tap it back: click TAP, press the space bar, or play any key.";
        q.reveal = s.spec;
        return q;
    }
    if (t == "keysig")
    {
        Key k; auto items = splitList (s.spec);
        juce::String pick = items[rnd.nextInt (items.size())];
        if (pick == "random") { auto all = circleMajors(); k = all[(size_t) rnd.nextInt (15)]; if (rnd.nextBool()) k = k.relative(); }
        else if (! Key::parse (pick, k)) { q.valid = false; return q; }
        auto count = [] (const Key& x) { const int f = x.fifths(); return f == 0 ? juce::String ("No sharps or flats") : juce::String (std::abs (f)) + (f > 0 ? " sharp" : " flat") + (std::abs (f) > 1 ? "s" : ""); };
        q.prompt = s.prompt.isNotEmpty() ? s.prompt : "How many sharps or flats are in " + k.name (true) + "?";
        juce::StringArray opts { count (k) };
        const int f = k.fifths();
        for (int d : { 1, -1, 2, -2 }) { const int g = f + d; opts.add (g == 0 ? juce::String ("No sharps or flats") : juce::String (std::abs (g)) + (g > 0 ? " sharp" : " flat") + (std::abs (g) > 1 ? "s" : "")); }
        opts.add (juce::String (std::abs (f) == 0 ? 1 : std::abs (f)) + (f > 0 ? " flat" : " sharp") + (std::abs (f) > 1 ? "s" : ""));
        finishChoices (q, opts, rnd);
        q.reveal = count (k);
        if (q.explain.isEmpty())
        {
            auto sig = k.signature();
            q.explain = k.name (true) + ": " + count (k) + (sig.empty() ? "." : " (" + noteList (sig) + ").") + (k.minor ? " It shares its signature with its relative major, " + k.relative().name (true) + "." : "");
        }
        return q;
    }
    q.valid = false;
    return q;
}

/** Keyboard answer for set questions: all wanted pitch classes, nothing extra, the right bass if asked. */
inline bool gradeSet (const Question& q, const std::vector<int>& playedMidi)
{
    if (playedMidi.empty()) return false;
    std::vector<int> pcs; for (int m : playedMidi) pcs.push_back (mod12 (m));
    std::sort (pcs.begin(), pcs.end()); pcs.erase (std::unique (pcs.begin(), pcs.end()), pcs.end());
    if (pcs != q.wantPcs) return false;
    if (q.wantBassPc >= 0 && mod12 (*std::min_element (playedMidi.begin(), playedMidi.end())) != q.wantBassPc) return false;
    return true;
}
/** Sequence answers: the pitch classes in order. */
inline bool gradeSeq (const Question& q, const std::vector<int>& playedMidi)
{
    if (playedMidi.size() != q.wantPcs.size()) return false;
    for (size_t i = 0; i < playedMidi.size(); ++i) if (mod12 (playedMidi[i]) != q.wantPcs[i]) return false;
    return true;
}
/** Tap answers: same number of taps, each within tolerance of the pattern (aligned on the first tap). Returns 0..1 accuracy too. */
inline bool gradeTaps (const Question& q, const std::vector<double>& tapSeconds, double& accuracy)
{
    accuracy = 0;
    if (tapSeconds.size() != q.wantOnsets.size() || q.wantOnsets.empty()) return false;
    const double spb = 60.0 / q.bpm, tol = std::max (0.09, 0.14 * spb);
    double worst = 0, sum = 0;
    for (size_t i = 0; i < tapSeconds.size(); ++i)
    {
        const double want = (q.wantOnsets[i] - q.wantOnsets[0]) * spb, got = tapSeconds[i] - tapSeconds[0];
        const double err = std::abs (want - got);
        worst = std::max (worst, err); sum += err;
    }
    accuracy = juce::jlimit (0.0, 1.0, 1.0 - (sum / (double) tapSeconds.size()) / tol * 0.5);
    return worst <= tol;
}
} // namespace qz
} // namespace gth
