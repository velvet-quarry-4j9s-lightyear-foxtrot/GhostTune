// GhostSynth headless tests. Usage: GhostSynthTest [--shots <dir>]
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <iostream>
#include <iomanip>

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { ++failures; std::cout << "  FAIL: " << msg << "\n"; } } while (0)

static void testTables()
{
    std::cout << "[1] wavetables\n";
    auto t = gs::builtins();
    CHECK ((int) t->size() == 20, "20 built-in tables");
    for (auto& w : *t)
    {
        CHECK (w.frames == 32, w.name << " frames");
        float pk0 = 0, pk6 = 0; bool nan = false;
        for (int i = 0; i < 512; ++i)
        {
            const float ph = (float) i / 512.0f;
            const float a = w.sample (0.5f, 0, ph), b = w.sample (0.5f, 6, ph);
            if (! std::isfinite (a) || ! std::isfinite (b)) nan = true;
            pk0 = std::max (pk0, std::abs (a)); pk6 = std::max (pk6, std::abs (b));
        }
        CHECK (! nan, w.name << " NaN");
        CHECK (pk0 > 0.5f && pk0 < 1.3f, w.name << " level 0 peak " << pk0);
        CHECK (pk6 > 0.05f && pk6 < 1.6f, w.name << " level 6 peak " << pk6);
    }
    // a sine must be the same loudness at every octave level
    const auto& basic = (*t)[0];
    float p0 = 0, p8 = 0;
    for (int i = 0; i < 256; ++i) { p0 = std::max (p0, std::abs (basic.sample (0, 0, i / 256.0f))); p8 = std::max (p8, std::abs (basic.sample (0, 8, i / 256.0f))); }
    CHECK (std::abs (p0 - p8) < 0.05f, "mip levels keep the level (" << p0 << " vs " << p8 << ")");
    CHECK (gs::Wavetable::levelFor (2093.0f, 48000.0f) == 7, "mip level for C7");
    std::cout << "  20 tables x 32 frames, band-limited per octave, sine level 0/8: " << p0 << " / " << p8 << "\n";

    // imports
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("gs_import"); dir.createDirectory();
    auto writeWav = [&] (const juce::File& f, int len, std::function<float (int)> fn)
    {
        f.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
        auto* writer = wav.createWriterFor (os.get(), 48000, 1, 16, {}, 0);
        if (writer == nullptr) return;
        os.release();
        juce::AudioBuffer<float> b (1, len);
        for (int i = 0; i < len; ++i) b.setSample (0, i, fn (i));
        writer->writeFromAudioSampleBuffer (b, 0, len);
        delete writer;
    };
    juce::String err;
    writeWav (dir.getChildFile ("serum.wav"), 2048 * 4, [] (int i) { const int f = i / 2048; return std::sin (juce::MathConstants<float>::twoPi * (float) (f + 1) * (float) (i % 2048) / 2048.0f) * 0.8f; });
    auto a = gs::importTable (dir.getChildFile ("serum.wav"), err);
    CHECK (a && a->frames == 4, "Serum-style 4-frame WAV imports as 4 frames");
    writeWav (dir.getChildFile ("cycle.wav"), 600, [] (int i) { return i < 300 ? 0.7f : -0.7f; });
    auto b = gs::importTable (dir.getChildFile ("cycle.wav"), err);
    CHECK (b && b->frames == 1, "single cycle imports as 1 frame");
    writeWav (dir.getChildFile ("vocal.wav"), 48000, [] (int i) { return std::sin ((float) i * 0.05f + std::sin ((float) i * 0.0003f) * 4.0f) * 0.5f; });
    auto c = gs::importTable (dir.getChildFile ("vocal.wav"), err);
    CHECK (c && c->frames == 64, "any sound slices into 64 frames");
    std::cout << "  WAV import: Serum table " << (a ? a->frames : 0) << " frames, single cycle " << (b ? b->frames : 0) << ", long sound " << (c ? c->frames : 0) << "\n";
}

struct Render { double rms = 0, peak = 0, tailRms = 0; bool nan = false; int maxVoices = 0; double cpu = 0; };

