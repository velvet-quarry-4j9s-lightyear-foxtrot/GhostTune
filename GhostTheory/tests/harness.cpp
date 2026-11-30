// GhostTheory tests: theory engine facts, every lesson parses and every question generates, audio, screenshots.
#include <juce_audio_utils/juce_audio_utils.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "../Source/Quiz.h"
#include "../../GhostSynth/Source/PluginProcessor.h"

using namespace juce;
using namespace gth;

static int fails = 0, checks = 0;
#define CHECK(cond, msg) do { ++checks; if (! (cond)) { ++fails; std::printf ("  FAIL: %s\n", String (msg).toRawUTF8()); } } while (0)

static String notesOf (const std::vector<Note>& v) { StringArray a; for (auto& n : v) a.add (n.name()); return a.joinIntoString (" "); }
static String chordNotes (const char* sym) { Chord c; if (! Chord::parse (sym, c)) return "PARSE FAIL"; return notesOf (c.notes()); }
static String roman (const char* r, const char* key) { Key k; Key::parse (key, k); Chord c; if (! parseRoman (String (CharPointer_UTF8 (r)), k, c)) return "PARSE FAIL"; auto s = notesOf (c.notes()); if (c.hasBass) s << " /" << c.bass.name(); return s; }

static void engineTests()
{
    std::printf ("engine\n");
    // notes + intervals
    CHECK (Note::of ("C4").midi() == 60, "C4 = 60");
    CHECK (Note::of ("B#3").midi() == 60, "B#3 = 60");
    CHECK (Note::of ("Cb4").midi() == 59, "Cb4 = 59");
    CHECK (Note::of ("C4").flName() == "C5", "FL calls middle C C5");
    auto iv = [] (const char* a, const char* b) { return Interval::between (Note::of (a), Note::of (b)).shortName(); };
    CHECK (iv ("C4", "Eb4") == "m3", "C-Eb m3"); CHECK (iv ("C4", "D#4") == "A2", "C-D# A2");
    CHECK (iv ("C4", "F#4") == "A4", "C-F# A4"); CHECK (iv ("C4", "Gb4") == "d5", "C-Gb d5");
    CHECK (iv ("E4", "C5") == "m6", "E-C m6"); CHECK (iv ("B3", "F4") == "d5", "B-F d5");
    CHECK (iv ("F4", "B4") == "A4", "F-B A4"); CHECK (iv ("C4", "C5") == "P8", "octave");
    CHECK (iv ("C4", "D5") == "M9", "M9"); CHECK (iv ("A3", "G4") == "m7", "A-G m7");
    CHECK (Interval::of ("M3").inverted().shortName() == "m6", "M3 inverts to m6");
    CHECK (Interval::of ("A4").inverted().shortName() == "d5", "A4 inverts to d5");
    CHECK (Interval::of ("P5").inverted().shortName() == "P4", "P5 inverts to P4");
    CHECK (transpose (Note::of ("B4"), "M3").name() == "D#", "B + M3 = D#");
    CHECK (transpose (Note::of ("Eb4"), "M3").name() == "G", "Eb + M3 = G");
    CHECK (transpose (Note::of ("F#4"), "m3").name() == "A", "F# + m3 = A");
    CHECK (transpose (Note::of ("C4"), "M3", false).name() == "Ab", "C down M3 = Ab");
    // scales
    CHECK (notesOf (scale (Note::of ("Gb"), "major")) == "Gb Ab Bb Cb Db Eb F", "Gb major");
    CHECK (notesOf (scale (Note::of ("F#"), "major")) == "F# G# A# B C# D# E#", "F# major has E#");
    CHECK (notesOf (scale (Note::of ("A"), "harmonic minor")) == "A B C D E F G#", "A harmonic minor");
    CHECK (notesOf (scale (Note::of ("A"), "melodic minor")) == "A B C D E F# G#", "A melodic minor");
    CHECK (notesOf (scale (Note::of ("D"), "dorian")) == "D E F G A B C", "D dorian");
    CHECK (notesOf (scale (Note::of ("E"), "phrygian")) == "E F G A B C D", "E phrygian");
    CHECK (notesOf (scale (Note::of ("F"), "lydian")) == "F G A B C D E", "F lydian");
    CHECK (notesOf (scale (Note::of ("G"), "mixolydian")) == "G A B C D E F", "G mixolydian");
    CHECK (notesOf (scale (Note::of ("B"), "locrian")) == "B C D E F G A", "B locrian");
    CHECK (notesOf (scale (Note::of ("E"), "phrygian dominant")) == "E F G# A B C D", "E phrygian dominant");
    CHECK (notesOf (scale (Note::of ("A"), "minor pentatonic")) == "A C D E G", "A minor pentatonic");
    CHECK (notesOf (scale (Note::of ("C"), "major pentatonic")) == "C D E G A", "C major pentatonic");
    CHECK (notesOf (scale (Note::of ("A"), "blues")) == "A C D Eb E G", "A blues");
    CHECK (notesOf (scale (Note::of ("C"), "whole tone")) == "C D E F# G# Bb", "C whole tone");
    CHECK (notesOf (scale (Note::of ("C"), "half-whole diminished")) == "C Db Eb E F# G A Bb", "C half-whole");
    CHECK (notesOf (scale (Note::of ("G"), "altered")) == "G Ab Bb Cb Db Eb F", "G altered");
    // keys
    Key k;
    Key::parse ("E major", k); CHECK (notesOf (k.signature()) == "F# C# G# D#", "E major signature");
    Key::parse ("Ab", k); CHECK (notesOf (k.signature()) == "Bb Eb Ab Db", "Ab major signature");
    Key::parse ("F#m", k); CHECK (k.sharps() == 3, "F# minor 3 sharps");
    Key::parse ("C minor", k); CHECK (k.flats() == 3, "C minor 3 flats");
    Key::parse ("C# major", k); CHECK (k.sharps() == 7, "C# major 7 sharps");
    Key::parse ("Cb", k); CHECK (k.flats() == 7, "Cb major 7 flats");
    Key::parse ("D", k); CHECK (k.relative().name() == "B minor", "relative of D is Bm");
    Key::parse ("Ebm", k); CHECK (k.relative().name() == "Gb major", "relative of Ebm is Gb");
    // chords
    CHECK (chordNotes ("Ebmaj7") == "Eb G Bb D", "Ebmaj7");
    CHECK (chordNotes ("F#m7b5") == "F# A C E", "F#m7b5");
    CHECK (chordNotes ("Bdim7") == "B D F Ab", "Bdim7");
    CHECK (chordNotes ("G7") == "G B D F", "G7");
    CHECK (chordNotes ("Caug") == "C E G#", "Caug");
    CHECK (chordNotes ("Dbm9") == "Db Fb Ab Cb Eb", "Dbm9");
    CHECK (chordNotes ("Gsus4") == "G C D", "Gsus4");
    CHECK (chordNotes ("C13") == "C E G Bb D A", "C13");
    CHECK (chordNotes ("E7#9") == "E G# B D Fx", "E7#9 (Hendrix chord, #9 = F double sharp)");
    { Chord c; Chord::parse ("G/B", c); CHECK (c.hasBass && c.bass.name() == "B", "G/B bass"); }
    { Chord c; CHECK (Chord::identify ({ 52, 55, 60 }, c) && c.symbol() == "C/E", "identify C/E got " + c.symbol()); }
    { Chord c; CHECK (Chord::identify ({ 55, 59, 62, 65 }, c) && c.symbol() == "G7", "identify G7 got " + c.symbol()); }
    // Roman numerals
    CHECK (roman ("V7", "C") == "G B D F", "V7 in C");
    CHECK (roman ("V", "A minor") == "E G# B", "V in A minor uses G#");
    CHECK (roman ("vii\xc2\xb0" "7", "A minor") == "G# B D F", "viio7 in A minor");
    CHECK (roman ("ii\xc3\xb8" "7", "C minor") == "D F Ab C", "iiø7 in C minor");
    CHECK (roman ("V/V", "C") == "D F# A", "V/V in C");
    CHECK (roman ("V7/vi", "C") == "E G# B D", "V7/vi in C");
    CHECK (roman ("viio7/V", "C") == "F# A C Eb", "viio7/V in C");
    CHECK (roman ("N6", "C minor") == "Db F Ab /F", "N6 in C minor");
    CHECK (roman ("bVII", "C") == "Bb D F", "bVII in C");
    CHECK (roman ("bVI", "C") == "Ab C Eb", "bVI in C");
    CHECK (roman ("iv", "C") == "F Ab C", "iv borrowed in C");
    CHECK (roman ("It+6", "C") == "Ab C F#", "It+6 in C");
    CHECK (roman ("Fr+6", "C") == "Ab C D F#", "Fr+6 in C");
    CHECK (roman ("Ger+6", "C") == "Ab C Eb F#", "Ger+6 in C");
    CHECK (roman ("V65", "C") == "G B D F /B", "V65 bass B");
    CHECK (roman ("I64", "C") == "C E G /G", "I64 bass G");
    CHECK (roman ("V42", "C") == "G B D F /F", "V42 bass F");
    CHECK (roman ("Imaj7", "F") == "F A C E", "Imaj7 in F");
    CHECK (roman ("III", "A minor") == "C E G", "III in A minor");
    CHECK (roman ("VII", "A minor") == "G B D", "VII in A minor (natural)");
    // set theory + negative harmony
    CHECK (setText (primeForm ({ 0, 4, 7 })) == "(037)", "major triad prime form (037)");
    CHECK (setText (primeForm ({ 0, 3, 7 })) == "(037)", "minor triad prime form (037)");
    CHECK (setText (primeForm ({ 0, 4, 8 })) == "(048)", "augmented (048)");
    CHECK (setText (primeForm ({ 2, 5, 9, 0 })) == "(0358)", "m7 prime (0358)");
    CHECK (setText (primeForm ({ 7, 11, 2, 5 })) == "(0258)", "dom7 prime (0258)");
    CHECK (setText (primeForm ({ 0, 1, 4 })) == "(014)", "(014)");
    { std::vector<int> g7 { 7, 11, 2, 5 }; std::vector<int> neg; for (int p : g7) neg.push_back (negative (p, 0)); std::sort (neg.begin(), neg.end());
      CHECK (neg == std::vector<int> ({ 0, 2, 5, 8 }), "negative of G7 in C = D F Ab C"); }
    // rhythm
    auto r = parseRhythm ("q. e q q");
    CHECK (r.size() == 4 && std::abs (r[1].beat - 1.5) < 1e-9 && std::abs (r[3].beat - 3.0) < 1e-9, "dotted rhythm");
    auto t3 = parseRhythm ("e3 e3 e3 q");
    CHECK (std::abs (t3[3].beat - 1.0) < 1e-9, "triplets fill a beat");
}

