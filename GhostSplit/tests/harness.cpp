// GhostSplit tests. Usage: GhostSplitTest [--shots <dir>]
//   GHOSTSPLIT_ORT=<path to libonnxruntime>   enables the ONNX Runtime tests (dummy model built by tests/mkdummy.py)
//   GHOSTSPLIT_DUMMY=<dummy6.onnx>
//   GHOSTSPLIT_MODELS=<folder with the real models>  enables the real-separation test (CI)
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "../Source/DrumSplit.h"
#include "../Source/Separator.h"
#include "../Source/Models.h"
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "../../GhostDrums/Source/Kit.h"
#include <iostream>
#include <iomanip>

using namespace gsp;
static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { ++failures; std::cout << "  FAIL: " << msg << "\n"; } } while (0)

static Buf sumOf (const std::vector<const Buf*>& parts, int len)
{
    Buf s (2, len); s.clear();
    for (auto* p : parts) for (int c = 0; c < 2; ++c) s.addFrom (c, 0, *p, juce::jmin (c, p->getNumChannels() - 1), 0, juce::jmin (len, p->getNumSamples()));
    return s;
}

// ------------------------------------------------------------------ drum material (GhostDrums kit, one class at a time)
static Buf renderLanes (const std::vector<std::pair<int, std::vector<int>>>& lanes, int kit, double sr, int steps, double stepSec, unsigned seed, bool tom)
{
    gd::Kit k; k.prepare (sr); k.kit = kit;
    const int len = (int) (steps * stepSec * sr) + (int) sr;
    Buf b (2, len); b.clear();
    juce::Random r ((juce::int64) seed);
    int pos = 0;
    std::vector<float> L ((size_t) len), R ((size_t) len);
    for (int s = 0; s < steps; ++s)
    {
        for (auto& [lane, hits] : lanes) for (int h : hits) if (h == s % 16) k.trigger (lane, 0.6f + 0.4f * r.nextFloat(), 0, false);
        const int end = (int) ((s + 1) * stepSec * sr);
        k.render (L.data() + pos, R.data() + pos, end - pos);
        pos = end;
    }
    k.render (L.data() + pos, R.data() + pos, len - pos);
    for (int i = 0; i < len; ++i) { b.setSample (0, i, L[(size_t) i]); b.setSample (1, i, R[(size_t) i]); }
    if (tom)
        for (int s = 0; s < steps; ++s) if (s % 16 == 14 || s % 16 == 15)
        {
            const int st = (int) (s * stepSec * sr); const float f0 = s % 16 == 14 ? 140.0f : 105.0f; double ph = 0;
            for (int i = 0; i < (int) (0.35 * sr) && st + i < len; ++i)
            {
                const double t = i / sr; ph += (f0 * (1 + 0.3 * std::exp (-t / 0.02))) / sr;
                const float v = (float) (std::sin (6.2831853 * ph) * std::exp (-t / 0.12) * 0.5);
                b.addSample (0, st + i, v); b.addSample (1, st + i, v);
            }
        }
    return b;
}

struct DrumCase { Buf kick, snare, hats, perc, mix; };
static DrumCase makeDrums (int run, double sr)
{
    const int kit = run % 3; const bool busy = run >= 3;
    const int steps = 64; const double stepSec = 60.0 / (busy ? 142 : 92) / 4;
    DrumCase d;
    d.kick = renderLanes ({ { gd::Kick, busy ? std::vector<int> { 0, 6, 9, 11 } : std::vector<int> { 0, 3, 8, 10 } } }, kit, sr, steps, stepSec, 1 + run, false);
    d.snare = renderLanes ({ { gd::Snare, busy ? std::vector<int> { 4, 12, 15 } : std::vector<int> { 4, 12 } }, { gd::Clap, { 12 } } }, kit, sr, steps, stepSec, 2 + run, false);
    d.hats = renderLanes ({ { gd::Hat, busy ? std::vector<int> { 0, 1, 2, 3, 4, 6, 7, 8, 9, 10, 11, 12, 14 } : std::vector<int> { 0, 2, 4, 6, 8, 10, 12, 13 } },
                            { gd::OpenHat, busy ? std::vector<int> { 5 } : std::vector<int> { 14 } } }, kit, sr, steps, stepSec, 3 + run, false);
    d.perc = renderLanes ({ { gd::Perc, busy ? std::vector<int> { 3, 13 } : std::vector<int> { 7, 11 } } }, kit, sr, steps, stepSec, 4 + run, ! busy);
    d.mix = sumOf ({ &d.kick, &d.snare, &d.hats, &d.perc }, d.kick.getNumSamples());
    return d;
}