static Render play (GhostSynthProcessor& p, const std::vector<int>& notes, double holdSec, double releaseSec, bool legato = false)
{
    const double sr = 48000; const int bs = 256;
    p.setPlayConfigDetails (0, 2, sr, bs);
    p.prepareToPlay (sr, bs);
    juce::AudioBuffer<float> buf (2, bs);
    Render r;
    const int holdBlocks = (int) (holdSec * sr / bs), relBlocks = (int) (releaseSec * sr / bs);
    double sum = 0, tail = 0; long cnt = 0, tcnt = 0;
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    for (int b = 0; b < holdBlocks + relBlocks; ++b)
    {
        juce::MidiBuffer m;
        if (b == 0)
        {
            if (legato) for (size_t i = 0; i < notes.size(); ++i) m.addEvent (juce::MidiMessage::noteOn (1, notes[i], (juce::uint8) 100), (int) i * 40);
            else for (int n : notes) m.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) 100), 0);
        }
        if (b == holdBlocks) for (int n : notes) m.addEvent (juce::MidiMessage::noteOff (1, n), 0);
        p.processBlock (buf, m);
        r.maxVoices = std::max (r.maxVoices, p.activeVoices());
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < bs; ++i)
            {
                const float v = buf.getSample (c, i);
                if (! std::isfinite (v)) r.nan = true;
                r.peak = std::max (r.peak, (double) std::abs (v));
                if (b < holdBlocks) { sum += v * v; ++cnt; }
                if (b >= holdBlocks + relBlocks - (int) (0.3 * sr / bs)) { tail += v * v; ++tcnt; }
            }
    }
    r.cpu = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0 / ((holdBlocks + relBlocks) * bs / sr);
    r.rms = std::sqrt (sum / std::max (1L, cnt));
    r.tailRms = std::sqrt (tail / std::max (1L, tcnt));
    return r;
}

static void testPresets()
{
    std::cout << "[2] every preset: plays, no clipping, no NaN, releases\n";
    const auto& all = gs::presets();
    double worstCpu = 0; juce::String worstName;
    for (int i = 0; i < (int) all.size(); ++i)
    {
        GhostSynthProcessor p;
        p.loadFactoryPreset (i);
        const auto& pr = all[(size_t) i];
        const bool low = pr.category == "808s" || pr.category == "Bass";
        const bool longTail = pr.category == "Pads" || pr.name == "Church Bell" || pr.name == "Ambient Wash" || pr.name == "Dark Drone" || pr.name == "Vinyl Pad" || pr.name == "Riser";
        std::vector<int> notes = low ? std::vector<int> { 36 } : std::vector<int> { 60, 64, 67 };
        auto r = play (p, notes, 1.5, longTail ? 6.0 : 3.0);
        const double db = juce::Decibels::gainToDecibels (r.rms), tdb = juce::Decibels::gainToDecibels (r.tailRms + 1e-9);
        CHECK (! r.nan, pr.name << ": NaN");
        CHECK (r.peak <= 1.0, pr.name << ": clips (" << r.peak << ")");
        CHECK (db > -40.0, pr.name << ": too quiet (" << db << " dB)");
        CHECK (tdb < db - 20.0, pr.name << ": doesn't release (tail " << tdb << " dB)");
        if (r.cpu > worstCpu) { worstCpu = r.cpu; worstName = pr.name; }
        std::cout << "  " << std::left << std::setw (18) << pr.category.toStdString() << std::setw (20) << pr.name.toStdString() << " rms " << std::setw (6) << juce::String (db, 1)
                  << " dB  peak " << std::setw (6) << juce::String (juce::Decibels::gainToDecibels (r.peak), 1) << " dB  voices " << r.maxVoices << "\n";
    }
    std::cout << "  heaviest preset: " << worstName << " at " << juce::String (worstCpu * 100, 1) << "% of one core (3-note chord)\n";
}

static void testVoices()
{
    std::cout << "[3] mono / glide, poly, macros\n";
    {
        GhostSynthProcessor p; p.loadFactoryPreset (1); // 808 Classic (mono)
        auto r = play (p, { 36, 43, 48 }, 1.0, 1.0, true);
        CHECK (r.maxVoices == 1, "808 is mono (" << r.maxVoices << " voices)");
    }
    {
        GhostSynthProcessor p; p.loadFactoryPreset (0);
        auto r = play (p, { 48, 52, 55, 59, 62, 64 }, 1.0, 1.0);
        CHECK (r.maxVoices == 6, "6-note chord uses 6 voices (" << r.maxVoices << ")");
    }
    {
        GhostSynthProcessor p; p.loadFactoryPreset (0);
        auto a = play (p, { 60 }, 1.0, 0.5);
        p.apvts.getParameter ("macro1")->setValueNotifyingHost (1.0f);  // Tone -> cutoff
        p.apvts.getParameter ("flt_cutoff")->setValueNotifyingHost (p.apvts.getParameter ("flt_cutoff")->convertTo0to1 (300));
        auto dark = play (p, { 60 }, 1.0, 0.5);
        p.apvts.getParameter ("macro1")->setValueNotifyingHost (0.0f);
        auto darker = play (p, { 60 }, 1.0, 0.5);
        CHECK (dark.rms > darker.rms * 1.1, "macro 1 opens the filter");
        juce::ignoreUnused (a);
    }
    std::cout << "  ok\n";
}

