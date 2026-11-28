// GhostChords headless tests: theory, suggestions, voicing, generators, MIDI files, audio render, state.
// Usage: GhostChordsTest [--shots <dir>]
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <iostream>
#include <set>

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { ++failures; std::cout << "  FAIL: " << msg << "\n"; } } while (0)

static bool validRoman (const std::string& s)
{
    size_t p = 0;
    while (p < s.size() && (s[p] == 'b' || s[p] == '#')) ++p;
    std::string num;
    while (p < s.size() && std::string ("IViv").find (s[p]) != std::string::npos) num += s[p++];
    static const std::set<std::string> ok { "I", "II", "III", "IV", "V", "VI", "VII", "i", "ii", "iii", "iv", "v", "vi", "vii" };
    if (! ok.count (num)) return false;
    if (p == s.size()) return true;
    if (s[p] != ':') return false;
    const auto id = s.substr (p + 1);
    for (auto& q : gc::qualities()) if (id == q.id) return true;
    return false;
}

struct FakeHead : juce::AudioPlayHead
{
    double ppq = 0, bpm = 140; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (playing); return p;
    }
};

static void testTheory()
{
    std::cout << "[1] theory\n";
    using namespace gc;
    CHECK (chordName ({ 0, qualityIndex ("maj7") }, 0, Major) == "Cmaj7", "Cmaj7 name");
    CHECK (chordName ({ 9, qualityIndex ("m9") }, 0, Major) == "Am9", "Am9 name");
    CHECK (chordName ({ 8, 0 }, 0, Minor) == "Ab", "Ab in C minor uses flats");
    CHECK (chordName ({ 6, 0 }, 7, Major) == "C#", "C# in G major: " << chordName ({ 6, 0 }, 7, Major));
    CHECK (chordName ({ 1, 0 }, 9, Minor) == "Bb", "bII in A minor is Bb: " << chordName ({ 1, 0 }, 9, Minor));
    CHECK (chordName ({ 1, 0 }, 2, Major) == "Eb", "bII in D major is Eb");
    CHECK (chordName ({ 6, 0 }, 2, Lydian) == "G#", "#IV in D lydian is G#");
    CHECK (chordName ({ 10, 0 }, 4, Phrygian) == "D", "bVII in E phrygian is D");
    CHECK (chordName ({ 11, qualityIndex ("dim7") }, 4, Phrygian) == "D#dim7", "vii dim7 in E is D#dim7");
    for (int k = 0; k < 12; ++k) for (int s = 0; s < (int) scales().size(); ++s) for (int rr = 0; rr < 12; ++rr)
        CHECK (spell (k, s, rr).length() <= 2, "spelling sanity");
    const auto c = parseRoman ("bVI:maj7");
    CHECK (c.root == 8 && c.q == qualityIndex ("maj7"), "parse bVI:maj7");
    CHECK (roman (c) == "bVImaj7", "roman bVImaj7 -> " << roman (c));
    CHECK (roman (parseRoman ("ii:m7b5")).startsWith ("ii"), "roman ii half-dim");
    CHECK (roman (parseRoman ("iv:m9")) == "iv9", "roman iv9 -> " << roman (parseRoman ("iv:m9")));
    const auto g7 = diatonic (Major, 4, true);
    CHECK (g7.root == 7 && g7.q == qualityIndex ("7"), "V7 in major");
    CHECK (diatonic (Minor, 0, false).q == qualityIndex ("m"), "i in minor");
    CHECK (diatonic (HarmonicMinor, 4, true).q == qualityIndex ("7"), "V7 in harmonic minor");
    CHECK (diatonic (Major, 6, false).q == qualityIndex ("dim"), "vii dim in major");
    for (int s = 0; s < (int) scales().size(); ++s)
        for (int d = 0; d < 7; ++d)
            CHECK (outOfScale (diatonic (s, d, true), s) == 0, "diatonic 7th chord in scale " << s << " deg " << d);

    int chords = 0, progs = 0;
    for (auto& m : moods())
    {
        CHECK (m.palette.size() >= 12, m.name << " palette too small");
        for (auto& p : m.palette) { CHECK (validRoman (p), m.name << " bad palette chord " << p); ++chords; }
        for (auto& p : m.progs) { for (auto& ch : p.chords) CHECK (validRoman (ch), m.name << "/" << p.name << " bad chord " << ch); ++progs; }
        std::set<std::pair<int, int>> uniq;
        for (auto& p : m.palette) { auto ch = parseRoman (p); uniq.insert ({ ch.root, ch.q }); }
        CHECK (uniq.size() == m.palette.size(), m.name << " has duplicate palette chords");
    }
    std::cout << "  " << moods().size() << " moods, " << chords << " mood chords, " << progs << " signature progressions, " << qualities().size() << " chord types\n";
}