// ------------------------------------------------------------------ 1. drum splitter
static void testDrumSplit()
{
    std::cout << "[drums] split loops into kick / snare / hats / perc (3 kits x 2 grooves)\n";
    const double sr = 44100;
    double gainSum[4] {}, sdrSum[4] {};
    for (int run = 0; run < 6; ++run)
    {
        auto d = makeDrums (run, sr);
        DrumSplitter ds;
        const double t0 = juce::Time::getMillisecondCounterHiRes();
        auto parts = ds.split (d.mix, sr, {});
        const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
        const Buf* refs[] = { &d.kick, &d.snare, &d.hats, &d.perc };
        std::cout << "  " << (run >= 3 ? "busy " : "basic") << " kit " << run % 3 << " (" << std::fixed << std::setprecision (0) << ms << " ms / "
                  << std::setprecision (1) << d.mix.getNumSamples() / sr << " s):";
        for (int p = 0; p < kDrumParts; ++p)
        {
            const double s = sdr (*refs[p], parts[(size_t) p]), base = sdr (*refs[p], d.mix);
            std::cout << "  " << drumPartNames()[p] << " " << s << " dB";
            gainSum[p] += s - base; sdrSum[p] += s;
        }
        auto sum = sumOf ({ &parts[0], &parts[1], &parts[2], &parts[3] }, d.mix.getNumSamples());
        const double recon = sdr (d.mix, sum);
        std::cout << "  | parts add back up: " << recon << " dB\n";
        CHECK (recon > 40, "drum parts must sum to the input (" << recon << " dB)");
        CHECK (ms < 1000.0 * d.mix.getNumSamples() / sr, "drum split slower than real time");
    }
    std::cout << "  average improvement over the raw loop:";
    for (int p = 0; p < kDrumParts; ++p) std::cout << "  " << drumPartNames()[p] << " +" << gainSum[p] / 6 << " dB";
    std::cout << "\n";
    CHECK (gainSum[Kick] / 6 > 6 && gainSum[Snare] / 6 > 12 && gainSum[Hats] / 6 > 15 && gainSum[Perc] / 6 > 6, "drum split improvement too small");
    CHECK (sdrSum[Kick] / 6 > 9 && sdrSum[Snare] / 6 > 8, "kick / snare SDR too low");
}

// ------------------------------------------------------------------ 2. refine: residual sharing + clean-up keep the sum
static void testRefine()
{
    std::cout << "[refine] stems always add back up to the mix\n";
    const int N = 44100 * 4;
    Buf mix (2, N), a (2, N), b (2, N);
    juce::Random r (5);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < N; ++i)
        {
            const float x = std::sin (i * 0.031f) * 0.3f, y = (r.nextFloat() * 2 - 1) * 0.1f;
            mix.setSample (c, i, x + y);
            a.setSample (c, i, x * 0.8f + y * 0.1f); // imperfect estimates: missing energy + bleed
            b.setSample (c, i, y * 0.7f + x * 0.05f);
        }
    for (float clean : { 0.0f, 0.5f, 1.0f })
    {
        Buf a2, b2; a2.makeCopyOf (a); b2.makeCopyOf (b);
        Separator::refine (mix, { &a2, &b2 }, true, clean);
        const double recon = sdr (mix, sumOf ({ &a2, &b2 }, N));
        std::cout << "  cleanup " << clean << ": sum vs mix " << recon << " dB\n";
        CHECK (recon > 50, "refine broke the sum at cleanup " << clean);
    }
}

