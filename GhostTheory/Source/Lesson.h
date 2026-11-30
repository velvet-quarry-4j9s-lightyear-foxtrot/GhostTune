#pragma once
// GhostTheory lesson format (.gtl). Plain text so the course is easy to read, fix and extend.
//
//   #UNIT 3 | The Major Scale and Keys | BEGINNER | one-line blurb
//   #LESSON 3.1 | Whole steps, half steps, major scale | 8
//   Paragraph text. **bold** works. Blank line = new paragraph.
//   ## Sub heading
//   - bullet
//   > TIP: callout (TIP, REMEMBER, PRODUCER, WATCH OUT, EAR, FL STUDIO, ANY SYNTH, TRY IT)
//   @play C4 D4 E4:2 C4+E4+G4:2 :: label melody (note:beats, + joins notes into a chord)
//   @chord C4 E4 G4 :: label             one block chord
//   @chords Am F C G :: key=Am beats=4 bpm=90 :: label     chord symbols, voice-led
//   @roman i VI III VII :: key=A minor :: label             Roman numerals in a key
//   @scale D dorian :: label             spelled scale, played up and down
//   @interval C4 G4 :: label             melodic then together
//   @keys C4 E4 G4 :: label              keyboard picture (click to hear)
//   @staff treble C4 E4 G4 :: label      notes on a staff (treble | bass | grand)
//   @rhythm q q e e q :: bpm=90 :: label with a click
//   @grid kick=x...x... hat=x.x.x.x. :: bpm=140 :: label   drum grid (16ths)
//   @circle :: label                     circle of fifths
//   @drag chords|roman|play ... :: key=.. :: label          drag MIDI into FL
//   @synth key=value ... :: label        set the lab GhostSynth (plugin lessons)
//   @knobs id id id :: label             live lab knobs
//   ---                                  page break
//   ?mc Question / * right / - wrong / = explanation        (blank line ends a quiz)
//   ?spell chord Ebmaj7 | ?spell scale D harmonic minor | ?spell key A major
//   ?build chord F#m7 | ?build scale E major | ?build notes C E G
//   ?ear interval P4 P5 M6 :: up|down|harmonic
//   ?ear chord major minor dim aug | ?ear seventh maj7 7 m7 m7b5 dim7
//   ?ear progression I-IV-V-I | I-vi-IV-V | i-VI-III-VII
//   ?ear cadence PAC HC deceptive plagal | ?ear scale major "natural minor" ...
//   ?name interval E4 C5 | ?name chord E3 G3 C4 | ?name roman Dm7 :: key=C
//   ?playback C4 D4 E4 :: label           hear it, play it back
//   ?tap q q e e q :: bpm=80              hear it, tap it back
//   ?keysig A major                       how many sharps/flats
//   #TAKEAWAYS                            bullets until the next #LESSON / #UNIT
#include <juce_core/juce_core.h>
#include <map>
#include <vector>