static void testSuggestions()
{
    std::cout << "[2] next-chord suggestions\n";
    using namespace gc;
    auto s = suggest ({ 7, qualityIndex ("7") }, Major, -1);
    bool cTop = false;
    for (int i = 0; i < 3; ++i) if (s[(size_t) i].c.root == 0) cTop = true;
    CHECK (cTop, "G7 -> C should be a top-3 suggestion in C major (got " << chordName (s[0].c, 0, Major) << ")");
    auto s2 = suggest ({ 0, qualityIndex ("m") }, Minor, 0);
    std::cout << "  after Cm in C minor (Sad): ";
    for (int i = 0; i < 6; ++i) std::cout << chordName (s2[(size_t) i].c, 0, Minor) << " (" << s2[(size_t) i].reason << ")  ";
    std::cout << "\n";
    int total = 0;
    for (int mi = 0; mi < (int) moods().size(); ++mi)
        for (auto& p : moods()[(size_t) mi].palette)
        {
            const auto cur = parseRoman (p);
            auto sug = suggest (cur, moods()[(size_t) mi].scale, mi);
            CHECK (sug.size() == 16, "16 suggestions for " << p);
            std::set<std::pair<int, int>> u;
            int kinds[3] {};
            for (auto& x : sug) { u.insert ({ x.c.root, x.c.q }); CHECK (x.c != cur, "suggests itself"); CHECK (x.reason.isNotEmpty(), "empty reason"); kinds[x.kind]++; }
            CHECK (u.size() == sug.size(), "duplicate suggestions for " << p);
            CHECK (kinds[0] >= 5, moods()[(size_t) mi].name << " " << p << ": too few safe suggestions");
            total += (int) sug.size();
        }
    std::cout << "  " << total << " suggestions checked\n";
}

static void testVoicing()
{
    std::cout << "[3] voicing\n";
    using namespace gc;
    int n = 0;
    for (int key = 0; key < 12; ++key)
        for (int q = 0; q < (int) qualities().size(); ++q)
            for (int mode = 0; mode < 4; ++mode)
                for (int root = 0; root < 12; root += 5)
                {
                    const Chord c { root, q };
                    std::vector<int> prev;
                    if (mode == 0) prev = voiceChord ({ (root + 5) % 12, 0 }, key, 0, 62, {});
                    auto v = voiceChord (c, key, mode, 62, prev);
                    ++n;
                    CHECK (v.size() >= 3, "voicing too small");
                    CHECK (v.front() >= 28 && v.back() <= 100, "voicing out of range q=" << q << " mode=" << mode << " " << v.front() << ".." << v.back());
                    CHECK (std::is_sorted (v.begin(), v.end()), "voicing not sorted");
                    auto pcs = chordPcs (c);
                    for (int x : v) CHECK (std::find (pcs.begin(), pcs.end(), ((x - key) % 12 + 12) % 12) != pcs.end(), "wrong note in voicing");
                    std::set<int> pcsUsed; for (int x : v) pcsUsed.insert (((x - key) % 12 + 12) % 12);
                    CHECK (pcsUsed.size() >= std::min ((size_t) 3, pcs.size()) || std::string (qualities()[(size_t) q].id) == "5", "voicing drops too many notes q=" << q);
                }
    // smooth voice leading should move less than root position
    const std::vector<Chord> prog { { 0, 1 }, { 8, 0 }, { 3, 0 }, { 10, 0 } };
    auto movement = [&] (int mode)
    {
        int tot = 0; std::vector<int> prev;
        for (int k = 0; k < 8; ++k)
        {
            auto v = voiceChord (prog[(size_t) k % 4], 0, mode, 62, prev);
            if (! prev.empty()) for (size_t i = 0; i < std::min (v.size(), prev.size()); ++i) tot += std::abs (v[i] - prev[i]);
            prev = v;
        }
        return tot;
    };
    const int sm = movement (VSmooth), rp = movement (VRoot);
    CHECK (sm < rp, "smooth voicing should move less than root position");
    std::cout << "  " << n << " voicings OK; voice movement smooth=" << sm << " vs root-position=" << rp << " semitones\n";
}

