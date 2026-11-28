// GhostDrums headless tests. Usage: GhostDrumsTest [--shots <dir>]
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <iostream>
#include <set>

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { ++failures; std::cout << "  FAIL: " << msg << "\n"; } } while (0)

struct FakeHead : juce::AudioPlayHead
{
    double ppq = 0, bpm = 145; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (playing); return p; }
};

static void testGenerator()
{
    std::cout << "[1] generator: every style x length x complexity\n";
    int patterns = 0, hits = 0, rolls = 0, glides = 0;
    for (int s = 0; s < (int) gd::styles().size(); ++s)
        for (int bars : { 1, 2, 4 })
            for (float cx : { 0.0f, 0.5f, 1.0f })
                for (juce::uint32 seed = 1; seed <= 6; ++seed)
                {
                    gd::Pattern p; p.bars = bars;
                    gd::GenOptions o; o.style = s; o.complexity = cx; o.seed = seed; o.rolls = 0.7f; o.glide = 0.6f;
                    gd::generate (p, o);
                    ++patterns;
                    const auto& st = gd::styles()[(size_t) s];
                    CHECK (p.s[gd::Kick][0].on, st.name << ": kick on the one");
                    for (int b = 0; b < bars; ++b)
                    {
                        const int snareLane = st.clapMode == 2 ? gd::Clap : gd::Snare;
                        if (st.halfTime) CHECK (p.s[(size_t) snareLane][(size_t) (b * 16 + 8)].on, st.name << ": half-time snare on beat 3, bar " << b);
                        else CHECK (p.s[(size_t) snareLane][(size_t) (b * 16 + 4)].on && p.s[(size_t) snareLane][(size_t) (b * 16 + 12)].on, st.name << ": backbeat");
                    }
                    for (int l = 0; l < gd::kLanes; ++l)
                        for (int i = 0; i < gd::kMaxSteps; ++i)
                        {
                            const auto& x = p.s[(size_t) l][(size_t) i];
                            if (! x.on) continue;
                            CHECK (i < p.steps(), "hit past the pattern end");
                            CHECK (x.vel >= 1 && x.vel <= 127 && x.rat >= 1 && x.rat <= 4, "bad step data");
                            ++hits; if (x.rat > 1) ++rolls; if (x.glide) ++glides;
                        }
                    if (st.mode808 == 0)
                    {
                        int match = 0, kicks = 0;
                        for (int i = 0; i < p.steps(); ++i) if (p.s[gd::Kick][(size_t) i].on) { ++kicks; if (p.s[gd::Bass808][(size_t) i].on) ++match; }
                        CHECK (match >= kicks * 0.6, st.name << ": 808 should follow the kick " << bars << " " << cx << " " << seed);
                        if (match < kicks * 0.6) for (int l = 0; l < 2; ++l) { std::string r; for (int i = 0; i < p.steps(); ++i) r += p.s[(size_t) l][(size_t) i].on ? 'x' : '.'; std::cout << "    " << r << "\n"; }
                    }
                    int hats = 0; for (int i = 0; i < p.steps(); ++i) hats += p.s[gd::Hat][(size_t) i].on;
                    if (st.hatFill > 0) CHECK (hats >= p.steps() / 4, st.name << ": hats too sparse");
                }
    std::cout << "  " << patterns << " patterns, " << hits << " hits, " << rolls << " hat rolls, " << glides << " 808 slides\n";

    // print one bar of a few styles so a human can eyeball them
    for (int s : { 0, 2, 3, 9, 8 })
    {
        gd::Pattern p; p.bars = 1; gd::GenOptions o; o.style = s; o.seed = 3; gd::generate (p, o);
        std::cout << "  " << gd::styles()[(size_t) s].name << "\n";
        for (int l = 0; l < gd::kLanes; ++l)
        {
            std::string row;
            for (int i = 0; i < 16; ++i) { const auto& x = p.s[(size_t) l][(size_t) i]; row += ! x.on ? '.' : (x.rat > 1 ? (char) ('0' + x.rat) : 'x'); }
            std::cout << "    " << gd::laneNames()[l].paddedRight (' ', 9) << row << "\n";
        }
    }
}