// ------------------------------------------------------------------ 3. ONNX Runtime plumbing with a dummy model
static void testOnnxPlumbing()
{
    const auto lib = juce::File (juce::SystemStats::getEnvironmentVariable ("GHOSTSPLIT_ORT", {}));
    const auto dummy = juce::File (juce::SystemStats::getEnvironmentVariable ("GHOSTSPLIT_DUMMY", {}));
    if (! lib.existsAsFile() || ! dummy.existsAsFile()) { std::cout << "[onnx] skipped (set GHOSTSPLIT_ORT + GHOSTSPLIT_DUMMY)\n"; return; }
    std::cout << "[onnx] runtime " << Separator::runtimeVersion (lib) << ": chunked inference with a dummy 6-stem model\n";
    CHECK (Separator::runtimeVersion (lib).isNotEmpty(), "ORT didn't load");
    const int N = 44100 * 20 + 1234; // 20 s: several overlapping 7.8 s segments
    Buf mix (2, N);
    juce::Random r (9);
    for (int c = 0; c < 2; ++c) for (int i = 0; i < N; ++i) mix.setSample (c, i, std::sin (i * 0.01f + c) * 0.5f + (r.nextFloat() - 0.5f) * 0.1f);
    std::atomic<bool> cancel { false };
    int calls = 0;
    auto stems = Separator::runOnnx (lib, dummy, mix, 2, cancel, [&] (float) { ++calls; });
    CHECK (stems.size() == 6, "expected 6 stems, got " << stems.size());
    const float scale[] = { 0.5f, 0.25f, 0.1f, 0.05f, 0.06f, 0.04f };
    double worst = 0;
    for (size_t s = 0; s < stems.size(); ++s)
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < N; ++i) worst = std::max (worst, (double) std::abs (stems[s].getSample (c, i) - scale[s] * mix.getSample (c, i)));
    std::cout << "  " << stems.size() << " stems, " << calls << " chunks, max error vs exact " << worst << "\n";
    CHECK (worst < 1e-4, "overlap-add / tensor layout error " << worst);

    // full pipeline: FAST mode with the dummy standing in for htdemucs_6s, 4-stem fold-down + refine
    ModelPaths mp; mp.runtime = lib; mp.sixStem = dummy;
    std::array<Buf, kStems> out; std::array<bool, kStems> produced {};
    SplitRequest req; req.stems = 4;
    auto err = Separator::run (mix, req, mp, cancel, {}, out, produced);
    CHECK (err.isEmpty(), "pipeline error: " << err);
    CHECK (produced[Vocals] && produced[Drums] && produced[Bass] && produced[Other] && ! produced[Guitar] && ! produced[Piano], "4-stem fold-down");
    if (produced[Other])
    {
        auto sum = sumOf ({ &out[Vocals], &out[Drums], &out[Bass], &out[Other] }, N);
        CHECK (sdr (mix, sum) > 50, "4 stems don't add up to the mix");
        // vocals = model output 3 = 0.05 * mix
        CHECK (sdr (mix, [&] { Buf v; v.makeCopyOf (out[Vocals]); v.applyGain (20.0f); return v; }()) > 30, "stem routing (vocals)");
    }

    // cancel mid-way
    std::atomic<bool> cancel2 { false };
    int n2 = 0;
    bool threw = false;
    try { Separator::runOnnx (lib, dummy, mix, 2, cancel2, [&] (float) { if (++n2 == 1) cancel2.store (true); }); }
    catch (...) { threw = true; }
    CHECK (threw && n2 == 1, "cancel didn't stop the run");
    // error path: a model file that isn't ONNX
    auto bogus = juce::File::createTempFile (".onnx"); bogus.replaceWithText ("not a model");
    bool errored = false;
    try { Separator::runOnnx (lib, bogus, mix, 2, cancel, {}); } catch (const std::exception& e) { errored = true; std::cout << "  bad model -> \"" << juce::String (e.what()).substring (0, 70) << "...\"\n"; }
    CHECK (errored, "a corrupt model must raise an error, not crash");
    bogus.deleteFile();
}