namespace gth
{
struct Block
{
    enum Type { heading, para, bullet, callout, media };
    Type type = para;
    juce::String text;         // text / label
    juce::String kind;         // callout kind or media kind (play, chord, chords, ...)
    juce::String spec;         // media payload ("C4 E4 G4")
    std::map<juce::String, juce::String> args;   // key=value options
    juce::String arg (const juce::String& k, const juce::String& def = {}) const { auto it = args.find (k); return it == args.end() ? def : it->second; }
};

struct QuizSpec
{
    juce::String type;         // mc, spell, build, ear, name, playback, tap, keysig
    juce::String sub;          // chord / scale / key / interval / progression ...
    juce::String prompt;       // mc question or label
    juce::String spec;         // payload
    juce::StringArray options; // mc options
    int correct = -1;
    juce::String explain;
    std::map<juce::String, juce::String> args;
    juce::String arg (const juce::String& k, const juce::String& def = {}) const { auto it = args.find (k); return it == args.end() ? def : it->second; }
    int line = 0;
};

struct Page
{
    std::vector<Block> blocks;
    std::vector<QuizSpec> quizzes;
};

struct Lesson
{
    juce::String id, title;
    int minutes = 5;
    std::vector<Page> pages;
    juce::StringArray takeaways;
    int unitIndex = 0, index = 0;
    int quizCount() const { int n = 0; for (auto& p : pages) n += (int) p.quizzes.size(); return n; }
};

struct Unit
{
    juce::String id, title, level, blurb;
    std::vector<Lesson> lessons;
};

struct Course
{
    juce::String name;
    std::vector<Unit> units;
    juce::StringArray errors;
    const Lesson* find (const juce::String& id) const
    {
        for (auto& u : units) for (auto& l : u.lessons) if (l.id == id) return &l;
        return nullptr;
    }
    int lessonCount() const { int n = 0; for (auto& u : units) n += (int) u.lessons.size(); return n; }
};

/** Splits "spec :: k=v k2=v2 :: label" (the label is the last part that isn't key=value pairs). */
inline void splitParts (const juce::String& line, juce::String& spec, std::map<juce::String, juce::String>& args, juce::String& label)
{
    // "::" separated
    juce::StringArray segs;
    juce::String rest = line;
    while (true)
    {
        const int i = rest.indexOf ("::");
        if (i < 0) { segs.add (rest.trim()); break; }
        segs.add (rest.substring (0, i).trim());
        rest = rest.substring (i + 2);
    }
    spec = segs[0];
    for (int i = 1; i < segs.size(); ++i)
    {
        auto toks = juce::StringArray::fromTokens (segs[i], " ", "\"");
        bool allKv = toks.size() > 0;
        for (auto& t : toks) if (! t.containsChar ('=')) allKv = false;
        if (allKv)
        {
            // values may contain spaces when quoted: key="A minor"; also allow key=A minor (rest of segment) for 'key'
            for (auto& t : toks) args[t.upToFirstOccurrenceOf ("=", false, false).trim()] = t.fromFirstOccurrenceOf ("=", false, false).trim().unquoted();
        }
        else if (segs[i].startsWith ("key="))
        {
            // "key=A minor bpm=90": key takes words until the next k=v
            auto words = juce::StringArray::fromTokens (segs[i], " ", "");
            juce::String cur;
            for (auto& w : words)
            {
                if (w.containsChar ('=')) { if (cur.isNotEmpty()) args[cur.upToFirstOccurrenceOf ("=", false, false)] = cur.fromFirstOccurrenceOf ("=", false, false).trim(); cur = w; }
                else cur << " " << w;
            }
            if (cur.isNotEmpty()) args[cur.upToFirstOccurrenceOf ("=", false, false)] = cur.fromFirstOccurrenceOf ("=", false, false).trim();
        }
        else label = segs[i];
    }
}

inline Course parseCourse (const juce::String& name, const juce::StringArray& files)
{
    Course c; c.name = name;
    for (auto& text : files)
    {
        auto lines = juce::StringArray::fromLines (text);
        Unit* unit = nullptr; Lesson* lesson = nullptr; QuizSpec* quiz = nullptr;
        bool inTakeaways = false;
        juce::String para;
        auto page = [&]() -> Page* { if (lesson == nullptr) return nullptr; if (lesson->pages.empty()) lesson->pages.emplace_back(); return &lesson->pages.back(); };
        auto flush = [&]
        {
            if (para.isNotEmpty() && page() != nullptr) { Block b; b.type = Block::para; b.text = para.trim(); page()->blocks.push_back (b); }
            para.clear();
        };
        auto endQuiz = [&]
        {
            if (quiz != nullptr && quiz->type == "mc")
            {
                if (quiz->correct < 0 || quiz->options.size() < 2)
                    c.errors.add ((lesson ? lesson->id : juce::String()) + " line " + juce::String (quiz->line) + ": multiple choice needs a * answer and 2+ options");
            }
            quiz = nullptr;
        };
        for (int ln = 0; ln < lines.size(); ++ln)
        {
            const auto raw = lines[ln];
            const auto t = raw.trim();
            if (t.startsWith ("//")) continue;
            if (t.startsWith ("#UNIT"))
            {
                flush(); endQuiz(); inTakeaways = false;
                auto p = juce::StringArray::fromTokens (t.substring (5), "|", "");
                c.units.emplace_back();
                unit = &c.units.back(); lesson = nullptr;
                unit->id = p[0].trim(); unit->title = p[1].trim(); unit->level = p[2].trim(); unit->blurb = p[3].trim();
                continue;
            }
            if (t.startsWith ("#LESSON"))
            {
                flush(); endQuiz(); inTakeaways = false;
                if (unit == nullptr) { c.errors.add ("lesson before unit: " + t); continue; }
                auto p = juce::StringArray::fromTokens (t.substring (7), "|", "");
                unit->lessons.emplace_back();
                lesson = &unit->lessons.back();
                lesson->id = p[0].trim(); lesson->title = p[1].trim(); lesson->minutes = juce::jmax (1, p[2].trim().getIntValue());
                lesson->unitIndex = (int) c.units.size() - 1; lesson->index = (int) unit->lessons.size() - 1;
                continue;
            }
            if (lesson == nullptr) continue;
            if (t.startsWith ("#TAKEAWAYS")) { flush(); endQuiz(); inTakeaways = true; continue; }
            if (inTakeaways) { if (t.startsWith ("-")) lesson->takeaways.add (t.substring (1).trim()); continue; }
            if (quiz != nullptr)
            {
                if (t.isEmpty()) { endQuiz(); continue; }
                if (quiz->type == "mc")
                {
                    if (t.startsWith ("*")) { quiz->correct = quiz->options.size(); quiz->options.add (t.substring (1).trim()); continue; }
                    if (t.startsWith ("- ")) { quiz->options.add (t.substring (1).trim()); continue; }
                }
                if (t.startsWith ("=")) { quiz->explain << (quiz->explain.isEmpty() ? "" : " ") << t.substring (1).trim(); continue; }
                if (quiz->type == "mc" && quiz->options.isEmpty()) { quiz->prompt << " " << t; continue; }
                endQuiz();   // anything else ends the quiz and is handled below
            }
            if (t == "---") { flush(); lesson->pages.emplace_back(); continue; }
            if (t.isEmpty()) { flush(); continue; }
            if (t.startsWith ("?"))
            {
                flush();
                auto* pg = page();
                pg->quizzes.emplace_back();
                quiz = &pg->quizzes.back();
                quiz->line = ln + 1;
                const auto head = t.substring (1).upToFirstOccurrenceOf (" ", false, false).trim();
                auto body = t.substring (1).fromFirstOccurrenceOf (" ", false, false).trim();
                quiz->type = head;
                if (head == "mc") { quiz->prompt = body; continue; }
                juce::String spec, label; std::map<juce::String, juce::String> args;
                splitParts (body, spec, args, label);
                quiz->args = args; quiz->prompt = label;
                if (head == "spell" || head == "build" || head == "ear" || head == "name")
                {
                    quiz->sub = spec.upToFirstOccurrenceOf (" ", false, false).trim();
                    quiz->spec = spec.fromFirstOccurrenceOf (" ", false, false).trim();
                }
                else quiz->spec = spec;
                continue;
            }
            auto* pg = page();
            if (t.startsWith ("## ")) { flush(); Block b; b.type = Block::heading; b.text = t.substring (3).trim(); pg->blocks.push_back (b); continue; }
            if (t.startsWith ("- ")) { flush(); Block b; b.type = Block::bullet; b.text = t.substring (2).trim(); pg->blocks.push_back (b); continue; }
            if (t.startsWith (">"))
            {
                flush(); Block b; b.type = Block::callout;
                auto body = t.substring (1).trim();
                b.kind = body.upToFirstOccurrenceOf (":", false, false).trim().toUpperCase();
                b.text = body.fromFirstOccurrenceOf (":", false, false).trim();
                // continuation lines start with ">>"
                while (ln + 1 < lines.size() && lines[ln + 1].trim().startsWith (">>")) b.text << " " << lines[++ln].trim().substring (2).trim();
                pg->blocks.push_back (b);
                continue;
            }
            if (t.startsWith ("@"))
            {
                flush(); Block b; b.type = Block::media;
                b.kind = t.substring (1).upToFirstOccurrenceOf (" ", false, false).trim();
                juce::String spec, label; std::map<juce::String, juce::String> args;
                splitParts (t.substring (1).fromFirstOccurrenceOf (" ", false, false), spec, args, label);
                if (! t.substring (1).containsChar (' ')) spec = {};
                b.spec = spec; b.args = args; b.text = label;
                pg->blocks.push_back (b);
                continue;
            }
            para << (para.isEmpty() ? "" : " ") << t;
        }
        flush(); endQuiz();
    }
    // drop empty pages
    for (auto& u : c.units)
        for (auto& l : u.lessons)
            l.pages.erase (std::remove_if (l.pages.begin(), l.pages.end(), [] (const Page& p) { return p.blocks.empty() && p.quizzes.empty(); }), l.pages.end());
    return c;
}
} // namespace gth
