// GhostChop headless tests. Usage: GhostChopTest [--shots <dir>]
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <iostream>

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { ++failures; std::cout << "  FAIL: " << msg << "\n"; } } while (0)

struct FakeHead : juce::AudioPlayHead
{
    double bpm = 140, ppq = 0; bool playing = false;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (playing); return p; }
};

// 4 bars at 92 BPM: kick on the beat, hats on 8ths, an A-minor chord + pentatonic melody
static gch::Buf makeLoop (double sr, double bpm = 92)
{
    const double beat = 60.0 / bpm;
    const int len = (int) (16 * beat * sr);
    gch::Buf b (2, len);
    b.clear();
    juce::Random r (5);
    const double tw = juce::MathConstants<double>::twoPi;
    for (int i = 0; i < len; ++i)
    {
        const double t = i / sr;
        const double inBeat = std::fmod (t, beat), in8 = std::fmod (t, beat / 2);
        double s = 0;
        s += std::sin (tw * (50 + 120 * std::exp (-inBeat / 0.02)) * inBeat) * std::exp (-inBeat / 0.18) * 0.7;      // kick
        s += (r.nextFloat() * 2 - 1) * std::exp (-in8 / 0.012) * 0.25;                                                 // hat
        for (double f : { 220.0, 261.63, 329.63 }) s += std::sin (tw * f * t) * 0.09;                                  // Am chord
        static const double mel[] = { 440.0, 523.25, 659.25, 587.33, 783.99, 659.25, 523.25, 440.0 };
        const int n = (int) (t / (beat * 2)) % 8;
        s += std::sin (tw * mel[n] * t) * 0.08;
        b.setSample (0, i, (float) s); b.setSample (1, i, (float) s);
    }
    return b;
}

static double pitchOf (const gch::Buf& b, double sr)
{
    // zero-crossing rate of the middle second
    const int s0 = b.getNumSamples() / 4, s1 = std::min (b.getNumSamples(), s0 + (int) sr);
    int crossings = 0;
    for (int i = s0 + 1; i < s1; ++i) if ((b.getSample (0, i - 1) < 0) != (b.getSample (0, i) < 0)) ++crossings;
    return crossings / 2.0 / ((s1 - s0) / sr);
}

static void testStretch()
{
    std::cout << "[1] stretch + pitch engine\n";
    const double sr = 44100;
    gch::Buf tone (2, (int) (sr * 3));
    for (int i = 0; i < tone.getNumSamples(); ++i) { const float v = (float) std::sin (juce::MathConstants<double>::twoPi * 440.0 * i / sr) * 0.5f; tone.setSample (0, i, v); tone.setSample (1, i, v); }
    const double alpha = 92.0 / 140.0;
    auto w = gch::wsola (tone, alpha, sr);
    auto pv = gch::phaseVocoder (tone, alpha, sr);
    CHECK (std::abs (w.getNumSamples() - tone.getNumSamples() * alpha) < 2, "WSOLA length");
    CHECK (std::abs (pv.getNumSamples() - tone.getNumSamples() * alpha) < 2, "PV length");
    const double fw = pitchOf (w, sr), fp = pitchOf (pv, sr);
    CHECK (std::abs (fw - 440) < 6, "WSOLA keeps pitch (" << fw << " Hz)");
    CHECK (std::abs (fp - 440) < 6, "phase vocoder keeps pitch (" << fp << " Hz)");
    auto up = gch::resample (gch::phaseVocoder (tone, std::pow (2.0, 3 / 12.0), sr), std::pow (2.0, 3 / 12.0));
    const double fu = pitchOf (up, sr);
    CHECK (std::abs (fu - 523.25) < 8, "+3 semitones -> 523 Hz (" << fu << ")");
    CHECK (std::abs (up.getNumSamples() - tone.getNumSamples()) < 64, "pitch shift keeps length");
    std::cout << "  440 Hz stretched to 140 BPM: WSOLA " << juce::String (fw, 1) << " Hz, vocoder " << juce::String (fp, 1) << " Hz; +3 st -> " << juce::String (fu, 1) << " Hz\n";
}

static void prime (GhostChopProcessor& p, FakeHead& head, double sr = 44100)
{
    p.setPlayHead (&head);
    p.setPlayConfigDetails (0, 2, sr, 512);
    p.prepareToPlay (sr, 512);
    juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer m;
    p.processBlock (buf, m); // picks up the host BPM
}