static int validateCourse (const Course& c, bool deep)
{
    std::printf ("%s: %d units, %d lessons\n", c.name.toRawUTF8(), (int) c.units.size(), c.lessonCount());
    for (auto& e : c.errors) { std::printf ("  PARSE: %s\n", e.toRawUTF8()); ++fails; }
    int quizzes = 0, media = 0, words = 0;
    std::set<String> ids;
    for (auto& u : c.units)
        for (auto& l : u.lessons)
        {
            CHECK (! ids.count (l.id), "duplicate lesson id " + l.id); ids.insert (l.id);
            CHECK (! l.pages.empty(), l.id + " has no pages");
            for (auto& p : l.pages)
            {
                for (auto& b : p.blocks)
                {
                    words += StringArray::fromTokens (b.text, " ", "").size();
                    if (b.type != Block::media) continue;
                    ++media;
                    const String where = l.id + " @" + b.kind + " " + b.spec;
                    if (b.kind == "chords" || b.kind == "roman" || b.kind == "drag")
                    {
                        auto spec = b.spec; auto kind = b.kind;
                        if (kind == "drag") { kind = spec.upToFirstOccurrenceOf (" ", false, false); spec = spec.fromFirstOccurrenceOf (" ", false, false); }
                        Key k; CHECK (Key::parse (b.arg ("key", "C"), k), where + ": bad key " + b.arg ("key"));
                        for (auto& tok : StringArray::fromTokens (spec, " ", ""))
                        {
                            Chord ch; bool ok = false;
                            if (kind == "roman") ok = parseRoman (tok, k, ch);
                            else if (kind == "chords") ok = Chord::parse (tok, ch);
                            else { Note n; ok = Note::parse (tok.upToFirstOccurrenceOf (":", false, false), n, true); }
                            CHECK (ok, where + ": can't read " + tok);
                        }
                    }
                    else if (b.kind == "play" || b.kind == "chord" || b.kind == "keys" || b.kind == "interval" || b.kind == "staff")
                    {
                        auto spec = b.spec;
                        if (b.kind == "staff") { auto f = spec.upToFirstOccurrenceOf (" ", false, false); if (f == "treble" || f == "bass" || f == "grand") spec = spec.fromFirstOccurrenceOf (" ", false, false); }
                        for (auto& tok : StringArray::fromTokens (spec, " ", ""))
                            for (auto& part : StringArray::fromTokens (tok.upToFirstOccurrenceOf (":", false, false), "+", "")) { Note n; CHECK (Note::parse (part, n, true), where + ": bad note " + tok); }
                        if (b.kind == "staff" && b.args.count ("key")) { Key k; CHECK (Key::parse (b.arg ("key"), k), where + ": bad key"); }
                    }
                    else if (b.kind == "scale")
                    {
                        Note n; CHECK (Note::parse (b.spec.upToFirstOccurrenceOf (" ", false, false), n), where + ": bad tonic");
                        CHECK (findScale (b.spec.fromFirstOccurrenceOf (" ", false, false)) != nullptr, where + ": unknown scale");
                    }
                    else if (b.kind == "rhythm") { CHECK (! parseRhythm (b.spec).empty(), where + ": empty rhythm"); }
                    else if (b.kind == "grid") { CHECK (b.spec.containsChar ('='), where + ": grid needs lanes"); }
                    else if (b.kind == "synth" || b.kind == "knobs")
                    {
                        static GhostSynthProcessor* gs = new GhostSynthProcessor();
                        for (auto& tok : StringArray::fromTokens (b.spec, " ", "\""))
                        {
                            const auto id = b.kind == "knobs" ? tok : tok.upToFirstOccurrenceOf ("=", false, false);
                            const auto val = tok.fromFirstOccurrenceOf ("=", false, false).unquoted().replace ("_", " ");
                            if (id == "notes" || id == "beats" || id == "bpm") continue;
                            if (id == "preset")
                            {
                                bool found = false; for (int i = 0; i < gs->getNumPrograms(); ++i) if (gs->getProgramName (i).equalsIgnoreCase (val)) found = true;
                                CHECK (found, where + ": no GhostSynth preset " + val);
                                continue;
                            }
                            auto* prm = gs->apvts.getParameter (id);
                            CHECK (prm != nullptr, where + ": no GhostSynth parameter " + id);
                            if (auto* c = dynamic_cast<AudioParameterChoice*> (prm))
                                if (b.kind == "synth") CHECK (c->choices.contains (val) || val.containsOnly ("0123456789"), where + ": " + id + " has no choice '" + val + "'");
                        }
                    }
                    else if (b.kind == "circle") {}
                    else { CHECK (false, where + ": unknown media kind"); }
                }
                for (auto& q : p.quizzes)
                {
                    ++quizzes;
                    for (int seed = 0; seed < (deep ? 25 : 3); ++seed)
                    {
                        Random rnd (seed * 7919 + 13);
                        auto question = qz::make (q, rnd);
                        const String where = l.id + " ?" + q.type + " " + q.sub + " " + q.spec + " (line " + String (q.line) + ")";
                        CHECK (question.valid, where + ": couldn't generate");
                        if (! question.valid) break;
                        if (question.input == Question::choice)
                        {
                            CHECK (question.options.size() >= 2, where + ": fewer than 2 options");
                            CHECK (isPositiveAndBelow (question.correct, question.options.size()), where + ": answer index");
                            StringArray u; for (auto& o : question.options) { CHECK (! u.contains (o), where + ": duplicate option " + o); u.add (o); }
                        }
                        if (question.input == Question::keysSet || question.input == Question::keysSeq) CHECK (! question.wantPcs.empty(), where + ": no expected notes");
                        if (question.input == Question::taps) CHECK (question.wantOnsets.size() >= 2, where + ": tap needs 2+ hits");
                        if (q.type == "mc") break;
                    }
                }
            }
        }
    std::printf ("  %d media, %d questions, ~%d words\n", media, quizzes, words);
    return quizzes;
}