static void testNotesAndMidi()
{
    std::cout << "[2] notes, 808 pitch following chords, MIDI files\n";
    gd::Pattern p; p.bars = 2;
    gd::GenOptions o; o.style = 0; o.seed = 11; o.complexity = 0.8f;
    gd::generate (p, o);
    gd::ExportOptions e; e.keyRoot = 9; e.octave808 = 48;
    auto notes = gd::toNotes (p, e);
    for (auto& n : notes)
    {
        CHECK (n.start >= 0 && n.start + n.len <= 8.0 + 0.07, "note outside 2 bars");
        if (n.lane == gd::Bass808) CHECK (n.pitch >= 36 && n.pitch <= 72, "808 pitch range " << n.pitch);
        else CHECK (n.pitch == 60, "drum lanes sit on C5");
    }
    // follow chords: Am (4 beats) F (4 beats) -> 808 roots A then F
    e.chordRoots = { 9, 5 }; e.chordBeats = { 4, 4 };
    p.s[gd::Bass808][0] = { true, 110, 1, 0, false };
    p.s[gd::Bass808][16] = { true, 110, 1, 0, false };
    notes = gd::toNotes (p, e);
    int at0 = -1, at4 = -1;
    for (auto& n : notes) if (n.lane == gd::Bass808) { if (std::abs (n.start) < 1e-9) at0 = n.pitch; if (std::abs (n.start - 4.0) < 1e-9) at4 = n.pitch; }
    CHECK (at0 % 12 == 9 && at4 % 12 == 5, "808 should play A then F (got " << at0 << ", " << at4 << ")");
    std::cout << "  808 follows chords: beat 0 -> " << juce::MidiMessage::getMidiNoteName (at0, true, true, 4) << ", beat 4 -> " << juce::MidiMessage::getMidiNoteName (at4, true, true, 4) << "\n";

    // swing moves only the off 16ths
    e.swing = 0.6f;
    auto sw = gd::toNotes (p, e);
    bool okSwing = true;
    for (int i = 0; i < p.steps(); ++i)
    {
        const auto& h = p.s[gd::Kick][(size_t) i];
        if (! h.on) continue;
        const double want = i * 0.25 + (i % 2 ? 0.6 * 0.25 * 0.5 : 0.0);
        bool found = false;
        for (auto& n : sw) if (n.lane == gd::Kick && std::abs (n.start - want) < 1e-6) found = true;
        okSwing &= found;
    }
    CHECK (okSwing, "swing offsets");

    auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("gd_test.mid");
    for (bool gm : { true, false })
    {
        const int mask = gm ? (0xff & ~(1 << gd::Bass808)) : (1 << gd::Hat);
        CHECK (gd::writeMidi (f, gd::toMidi (notes, mask, gm, 145, 8, "t")), "write midi");
        juce::FileInputStream in (f); juce::MidiFile mf; CHECK (mf.readFrom (in), "read midi");
        int ons = 0, expect = 0;
        for (auto& n : notes) if (mask & (1 << n.lane)) ++expect;
        std::set<int> pitches;
        for (auto* ev : *mf.getTrack (0)) if (ev->message.isNoteOn()) { ++ons; pitches.insert (ev->message.getNoteNumber()); }
        CHECK (ons == expect, "MIDI note count " << ons << " vs " << expect);
        if (gm) CHECK (pitches.count (36) && pitches.count (42), "GM kick 36 + hat 42");
        else CHECK (pitches.size() == 1 && pitches.count (60), "lane file on C5");
        std::cout << "  " << (gm ? "ALL DRUMS (GM)" : "HI-HAT lane") << ": " << ons << " notes OK\n";
    }
    f.deleteFile();
}