static double renderRms (GhostChopProcessor& p, const std::vector<std::pair<int, int>>& notes, int blocks, bool& nan, double& peak)
{
    juce::AudioBuffer<float> buf (2, 512);
    double sum = 0; long n = 0; nan = false; peak = 0;
    for (int b = 0; b < blocks; ++b)
    {
        juce::MidiBuffer m;
        for (auto& x : notes) if (x.first == b) m.addEvent (juce::MidiMessage::noteOn (1, x.second, (juce::uint8) 110), 0);
        p.processBlock (buf, m);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) { const float v = buf.getSample (c, i); if (! std::isfinite (v)) nan = true; sum += v * v; peak = std::max (peak, (double) std::abs (v)); ++n; }
    }
    return std::sqrt (sum / std::max (1L, n));
}

static void testAnalysisAndSlicing()
{
    std::cout << "[2] BPM + key detection, matching, slicing\n";
    GhostChopProcessor p;
    FakeHead head;
    prime (p, head);
    const auto loop = makeLoop (44100);
    p.loadBuffer (loop, 44100, "test loop", true);
    p.waitForRender();
    CHECK (std::abs (p.detectedBpm - 92) < 1.0, "detected BPM " << p.detectedBpm);
    const int relMaj = p.key.minor ? (p.key.tonic + 3) % 12 : p.key.tonic;
    CHECK (relMaj == 0, "detected key " << p.sampleKeyName() << " (expected A minor / C major)");
    auto d = p.playData();
    CHECK (d && d->audio, "prepared audio");
    if (! d) return;
    const double expected = loop.getNumSamples() * 92.0 / 140.0;
    CHECK (std::abs (d->audio->getNumSamples() - expected) / expected < 0.01, "matched to 140 BPM (length " << d->audio->getNumSamples() << " vs " << expected << ")");
    CHECK (d->numSlices() == 16, "1/4 grid on 4 bars = 16 chops (" << d->numSlices() << ")");
    std::cout << "  detected " << p.detectedBpm << " BPM, " << p.sampleKeyName() << " (" << (int) (p.key.confidence * 100) << "%), matched to 140 BPM, " << d->numSlices() << " chops\n";

    p.setParam ("grid", 6); p.service(); CHECK (p.numSlices() == 32, "1/8 grid -> 32 (" << p.numSlices() << ")");
    p.setParam ("grid", 3); p.service(); CHECK (p.numSlices() == 64, "1/16 grid capped at 64 (" << p.numSlices() << ")");
    p.setParam ("chop_mode", 2); p.setParam ("slices", 8); p.service(); CHECK (p.numSlices() == 8, "equal 8 (" << p.numSlices() << ")");
    p.setParam ("chop_mode", 1); p.setParam ("sens", 0.6f); p.setParam ("min_len", 60); p.service();
    const int tr = p.numSlices();
    CHECK (tr >= 16 && tr <= 40, "transients find the hits (" << tr << ")");
    p.setManualMarkers ({ 0.25f, 0.5f, 0.75f });
    CHECK (p.numSlices() == 4 && (int) p.p ("chop_mode") == 3, "manual markers");
    std::cout << "  grid 1/8 = 32, equal = 8, transients = " << tr << ", manual = 4\n";

    // key matching: A minor -> D minor = +5
    p.targetKey = 12 + 2;
    juce::String msg;
    CHECK (p.matchKey (msg), "match key");
    CHECK ((int) p.p ("pitch") == 5, "A min -> D min is +5 (" << p.p ("pitch") << ")");
    p.waitForRender();
    CHECK (p.resultingKeyName().startsWith ("D min") || p.resultingKeyName().startsWith ("F maj"), "now in D minor (" << p.resultingKeyName() << ")");
    auto d2 = p.playData();
    CHECK (std::abs (d2->audio->getNumSamples() - expected) / expected < 0.01, "key change keeps the tempo");
    std::cout << "  " << msg << "\n";

    // project tempo change re-renders
    head.bpm = 160;
    { juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer m; p.processBlock (buf, m); }
    p.waitForRender();
    const double exp160 = loop.getNumSamples() * 92.0 / 160.0;
    CHECK (std::abs (p.playData()->audio->getNumSamples() - exp160) / exp160 < 0.01, "follows the project when it changes to 160 BPM");
}