static void testGenerators()
{
    std::cout << "[4] chord rhythms, bass lines, top lines\n";
    using namespace gc;
    int combos = 0, melNotes = 0, melStrongCT = 0, melStrong = 0;
    for (int mi = 0; mi < (int) moods().size(); ++mi)
        for (auto& pr : moods()[(size_t) mi].progs)
        {
            auto slots = slotsFromProgression (pr);
            const double T = totalBeats (slots);
            for (int rh = 0; rh < rhythmNames().size(); ++rh)
            {
                Options o;
                o.keyRoot = (mi * 5) % 12; o.scale = moods()[(size_t) mi].scale;
                o.rhythm = rh; o.voicing = rh % 4; o.octave = (rh % 3) - 1;
                o.bassOn = true; o.bassStyle = rh % bassNames().size(); o.bassOctave = (rh % 3) - 1;
                o.melodyOn = true; o.melStyle = rh % 4; o.melDensity = rh % 3; o.melOctave = (rh % 3) - 1; o.melSeed = (juce::uint32) (rh * 13 + mi);
                o.chordBassNote = rh % 2 == 1;
                auto notes = generateAll (slots, o);
                ++combos;
                int parts[3] {};
                std::vector<Note> mel;
                for (auto& n : notes)
                {
                    parts[n.part]++;
                    CHECK (n.start >= -1e-9 && n.start + n.len <= T + 1e-6, "note outside progression " << n.start << "+" << n.len);
                    CHECK (n.len > 0.01, "zero-length note");
                    CHECK (n.vel >= 1 && n.vel <= 127, "bad velocity");
                    CHECK (n.pitch >= 20 && n.pitch <= 108, "bad pitch " << n.pitch);
                    if (n.part == 1) CHECK (n.pitch <= 36 + 12 * (o.bassOctave + 1) + 12, "bass too high " << n.pitch);
                    if (n.part == 2) mel.push_back (n);
                }
                CHECK (parts[0] > 0 && parts[1] > 0 && parts[2] > 0, "missing a part (rhythm " << rh << ")");
                for (size_t i = 1; i < mel.size(); ++i) CHECK (mel[i].start >= mel[i - 1].start + mel[i - 1].len - 1e-6, "melody overlaps");
                for (auto& n : mel)
                {
                    ++melNotes;
                    const bool strong = std::fmod (n.start, 2.0) < 1e-6;
                    if (! strong) continue;
                    double a = 0; const Slot* s = &slots.back();
                    for (auto& x : slots) { if (n.start < a + x.beats - 1e-6) { s = &x; break; } a += x.beats; }
                    auto pcs = chordPcs (s->c);
                    ++melStrong;
                    if (std::find (pcs.begin(), pcs.end(), ((n.pitch - o.keyRoot) % 12 + 12) % 12) != pcs.end()) ++melStrongCT;
                }
            }
        }
    const double ratio = melStrong ? (double) melStrongCT / melStrong : 0;
    CHECK (ratio > 0.8, "top line should land on chord tones on strong beats (" << ratio << ")");
    std::cout << "  " << combos << " combinations, " << melNotes << " top-line notes, " << juce::String (ratio * 100, 1) << "% of downbeat melody notes are chord tones\n";

    juce::Random r (42);
    int gen = 0;
    for (int mi = 0; mi < (int) moods().size(); ++mi)
        for (int k = 0; k < 100; ++k)
        {
            auto p = randomProgression (mi, moods()[(size_t) mi].scale, r, k % 2 ? 8 : 4);
            CHECK (p.size() == 4 || p.size() == 8, "generated progression size");
            for (auto& s : p) CHECK (s.c.q >= 0 && s.c.q < (int) qualities().size() && s.c.root >= 0 && s.c.root < 12, "bad generated chord");
            ++gen;
        }
    std::cout << "  " << gen << " generated progressions OK. Examples:\n";
    for (int mi : { 0, 3, 5, 7, 12 })
    {
        auto p = randomProgression (mi, moods()[(size_t) mi].scale, r, 4);
        std::cout << "    " << moods()[(size_t) mi].name << ": ";
        for (auto& s : p) std::cout << chordName (s.c, 9, moods()[(size_t) mi].scale) << " ";
        std::cout << "\n";
    }
}