// ------------------------------------------------------------------ 4. real Demucs separation (CI, with the models downloaded)
static Buf synthBass (int N, double sr, juce::Random& r)
{
    Buf b (2, N); b.clear();
    const int notes[] = { 33, 33, 36, 31 };
    double ph = 0;
    for (int i = 0; i < N; ++i)
    {
        const int bar = (int) (i / (sr * 2.0)) % 4;
        const double f = 440.0 * std::pow (2.0, (notes[bar] - 69) / 12.0), t = std::fmod (i / sr, 0.5);
        ph += f / sr;
        const double saw = 2 * (ph - std::floor (ph)) - 1;
        const float v = (float) (std::tanh (2.5 * (0.6 * std::sin (6.2831853 * ph) + 0.25 * saw)) * 0.35 * std::exp (-t * 1.5));
        b.setSample (0, i, v); b.setSample (1, i, v);
    }
    juce::ignoreUnused (r);
    return b;
}
static Buf synthVocal (int N, double sr, juce::Random& r)
{
    // sung "ah"/"oh" melody: glottal-ish harmonics through formants, vibrato, phrases with breaths
    Buf b (2, N); b.clear();
    const int mel[] = { 64, 67, 69, 67, 64, 62, 60, 62 };
    double ph = 0, vib = 0;
    for (int i = 0; i < N; ++i)
    {
        const double t = i / sr;
        const int idx = (int) (t / 0.75) % 8;
        const double within = std::fmod (t, 0.75);
        const double env = within < 0.05 ? within / 0.05 : (within > 0.65 ? std::max (0.0, (0.75 - within) / 0.1) : 1.0);
        vib += 5.5 / sr;
        const double f0 = 440.0 * std::pow (2.0, (mel[idx] - 69) / 12.0 + 0.004 * std::sin (6.2831853 * vib));
        ph += f0 / sr;
        const double F1 = idx % 2 ? 700 : 500, F2 = idx % 2 ? 1200 : 900;
        double s = 0;
        for (int k = 1; f0 * k < 5000; ++k)
        {
            const double f = f0 * k;
            const double g = 1.0 / (1 + std::pow ((f - F1) / 90, 2)) + 0.6 / (1 + std::pow ((f - F2) / 110, 2)) + 0.2 / (1 + std::pow ((f - 2800) / 200, 2)) + 0.02;
            s += std::sin (6.2831853 * ph * k) * g / k;
        }
        const float v = (float) (s * env * 0.18 + (r.nextFloat() - 0.5) * 0.004 * env);
        b.setSample (0, i, v); b.setSample (1, i, v * 0.98f);
    }
    return b;
}