static void testPlayback()
{
    std::cout << "[3] pads, reverse, turntable moves, stutter, scratch\n";
    GhostChopProcessor p;
    FakeHead head;
    prime (p, head);
    p.loadBuffer (makeLoop (44100), 44100, "loop", true);
    p.waitForRender();
    bool nan; double peak;
    const double rms = renderRms (p, { { 0, 60 }, { 40, 61 }, { 80, 62 } }, 120, nan, peak);
    CHECK (rms > 0.02 && ! nan && peak <= 1.0, "pads play (rms " << rms << ")");
    p.editSlice (0, [] (gch::SliceSet& s) { s.reverse = true; s.pitch = 12; s.brakeMs = 300; });
    const double rr = renderRms (p, { { 0, 60 } }, 60, nan, peak);
    CHECK (rr > 0.01 && ! nan, "reversed + pitched + braked chop plays");
    // tape stop: speed falls to zero
    p.setParam ("brake_time", 0.3f);
    p.setParam ("tape_stop", 1);
    renderRms (p, { { 0, 61 } }, 40, nan, peak);
    CHECK (p.globalSpeed() < 0.01f, "tape stop brings the record to a stop (" << p.globalSpeed() << ")");
    p.setParam ("tape_stop", 0);
    renderRms (p, {}, 40, nan, peak);
    CHECK (p.globalSpeed() > 0.99f, "spins back up (" << p.globalSpeed() << ")");
    p.setParam ("spin_back", 1);
    renderRms (p, { { 0, 62 } }, 3, nan, peak);
    CHECK (p.globalSpeed() < 0.0f, "spin back runs backwards (" << p.globalSpeed() << ")");
    p.setParam ("spin_back", 0);
    renderRms (p, {}, 100, nan, peak);
    p.setParam ("stutter", 1);
    const double st = renderRms (p, { { 0, 63 } }, 80, nan, peak);
    CHECK (st > 0.005 && ! nan, "stutter plays");
    p.setParam ("stutter", 0);
    p.scratching = true; p.scratchSpeed = -1.5f;
    renderRms (p, { { 0, 64 } }, 20, nan, peak);
    CHECK (p.globalSpeed() < -1.0f, "scratch follows the platter (" << p.globalSpeed() << ")");
    p.scratching = false;
    std::cout << "  ok (pads rms " << juce::String (juce::Decibels::gainToDecibels (rms), 1) << " dB)\n";
}