static void testMidi()
{
    std::cout << "[5] MIDI files\n";
    using namespace gc;
    auto slots = slotsFromProgression (moods()[0].progs[0]);
    Options o; o.bassOn = true; o.melodyOn = true; o.rhythm = 5;
    auto notes = generateAll (slots, o);
    auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("gc_test.mid");
    for (int mask : { 1, 2, 4, 7 })
    {
        CHECK (writeMidi (f, notes, mask, 140, "test"), "write midi");
        juce::FileInputStream in (f);
        juce::MidiFile mf;
        CHECK (mf.readFrom (in), "read midi back");
        int ons = 0, expect = 0;
        for (auto& n : notes) if (mask & (1 << n.part)) ++expect;
        for (int t = 0; t < mf.getNumTracks(); ++t)
            for (auto* e : *mf.getTrack (t)) if (e->message.isNoteOn()) ++ons;
        CHECK (ons == expect, "note count mismatch mask " << mask << ": " << ons << " vs " << expect);
        mf.convertTimestampTicksToSeconds();
        double last = 0;
        for (auto* e : *mf.getTrack (0)) last = std::max (last, e->message.getTimeStamp());
        CHECK (std::abs (last - 16 * 60.0 / 140.0) < 0.05, "MIDI length should be 4 bars at 140 bpm (" << last << "s)");
        std::cout << "  mask " << mask << ": " << ons << " notes, " << juce::String (last, 2) << " s\n";
    }
    f.deleteFile();
}

static void testAudio()
{
    std::cout << "[6] preview synth + playback + MIDI out\n";
    for (int follow = 0; follow < 2; ++follow)
        for (int sound = 0; sound < 3; ++sound)
        {
            GhostChordsProcessor p;
            FakeHead head;
            p.setPlayHead (&head);
            p.update ([&] (auto& x) { x.opt.bassOn = true; x.opt.melodyOn = true; x.sound = sound; x.followHost = follow == 1; x.opt.rhythm = 7; });
            const double sr = 48000; const int bs = 512;
            p.setPlayConfigDetails (0, 2, sr, bs);
            p.prepareToPlay (sr, bs);
            if (! follow) p.setPlaying (true);
            juce::AudioBuffer<float> buf (2, bs);
            juce::MidiBuffer midi;
            double sum = 0, peak = 0; long count = 0; int ons = 0, offs = 0; bool nan = false;
            const int blocks = (int) (sr * 8 / bs);
            for (int b = 0; b < blocks; ++b)
            {
                midi.clear();
                p.processBlock (buf, midi);
                head.ppq += bs / sr * head.bpm / 60.0;
                for (auto m : midi) { if (m.getMessage().isNoteOn()) ++ons; if (m.getMessage().isNoteOff()) ++offs; }
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < bs; ++i)
                    {
                        const float v = buf.getSample (c, i);
                        if (! std::isfinite (v)) nan = true;
                        sum += v * v; peak = std::max (peak, (double) std::abs (v)); ++count;
                    }
            }
            const double rms = std::sqrt (sum / count);
            CHECK (! nan, "NaN in audio");
            CHECK (rms > 0.01, "preview too quiet (" << rms << ")");
            CHECK (peak < 1.0, "preview clips");
            CHECK (ons > 20 && std::abs (ons - offs) < 60, "MIDI out on/off counts " << ons << "/" << offs);
            std::cout << "  " << (follow ? "follow-FL" : "play button") << ", sound " << gc::soundNames()[sound] << ": rms " << juce::Decibels::gainToDecibels (rms) << " dB, peak "
                      << juce::Decibels::gainToDecibels (peak) << " dB, MIDI out " << ons << " notes\n";
        }
}