static void testRealSeparation()
{
    const auto dir = juce::SystemStats::getEnvironmentVariable ("GHOSTSPLIT_MODELS", {});
    if (dir.isEmpty() || ! fastReady() || modelPaths().sixStem.getSize() < 10 * 1024 * 1024) { std::cout << "[ai] real separation skipped (no models; CI runs it)\n"; return; }
    std::cout << "[ai] Demucs FAST (htdemucs_6s) on a synthetic song: drums + bass + sung melody\n";
    const double sr = kModelRate;
    juce::Random r (3);
    auto d = makeDrums (1, sr); // ~11 s of drums
    const int N = d.mix.getNumSamples();
    auto bass = synthBass (N, sr, r);
    auto voc = synthVocal (N, sr, r);
    auto mix = sumOf ({ &d.mix, &bass, &voc }, N);
    std::atomic<bool> cancel { false };
    std::array<Buf, kStems> out; std::array<bool, kStems> produced {};
    SplitRequest req; req.stems = 4;
    const double t0 = juce::Time::getMillisecondCounterHiRes();
    juce::String lastStage;
    auto err = Separator::run (mix, req, modelPaths(), cancel, [&] (float, const juce::String& s) { lastStage = s; }, out, produced);
    const double secs = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
    CHECK (err.isEmpty(), "separation failed: " << err);
    if (! err.isEmpty()) return;
    const double sv = sdr (voc, out[Vocals]), sd = sdr (d.mix, out[Drums]), sb = sdr (bass, out[Bass]);
    std::cout << "  " << std::setprecision (1) << secs << " s for " << N / sr << " s of audio (" << Separator::defaultThreads() << " threads)\n"
              << "  SDR  vocals " << sv << " dB (mix " << sdr (voc, mix) << ")   drums " << sd << " dB (mix " << sdr (d.mix, mix) << ")   bass " << sb << " dB (mix " << sdr (bass, mix) << ")\n";
    CHECK (sv > sdr (voc, mix) + 3 && sd > sdr (d.mix, mix) + 3 && sb > sdr (bass, mix) + 3, "AI separation didn't separate");
    auto sum = sumOf ({ &out[Vocals], &out[Drums], &out[Bass], &out[Other] }, N);
    CHECK (sdr (mix, sum) > 40, "stems must add up to the mix");
}

// ------------------------------------------------------------------ 4b. installing the engine from the official archives
static void testArchiveExtract()
{
    std::cout << "[models] unpack the ONNX Runtime library from .tgz and .zip release archives\n";
    auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("gsp_arch"); tmp.deleteRecursively(); tmp.createDirectory();
    juce::MemoryBlock payload; { juce::Random r (2); for (int i = 0; i < 300000; ++i) { const char c = (char) r.nextInt (256); payload.append (&c, 1); } }
    // tar.gz with a decoy entry first, then the library, plus a symlink pointing at it
    auto tgz = tmp.getChildFile ("onnxruntime-osx-arm64-1.22.0.tgz");
    {
        juce::FileOutputStream fo (tgz);
        juce::GZIPCompressorOutputStream gz (fo, 6, juce::GZIPCompressorOutputStream::windowBitsGZIP);
        auto entry = [&] (const juce::String& name, const juce::MemoryBlock& data, char type)
        {
            char h[512] {}; std::strncpy (h, name.toRawUTF8(), 99);
            std::snprintf (h + 124, 12, "%011o", (unsigned) data.getSize()); h[156] = type; memcpy (h + 257, "ustar", 5);
            gz.write (h, 512); gz.write (data.getData(), data.getSize());
            const int pad = (int) ((512 - data.getSize() % 512) % 512); juce::HeapBlock<char> z ((size_t) pad + 1, true); gz.write (z, (size_t) pad);
        };
        juce::MemoryBlock decoy ("decoy decoy", 11), none;
        entry ("onnxruntime-osx-arm64-1.22.0/include/onnxruntime_c_api.h", decoy, '0');
        entry ("onnxruntime-osx-arm64-1.22.0/lib/libonnxruntime.dylib", none, '2');
        entry ("onnxruntime-osx-arm64-1.22.0/lib/libonnxruntime.1.22.0.dylib", payload, '0');
        char end[1024] {}; gz.write (end, 1024);
    }
    auto out1 = tmp.getChildFile ("a.bin");
    CHECK (extractMember (tgz, "lib/libonnxruntime.1.22.0.dylib", out1), "tgz extract");
    juce::MemoryBlock got; out1.loadFileAsData (got);
    CHECK (got == payload, "tgz payload intact (" << (int) got.getSize() << " bytes)");
    // zip
    auto zipF = tmp.getChildFile ("onnxruntime-win-x64-1.22.0.zip");
    {
        auto src = tmp.getChildFile ("onnxruntime.dll"); src.replaceWithData (payload.getData(), payload.getSize());
        juce::ZipFile::Builder b; b.addFile (src, 6, "onnxruntime-win-x64-1.22.0/lib/onnxruntime.dll");
        juce::FileOutputStream fo (zipF); b.writeToStream (fo, nullptr);
    }
    auto out2 = tmp.getChildFile ("b.bin");
    CHECK (extractMember (zipF, "lib/onnxruntime.dll", out2), "zip extract");
    juce::MemoryBlock got2; out2.loadFileAsData (got2);
    CHECK (got2 == payload, "zip payload intact");
    CHECK (! extractMember (tgz, "lib/missing.dylib", tmp.getChildFile ("c.bin")), "missing member reports failure");
    // NuGet package (a zip with a .nupkg name; libraries under runtimes/<rid>/native/)
    auto nupkg = tmp.getChildFile ("microsoft.ml.onnxruntime.1.22.0.nupkg");
    {
        auto src = tmp.getChildFile ("libonnxruntime.so"); src.replaceWithData (payload.getData(), payload.getSize());
        auto dec = tmp.getChildFile ("decoy.txt"); dec.replaceWithText ("decoy");
        juce::ZipFile::Builder b;
        b.addFile (dec, 6, "runtimes/linux-arm64/native/libonnxruntime.so");
        b.addFile (src, 6, "runtimes/linux-x64/native/libonnxruntime.so");
        juce::FileOutputStream fo (nupkg); b.writeToStream (fo, nullptr);
    }
    CHECK (isZipFile (nupkg) && ! isZipFile (tgz), "zip detected by content, not extension");
    auto out3 = tmp.getChildFile ("d.bin");
    CHECK (extractMember (nupkg, "runtimes/linux-x64/native/libonnxruntime.so", out3), "nupkg extract");
    juce::MemoryBlock got3; out3.loadFileAsData (got3);
    CHECK (got3 == payload, "nupkg payload intact (picked linux-x64, not the arm64 decoy)");
    CHECK (runtimeArchiveUrls()[0].startsWith ("https://api.nuget.org/") && runtimeArchiveMembers()[0].startsWith ("runtimes/"), "NuGet is tried first");
    tmp.deleteRecursively();
}