static void testPresetsAndExport()
{
    std::cout << "[4] presets, flips, exports, save/load\n";
    GhostChopProcessor p;
    FakeHead head;
    prime (p, head);
    p.loadBuffer (makeLoop (44100), 44100, "loop", true);
    p.waitForRender();
    for (int i = 0; i < (int) gch::chopPresets().size(); ++i)
    {
        p.loadPreset (i);
        p.waitForRender();
        bool nan; double peak;
        const double rms = renderRms (p, { { 0, 60 }, { 20, 61 }, { 40, 62 } }, 70, nan, peak);
        CHECK (! nan && peak <= 1.0 && rms > 0.005, gch::chopPresets()[(size_t) i].name << " plays (rms " << rms << ", peak " << peak << ")");
        std::cout << "  " << juce::String (gch::chopPresets()[(size_t) i].name).paddedRight (' ', 22) << " chops " << p.numSlices() << "  rms " << juce::String (juce::Decibels::gainToDecibels (rms), 1) << " dB\n";
    }
    p.loadPreset (1);
    p.waitForRender();
    for (int st = 0; st < gch::patternNames().size(); ++st)
    {
        p.patternStyle = st; p.patternBars = 2; p.rebuildPattern();
        const auto ev = p.pattern();
        CHECK (! ev.empty(), gch::patternNames()[st] << " pattern");
        for (auto& e : ev) CHECK (e.start >= 0 && e.start < 8.0 + 1e-6 && e.slice >= 0 && e.slice < p.numSlices(), "pattern event in range");
    }
    p.patternStyle = 1; p.rebuildPattern();
    auto mid = p.exportPatternMidi();
    juce::FileInputStream in (mid); juce::MidiFile mf; CHECK (mf.readFrom (in), "flip MIDI");
    int ons = 0; for (auto* e : *mf.getTrack (0)) ons += e->message.isNoteOn();
    CHECK (ons == (int) p.pattern().size(), "MIDI notes = pattern events");
    auto wav = p.exportPatternWav();
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (wav));
    CHECK (r != nullptr && std::abs (r->lengthInSamples / r->sampleRate - 8 * 60.0 / 140.0) < 1.6, "flip audio = 2 bars (+ tail)");
    auto s1 = p.exportSliceWav (2);
    CHECK (s1.existsAsFile() && s1.getSize() > 1000, "chop WAV");
    auto full = p.exportFullWav();
    std::unique_ptr<juce::AudioFormatReader> rf (fm.createReaderFor (full));
    CHECK (rf != nullptr && std::abs (rf->lengthInSamples / rf->sampleRate - 16 * 60.0 / 140.0) < 1.6, "whole sample at the project tempo");
    std::cout << "  exports: " << mid.getFileName() << ", " << wav.getFileName() << ", " << full.getFileName() << "\n";

    // state with embedded audio
    p.editSlice (3, [] (gch::SliceSet& s) { s.reverse = true; s.gainDb = -3; });
    p.targetKey = 5;
    juce::MemoryBlock mb; p.getStateInformation (mb);
    GhostChopProcessor q;
    FakeHead h2; prime (q, h2);
    q.setStateInformation (mb.getData(), (int) mb.getSize());
    q.waitForRender();
    CHECK (q.hasSample() && q.sampleName == "loop", "sample restored from the project");
    CHECK (q.slices[3].reverse && std::abs (q.slices[3].gainDb + 3) < 0.01f && q.targetKey == 5, "chop settings restored");
    CHECK (q.numSlices() == p.numSlices(), "same chops after reload (" << q.numSlices() << " vs " << p.numSlices() << ")");
    std::cout << "  project state: " << (mb.getSize() / 1024) << " KB with the sample embedded\n";
}

static void shots (const juce::File& dir)
{
    std::cout << "[5] screenshots\n";
    dir.createDirectory();
    GhostChopProcessor p;
    FakeHead head; prime (p, head);
    p.loadBuffer (makeLoop (44100), 44100, "Soul Sample 92bpm", true);
    p.waitForRender();
    p.loadPreset (1);
    p.waitForRender();
    p.editSlice (2, [] (gch::SliceSet& s) { s.reverse = true; });
    p.editSlice (5, [] (gch::SliceSet& s) { s.pitch = 12; });
    p.editSlice (7, [] (gch::SliceSet& s) { s.brakeMs = 400; });
    p.selected = 5;
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    auto* e = dynamic_cast<GhostChopEditor*> (ed.get());
    const char* names[] = { "1-chop.png", "2-fx.png", "3-flip.png" };
    for (int t = 0; t < 3; ++t)
    {
        e->showTab (t);
        e->refresh();
        auto img = e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f);
        auto f = dir.getChildFile (names[t]); f.deleteFile();
        juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
    }
}

static void calibrate()
{
    GhostChopProcessor p;
    FakeHead head; prime (p, head);
    p.loadBuffer (makeLoop (44100), 44100, "loop", true);
    p.waitForRender();
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    for (int i = 0; i < (int) gch::chopPresets().size(); ++i)
    {
        p.loadPreset (i); p.waitForRender();
        auto f = p.exportFullWav();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
        juce::AudioBuffer<float> b (2, (int) r->lengthInSamples);
        r->read (&b, 0, b.getNumSamples(), 0, true, true);
        const double rms = (b.getRMSLevel (0, 0, b.getNumSamples()) + b.getRMSLevel (1, 0, b.getNumSamples())) * 0.5;
        std::cout << "CAL|" << gch::chopPresets()[(size_t) i].name << "|" << juce::Decibels::gainToDecibels (rms) << "\n";
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc >= 2 && juce::String (argv[1]) == "--calibrate") { calibrate(); return 0; }
    testStretch();
    testAnalysisAndSlicing();
    testPlayback();
    testPresetsAndExport();
    if (argc >= 3 && juce::String (argv[1]) == "--shots") shots (juce::File (argv[2]));
    std::cout << (failures == 0 ? "ALL TESTS PASSED\n" : "TESTS FAILED: " + std::to_string (failures) + "\n");
    return failures == 0 ? 0 : 1;
}