static void gradingTests()
{
    std::printf ("grading\n");
    QuizSpec s; s.type = "build"; s.sub = "chord"; s.spec = "C/E";
    Random r (1);
    auto q = qz::make (s, r);
    CHECK (qz::gradeSet (q, { 52, 55, 60 }), "C/E with E in bass");
    CHECK (! qz::gradeSet (q, { 48, 52, 55 }), "C/E rejects C in bass");
    QuizSpec t; t.type = "tap"; t.spec = "q q e e q"; t.args["bpm"] = "60";
    auto tq = qz::make (t, r);
    double acc = 0;
    CHECK (qz::gradeTaps (tq, { 10.0, 11.0, 12.0, 12.5, 13.0 }, acc), "perfect taps pass");
    CHECK (! qz::gradeTaps (tq, { 10.0, 11.0, 12.3, 12.5, 13.0 }, acc), "late tap fails");
    QuizSpec p; p.type = "playback"; p.spec = "C4 E4 G4";
    auto pq = qz::make (p, r);
    CHECK (qz::gradeSeq (pq, { 72, 76, 79 }), "playback any octave");
    CHECK (! qz::gradeSeq (pq, { 60, 67, 64 }), "playback order matters");
}

static void audioTests()
{
    std::printf ("audio\n");
    GhostTheoryProcessor proc;
    proc.setRateAndBufferSizeDetails (48000, 512);
    proc.prepareToPlay (48000, 512);
    AudioBuffer<float> buf (2, 512); MidiBuffer midi;
    proc.play (ClipMaker::steps ({ { 60, 64, 67 } }, { 1 }, 120));
    double e = 0;
    for (int i = 0; i < 40; ++i) { proc.processBlock (buf, midi); e += buf.getRMSLevel (0, 0, 512); }
    CHECK (e > 0.5, "keys make sound");
    proc.play (ClipMaker::rhythm ({ 0, 1 }, 2, 120, 2));
    e = 0; for (int i = 0; i < 100; ++i) { proc.processBlock (buf, midi); e += buf.getRMSLevel (0, 0, 512); }
    CHECK (e > 0.1, "clicks make sound");
    // lab synth
    proc.lab().setCurrentProgram (1);
    auto c = ClipMaker::steps ({ { 48 } }, { 1 }, 120, lab);
    proc.play (c);
    e = 0; for (int i = 0; i < 60; ++i) { proc.processBlock (buf, midi); e += buf.getRMSLevel (0, 0, 512); }
    CHECK (e > 0.2, "lab GhostSynth makes sound (" + proc.lab().getProgramName (1) + ")");
    // host MIDI reaches the quiz FIFO
    MidiBuffer hm; hm.addEvent (MidiMessage::noteOn (1, 64, 0.8f), 0);
    proc.processBlock (buf, hm);
    auto ev = proc.popNoteEvents();
    CHECK (! ev.empty() && ev[0].note == 64 && ev[0].on, "host MIDI note reaches quizzes");
    std::printf ("  ok\n");
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI gui;
    auto tmp = File::getSpecialLocation (File::tempDirectory).getChildFile ("gth_progress_test.xml");
    tmp.deleteFile();
#if JUCE_WINDOWS
    _putenv_s ("GHOSTTHEORY_PROGRESS", tmp.getFullPathName().toRawUTF8());
#else
    setenv ("GHOSTTHEORY_PROGRESS", tmp.getFullPathName().toRawUTF8(), 1);
#endif
    engineTests();
    gradingTests();
    {
        auto theory = parseCourse ("Music Theory", GhostTheoryProcessor::contentFiles ("theory_"));
        auto plugins = parseCourse ("Ghost Plugins", GhostTheoryProcessor::contentFiles ("plugins_"));
        validateCourse (theory, true);
        validateCourse (plugins, true);
        // print the outline
        if (argc > 1 && String (argv[1]) == "--outline")
            for (auto* c : { &theory, &plugins })
                for (auto& u : c->units) { std::printf ("%s %s [%s]\n", u.id.toRawUTF8(), u.title.toRawUTF8(), u.level.toRawUTF8()); for (auto& l : u.lessons) std::printf ("    %s %s (%d pages, %d q)\n", l.id.toRawUTF8(), l.title.toRawUTF8(), (int) l.pages.size(), l.quizCount()); }
    }
    audioTests();

    // progress round trip
    {
        Progress p; p.answer ("1.1#0.0", "mc", true, true, 100); p.finishLesson ("1.1", 90, 100);
        Progress q; q.fromTree (p.toTree());
        CHECK (q.xp == p.xp && q.lessons["1.1"].done && q.cards["1.1#0.0"].box == 1 && q.cards["1.1#0.0"].due == 101, "progress round trip");
        p.touch (101); CHECK (p.streak == 2, "streak continues next day");
        p.touch (105); CHECK (p.streak == 1, "streak resets after a gap");
    }

    // screenshots
    for (int i = 1; i < argc - 1; ++i)
        if (String (argv[i]) == "--shots")
        {
            File dir (argv[i + 1]); dir.createDirectory();
            GhostTheoryProcessor proc;
            proc.setRateAndBufferSizeDetails (48000, 512); proc.prepareToPlay (48000, 512);
            std::unique_ptr<GhostTheoryEditor> ed (dynamic_cast<GhostTheoryEditor*> (proc.createEditor()));
            ed->setSize (1240, 820);
            auto shot = [&] (const String& name)
            {
                for (int k = 0; k < 10; ++k) MessageManager::getInstance()->runDispatchLoopUntil (20);
                auto img = ed->createComponentSnapshot (ed->getLocalBounds());
                auto f = dir.getChildFile (name + ".png"); f.deleteFile();
                FileOutputStream os (f); PNGImageFormat().writeImageToStream (img, os);
            };
            const String only = i + 2 < argc ? String (argv[i + 2]) : String();
            for (int tab = 0; tab < 5; ++tab) { ed->showTab (tab); shot ("tab" + String (tab)); }
            // open specific lessons by clicking CONTINUE-equivalent: use the course tab's list via the processor's last lesson
            auto openLesson = [&] (int tab, const String& id, int page, const String& name)
            {
                (tab == 0 ? proc.progress.lastLesson : proc.progress.lastPluginLesson) = id;
                proc.progress.lessons[id].page = page;
                ed.reset (dynamic_cast<GhostTheoryEditor*> (proc.createEditor()));
                ed->setSize (1240, 820);
                ed->showTab (tab);
                if (auto* t = ed->tabContent (tab))
                    for (auto* c : t->getChildren()) if (auto* b = dynamic_cast<TextButton*> (c)) if (b->getButtonText() == "CONTINUE") b->triggerClick();
                shot (name);
            };
            for (auto& spec : StringArray::fromTokens (only, ",", ""))
            {
                auto parts = StringArray::fromTokens (spec, ":", "");   // tab:lessonId:page
                if (parts.size() == 3) openLesson (parts[0].getIntValue(), parts[1], parts[2].getIntValue(), "lesson_" + parts[1] + "_p" + parts[2]);
            }
            break;
        }
    tmp.deleteFile();
    std::printf ("%d checks, %d failures\n%s\n", checks, fails, fails == 0 ? "PASS" : "FAIL");
    return fails == 0 ? 0 : 1;
}