// ------------------------------------------------------------------ 5. the plugin: load -> split -> lanes -> playback -> state
struct FakeHead : juce::AudioPlayHead
{
    double bpm = 120, ppq = 0; bool playing = false;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setBpm (bpm); p.setPpqPosition (ppq); p.setIsPlaying (playing); return p; }
};

static juce::File writeWav (const Buf& b, double sr, const juce::String& name)
{
    auto f = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile (name);
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream> (f);
    if (auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (2).withBitsPerSample (24)))
        w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    return f;
}

static bool waitForJob (GhostSplitProcessor& p, double timeoutSec = 600)
{
    const double t0 = juce::Time::getMillisecondCounterHiRes();
    while (p.busy() && juce::Time::getMillisecondCounterHiRes() - t0 < timeoutSec * 1000) juce::Thread::sleep (20);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    return ! p.busy();
}

static double rms (const juce::AudioBuffer<float>& b) { double s = 0; for (int c = 0; c < b.getNumChannels(); ++c) for (int i = 0; i < b.getNumSamples(); ++i) s += (double) b.getSample (c, i) * b.getSample (c, i); return std::sqrt (s / std::max (1, b.getNumChannels() * b.getNumSamples())); }

static juce::File outDir() { return juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("GhostSplitTestOut"); }