static void testState()
{
    std::cout << "[7] save / load\n";
    GhostChordsProcessor a;
    a.setMood (5, true);
    a.update ([] (auto& x) { x.opt.keyRoot = 9; x.opt.bassOn = true; x.opt.bassStyle = 5; x.opt.melodyOn = true; x.opt.melSeed = 77; x.slots.push_back ({ { 1, gc::qualityIndex ("maj7") }, 2 }); });
    juce::MemoryBlock mb; a.getStateInformation (mb);
    GhostChordsProcessor b; b.setStateInformation (mb.getData(), (int) mb.getSize());
    const auto& x = a.model(); const auto& y = b.model();
    CHECK (y.mood == 5 && y.opt.keyRoot == 9 && y.opt.bassStyle == 5 && y.opt.melSeed == 77 && y.slots.size() == x.slots.size(), "state round trip");
    bool same = true;
    for (size_t i = 0; i < x.slots.size(); ++i) same &= x.slots[i].c == y.slots[i].c && x.slots[i].beats == y.slots[i].beats;
    CHECK (same, "slots round trip");
    CHECK (a.notes().size() == b.notes().size(), "regenerated notes match after load");
    std::cout << "  " << y.slots.size() << " slots, " << b.notes().size() << " notes restored\n";
}

static void shots (const juce::File& dir)
{
    std::cout << "[8] screenshots -> " << dir.getFullPathName() << "\n";
    dir.createDirectory();
    GhostChordsProcessor p;
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    auto* e = dynamic_cast<GhostChordsEditor*> (ed.get());
    auto snap = [&] (const juce::String& name)
    {
        e->refreshAll();
        e->resized();
        auto img = e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f);
        juce::FileOutputStream os (dir.getChildFile (name));
        os.setPosition (0); os.truncate();
        juce::PNGImageFormat().writeImageToStream (img, os);
    };
    p.update ([] (auto& x) { x.opt.keyRoot = 9; x.opt.melodyOn = true; x.opt.bassOn = true; x.selected = 3; });
    snap ("1-main-sad.png");
    p.setMood (3, true);
    p.loadProgression (gc::slotsFromProgression (gc::moods()[3].progs[2]));
    p.update ([] (auto& x) { x.opt.keyRoot = 4; x.selected = 1; x.opt.bassOctave = -1; });
    snap ("2-angry-drill.png");
    p.setMood (7, true);
    p.loadProgression (gc::slotsFromProgression (gc::moods()[7].progs[0]));
    p.update ([] (auto& x) { x.opt.keyRoot = 2; x.selected = 2; x.opt.voicing = gc::VWide; });
    snap ("3-chill-lofi.png");
    p.update ([] (auto& x) { x.mood = -1; x.allRoot = 7; x.selected = 0; });
    snap ("4-all-chords.png");
    p.setMood (12, true);
    p.update ([] (auto& x) { x.slots = gc::slotsFromProgression (gc::moods()[12].progs[3]); x.selected = 0; x.opt.melodyOn = false; x.opt.bassOn = false; });
    snap ("5-emo-no-addons.png");
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    testTheory();
    testSuggestions();
    testVoicing();
    testGenerators();
    testMidi();
    testAudio();
    testState();
    if (argc >= 3 && juce::String (argv[1]) == "--shots") shots (juce::File (argv[2]));
    std::cout << (failures == 0 ? "ALL TESTS PASSED\n" : "TESTS FAILED: " + std::to_string (failures) + "\n");
    return failures == 0 ? 0 : 1;
}