static void testState()
{
    std::cout << "[4] save / load (with an imported wavetable)\n";
    auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("gs_import").getChildFile ("serum.wav");
    GhostSynthProcessor a;
    a.loadFactoryPreset (20);
    juce::String err;
    CHECK (a.importWavetable (1, f, err), "import into osc B: " << err);
    a.apvts.getParameter ("b_on")->setValueNotifyingHost (1.0f);
    juce::MemoryBlock mb; a.getStateInformation (mb);
    GhostSynthProcessor b; b.setStateInformation (mb.getData(), (int) mb.getSize());
    CHECK (b.presetName == a.presetName && b.macroNames == a.macroNames, "preset name + macros");
    CHECK (b.importedName (1) == "serum", "imported table restored");
    CHECK ((int) b.apvts.getRawParameterValue ("b_table")->load() == 20, "osc B points at the imported table");
    auto r = play (b, { 60 }, 0.5, 0.5);
    CHECK (r.rms > 0.001 && ! r.nan, "restored patch plays");
    std::cout << "  " << b.presetName << " restored, imported table '" << b.importedName (1) << "'\n";
}

static void shots (const juce::File& dir)
{
    std::cout << "[5] screenshots\n";
    dir.createDirectory();
    GhostSynthProcessor p;
    p.loadFactoryPreset (15); // Rage Lead
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    auto* e = dynamic_cast<GhostSynthEditor*> (ed.get());
    const char* names[] = { "1-main.png", "2-osc-filter.png", "3-env-lfo.png", "4-mod.png", "5-fx.png" };
    for (int i = 0; i < 5; ++i)
    {
        if (i == 1) p.loadFactoryPreset (11); // Wobble Bass
        if (i == 2) p.loadFactoryPreset (40); // Ethereal Pad
        e->showPage (i);
        e->refresh();
        auto img = e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f);
        auto f = dir.getChildFile (names[i]); f.deleteFile();
        juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
    }
}

static void calibrate()
{
    // loudest 50 ms RMS of each preset (master at its preset value), for level matching
    const auto& all = gs::presets();
    for (int i = 0; i < (int) all.size(); ++i)
    {
        GhostSynthProcessor p; p.loadFactoryPreset (i);
        const auto& pr = all[(size_t) i];
        const bool low = pr.category == "808s" || pr.category == "Bass";
        std::vector<int> notes = low ? std::vector<int> { 36 } : std::vector<int> { 60, 64, 67 };
        const double sr = 48000; const int bs = 240; // 5 ms blocks
        p.setPlayConfigDetails (0, 2, sr, bs); p.prepareToPlay (sr, bs);
        juce::AudioBuffer<float> buf (2, bs);
        std::vector<double> blockPow;
        for (int b = 0; b < 400; ++b)
        {
            juce::MidiBuffer m;
            if (b == 0) for (int n : notes) m.addEvent (juce::MidiMessage::noteOn (1, n, (juce::uint8) 100), 0);
            if (b == 300) for (int n : notes) m.addEvent (juce::MidiMessage::noteOff (1, n), 0);
            p.processBlock (buf, m);
            double s2 = 0; for (int c = 0; c < 2; ++c) for (int k = 0; k < bs; ++k) s2 += buf.getSample (c, k) * buf.getSample (c, k);
            blockPow.push_back (s2 / (2 * bs));
        }
        double best = 0;
        for (size_t b = 0; b + 10 <= blockPow.size(); ++b) { double s2 = 0; for (size_t k = 0; k < 10; ++k) s2 += blockPow[b + k]; best = std::max (best, s2 / 10); }
        std::cout << "CAL|" << pr.name << "|" << juce::Decibels::gainToDecibels (std::sqrt (best)) << "|" << p.apvts.getRawParameterValue ("master")->load() << "\n";
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc >= 2 && juce::String (argv[1]) == "--calibrate") { calibrate(); return 0; }
    testTables();
    testPresets();
    testVoices();
    testState();
    if (argc >= 3 && juce::String (argv[1]) == "--shots") shots (juce::File (argv[2]));
    std::cout << (failures == 0 ? "ALL TESTS PASSED\n" : "TESTS FAILED: " + std::to_string (failures) + "\n");
    return failures == 0 ? 0 : 1;
}