static void testPluginDrumLoop()
{
    std::cout << "[plugin] drum loop at 48 kHz: load -> split -> lanes -> playback -> save/restore\n";
    auto d = makeDrums (2, 48000.0);
    const auto f = writeWav (d.mix, 48000.0, "GhostSplit test loop.wav");
    GhostSplitProcessor p;
    FakeHead head; p.setPlayHead (&head);
    p.setPlayConfigDetails (0, 2, 48000, 512);
    p.prepareToPlay (48000, 512);
    CHECK (p.loadSource (f), "load wav");
    CHECK ((int) p.p ("mode") == 1, "a 12 s file should switch to DRUM LOOP mode");
    p.setParam ("clean_loop", 0);
    CHECK (p.startSplit(), "split starts: " << p.jobStatus());
    CHECK (waitForJob (p), "job finished");
    auto set = p.lanes();
    CHECK (set != nullptr, "lanes published: " << p.jobStatus());
    if (set == nullptr) return;
    int n = 0; for (int l = 0; l < kLanes; ++l) n += set->has (l) ? 1 : 0;
    CHECK (n == 4 && set->has (LKick) && set->has (LSnare) && set->has (LHats) && set->has (LPerc), "4 drum lanes, got " << n);
    CHECK (std::abs (set->length - (int) (d.mix.getNumSamples() * 44100.0 / 48000.0)) < 64, "resampled to 44.1 kHz");
    for (int l = LKick; l <= LPerc; ++l) CHECK (set->files[(size_t) l].existsAsFile() && set->files[(size_t) l].getSize() > 10000, "wav for lane " << l);
    CHECK (p.allLaneFiles().size() == 4, "drag-all lists 4 files");
    std::cout << "  status: " << p.jobStatus() << "\n  tempo " << set->bpm << " BPM (true 92), files in " << set->folder.getFullPathName() << "\n";
    CHECK (std::abs (set->bpm - 92) < 1.5 || std::abs (set->bpm - 184) < 3, "tempo detection");

    // playback: preview, then solo the kick
    juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi;
    p.setPreview (true);
    double all = 0; for (int b = 0; b < 40; ++b) { p.processBlock (buf, midi); all += rms (buf); }
    p.setParam ("solo6", 1);
    for (int b = 0; b < 20; ++b) p.processBlock (buf, midi); // let the gain smoothing settle
    double kickOnly = 0; for (int b = 0; b < 40; ++b) { p.processBlock (buf, midi); kickOnly += rms (buf); }
    p.setParam ("solo6", 0); p.setParam ("master", -60);
    for (int b = 0; b < 30; ++b) p.processBlock (buf, midi);
    double silent = 0; for (int b = 0; b < 10; ++b) { p.processBlock (buf, midi); silent += rms (buf); }
    p.setParam ("master", 0);
    std::cout << "  playback rms: all " << all / 40 << ", kick solo " << kickOnly / 40 << ", master -inf " << silent / 10 << "\n";
    CHECK (all > 0.01 && kickOnly > 0.003 && kickOnly < all && silent < 1e-4, "preview / solo / master");
    // follow FL: host at bar 2 = 2 s at 120 BPM
    p.setPreview (false); head.playing = true; head.bpm = 120; head.ppq = 4.0;
    p.processBlock (buf, midi);
    CHECK (std::abs (p.positionSeconds() - 2.0) < 0.05, "follows FL's transport, at " << p.positionSeconds());
    head.playing = false;

    // save / restore (stems reload from the WAVs)
    juce::MemoryBlock mb; p.getStateInformation (mb);
    GhostSplitProcessor q; q.setStateInformation (mb.getData(), (int) mb.getSize());
    auto s2 = q.lanes();
    CHECK (s2 != nullptr && s2->has (LKick) && s2->has (LPerc) && s2->length == set->length && (int) q.p ("mode") == 1, "state round trip reloads the stems");
}