static void testAudio()
{
    std::cout << "[3] kit render + playback + MIDI out\n";
    for (int kit = 0; kit < 3; ++kit)
        for (int follow = 0; follow < 2; ++follow)
        {
            GhostDrumsProcessor p;
            FakeHead head; p.setPlayHead (&head);
            p.update ([&] (auto& x) { x.kit = kit; x.followHost = follow == 1; x.gen.complexity = 0.8f; gd::generate (x.pattern, x.gen); });
            const double sr = 48000; const int bs = 480;
            p.setPlayConfigDetails (0, 2, sr, bs); p.prepareToPlay (sr, bs);
            if (! follow) p.setPlaying (true);
            juce::AudioBuffer<float> buf (2, bs); juce::MidiBuffer midi;
            double sum = 0, peak = 0; long cnt = 0; int ons = 0; bool nan = false;
            for (int b = 0; b < (int) (sr * 6 / bs); ++b)
            {
                midi.clear(); p.processBlock (buf, midi);
                head.ppq += bs / sr * head.bpm / 60.0;
                for (auto mm : midi) if (mm.getMessage().isNoteOn()) ++ons;
                for (int i = 0; i < bs; ++i) { const float v = buf.getSample (0, i); if (! std::isfinite (v)) nan = true; sum += v * v; peak = std::max (peak, (double) std::abs (v)); ++cnt; }
            }
            const double rms = std::sqrt (sum / cnt);
            CHECK (! nan, "NaN"); CHECK (rms > 0.01, "too quiet"); CHECK (peak <= 1.0, "clipping"); CHECK (ons > 20, "MIDI out");
            std::cout << "  " << gd::kitNames()[kit] << (follow ? ", follow FL" : ", play button") << ": rms " << juce::String (juce::Decibels::gainToDecibels (rms), 1)
                      << " dB, peak " << juce::String (juce::Decibels::gainToDecibels (peak), 1) << " dB, " << ons << " MIDI notes out\n";
        }
}

static void testState()
{
    std::cout << "[4] save / load\n";
    GhostDrumsProcessor a;
    a.setStyle (2);
    a.update ([] (auto& x) { x.pattern.bars = 4; x.gen.seed = 99; gd::generate (x.pattern, x.gen); x.mute[gd::Crash] = true; x.keyRoot = 4; x.pattern.s[gd::Bass808][3] = { true, 90, 1, 7, true }; });
    juce::MemoryBlock mb; a.getStateInformation (mb);
    GhostDrumsProcessor b; b.setStateInformation (mb.getData(), (int) mb.getSize());
    bool same = a.model().pattern.bars == b.model().pattern.bars && b.model().mute[gd::Crash] && b.model().keyRoot == 4 && b.model().gen.style == 2;
    for (int l = 0; l < gd::kLanes; ++l)
        for (int i = 0; i < gd::kMaxSteps; ++i)
        {
            const auto& x = a.model().pattern.s[(size_t) l][(size_t) i]; const auto& y = b.model().pattern.s[(size_t) l][(size_t) i];
            same &= x.on == y.on && (! x.on || (x.vel == y.vel && x.rat == y.rat && x.pitch == y.pitch && x.glide == y.glide));
        }
    CHECK (same, "state round trip");
    std::cout << "  pattern restored: " << (same ? "yes" : "no") << "\n";
}

static void shots (const juce::File& dir)
{
    std::cout << "[5] screenshots\n";
    dir.createDirectory();
    GhostDrumsProcessor p;
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    auto* e = dynamic_cast<GhostDrumsEditor*> (ed.get());
    auto snap = [&] (const juce::String& name)
    {
        e->refreshAll(); e->resized();
        auto img = e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f);
        auto f = dir.getChildFile (name); f.deleteFile();
        juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
    };
    p.update ([] (auto& x) { x.gen.seed = 5; x.gen.complexity = 0.7f; gd::generate (x.pattern, x.gen); });
    snap ("1-trap.png");
    p.setStyle (2);
    p.update ([] (auto& x) { x.pattern.bars = 4; x.gen.seed = 8; x.gen.complexity = 0.8f; gd::generate (x.pattern, x.gen); });
    snap ("2-drill-4bars.png");
    p.setStyle (9);
    p.update ([] (auto& x) { x.pattern.bars = 1; x.gen.seed = 4; gd::generate (x.pattern, x.gen); });
    snap ("3-boombap-1bar.png");
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    testGenerator();
    testNotesAndMidi();
    testAudio();
    testState();
    if (argc >= 3 && juce::String (argv[1]) == "--shots") shots (juce::File (argv[2]));
    std::cout << (failures == 0 ? "ALL TESTS PASSED\n" : "TESTS FAILED: " + std::to_string (failures) + "\n");
    return failures == 0 ? 0 : 1;
}