static void testPluginSong()
{
    std::cout << "[plugin] song mode\n";
    GhostSplitProcessor p;
    p.setPlayConfigDetails (0, 2, 44100, 512);
    p.prepareToPlay (44100, 512);
    juce::Random r (4);
    auto d = makeDrums (0, 44100.0);
    const int N = d.mix.getNumSamples();
    auto bass = synthBass (N, 44100.0, r);
    auto voc = synthVocal (N, 44100.0, r);
    auto mix = sumOf ({ &d.mix, &bass, &voc }, N);
    Buf longMix (2, N * 6); // a 68 s "song"
    for (int k = 0; k < 6; ++k) for (int c = 0; c < 2; ++c) longMix.copyFrom (c, k * N, mix, c, 0, N);
    const auto f = writeWav (longMix, 44100.0, "GhostSplit test song.wav");
    CHECK (p.loadSource (f), "load song");
    CHECK ((int) p.p ("mode") == 0, "a long file stays in SONG mode");
    if (! fastReady())
    {
        CHECK (! p.startSplit() && p.jobStatus().contains ("DOWNLOAD"), "without models SPLIT explains what to download: " << p.jobStatus());
        std::cout << "  no models here -> \"" << p.jobStatus() << "\"\n";
        return;
    }
    p.setParam ("split_drums", 1);
    p.setParam ("stems", 1);
    CHECK (p.startSplit(), "song split starts: " << p.jobStatus());
    CHECK (waitForJob (p, 1800), "song job finished");
    auto set = p.lanes();
    CHECK (set != nullptr, "song lanes: " << p.jobStatus());
    if (set == nullptr) return;
    std::cout << "  " << p.jobStatus() << "\n";
    for (int l : { LVocals, LDrums, LBass, LGuitar, LPiano, LOther, LKick, LSnare, LHats, LPerc }) CHECK (set->has (l), "lane " << laneNames()[l]);
    CHECK (p.allLaneFiles().size() == 9, "drag-all skips the full drum stem when the parts exist");
}

static void shots (const juce::File& dir)
{
    dir.createDirectory();
    auto snap = [&] (GhostSplitProcessor& p, const char* name)
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto* e = dynamic_cast<GhostSplitEditor*> (ed.get());
        e->refresh(); e->pump();
        auto img = e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f);
        auto f = dir.getChildFile (name); f.deleteFile();
        juce::FileOutputStream os (f); juce::PNGImageFormat().writeImageToStream (img, os);
    };
    { GhostSplitProcessor p; snap (p, "1-empty.png"); }
    {
        GhostSplitProcessor p; p.setPlayConfigDetails (0, 2, 44100, 512); p.prepareToPlay (44100, 512);
        auto d = makeDrums (1, 44100.0);
        p.loadSource (writeWav (d.mix, 44100.0, "Drum loop 92 BPM.wav"));
        p.setParam ("clean_loop", 0);
        p.startSplit(); waitForJob (p);
        p.seek (0.3);
        snap (p, "2-drum-loop.png");
    }
    if (fastReady())
    {
        GhostSplitProcessor p; p.setPlayConfigDetails (0, 2, 44100, 512); p.prepareToPlay (44100, 512);
        juce::Random r (4);
        auto d = makeDrums (0, 44100.0); const int N = d.mix.getNumSamples();
        auto bass = synthBass (N, 44100.0, r); auto voc = synthVocal (N, 44100.0, r);
        auto mix = sumOf ({ &d.mix, &bass, &voc }, N);
        p.loadSource (writeWav (mix, 44100.0, "My Song (demo).wav"));
        p.setParam ("mode", 0); p.setParam ("split_drums", 1); p.setParam ("stems", 1);
        p.startSplit(); waitForJob (p, 1800);
        p.seek (0.45);
        snap (p, "3-song.png");
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    outDir().deleteRecursively();
   #if JUCE_WINDOWS
    _putenv_s ("GHOSTSPLIT_OUT", outDir().getFullPathName().toRawUTF8());
   #else
    setenv ("GHOSTSPLIT_OUT", outDir().getFullPathName().toRawUTF8(), 1);
   #endif
    testDrumSplit();
    testRefine();
    testOnnxPlumbing();
    testRealSeparation();
    testArchiveExtract();
    testPluginDrumLoop();
    testPluginSong();
    if (argc >= 3 && juce::String (argv[1]) == "--shots") shots (juce::File (argv[2]));
    std::cout << (failures == 0 ? "ALL TESTS PASSED\n" : "TESTS FAILED: " + std::to_string (failures) + "\n");
    return failures == 0 ? 0 : 1;
}
