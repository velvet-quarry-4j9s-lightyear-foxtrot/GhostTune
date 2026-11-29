#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "../../GhostChop/Source/Analysis.h"
#include "../../GhostChop/Source/Stretch.h"

using namespace gsp;
using juce::String;

juce::AudioProcessorValueTreeState::ParameterLayout gsp::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto pct = [] (float v, int) { return String (juce::roundToInt (v * 100)) + "%"; };
    auto db = [] (float v, int) { return v <= -59.9f ? String ("-inf") : (v > 0 ? "+" : "") + String (v, 1) + " dB"; };
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "mode", 1 }, "Mode", StringArray { "Song", "Drum loop" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "quality", 1 }, "Quality", StringArray { "Fast", "Best" }, 0));
    l.add (std::make_unique<AudioParameterChoice> (ParameterID { "stems", 1 }, "Stems", StringArray { "4 stems", "6 stems" }, 1));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "split_drums", 1 }, "Split drums too", false));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "clean_loop", 1 }, "Remove non-drum sounds", true));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "sum_mix", 1 }, "Stems add up to the original", true));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "cleanup", 1 }, "Bleed cleanup", NormalisableRange<float> (0, 1), 0.0f, AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "drum_strength", 1 }, "Drum split strength", NormalisableRange<float> (0, 1), 0.3f, AudioParameterFloatAttributes().withStringFromValueFunction (pct)));
    l.add (std::make_unique<AudioParameterBool> (ParameterID { "follow", 1 }, "Play with FL", true));
    l.add (std::make_unique<AudioParameterInt> (ParameterID { "start_bar", 1 }, "Starts at bar", 1, 512, 1));
    l.add (std::make_unique<AudioParameterFloat> (ParameterID { "master", 1 }, "Master", NormalisableRange<float> (-60, 6, 0.1f, 2.5f), 0.0f, AudioParameterFloatAttributes().withStringFromValueFunction (db)));
    for (int i = 0; i < kLanes; ++i)
    {
        const auto n = laneNames()[i];
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { "vol" + String (i), 1 }, n + " volume", NormalisableRange<float> (-60, 6, 0.1f, 2.5f), 0.0f, AudioParameterFloatAttributes().withStringFromValueFunction (db)));
        l.add (std::make_unique<AudioParameterFloat> (ParameterID { "pan" + String (i), 1 }, n + " pan", NormalisableRange<float> (-1, 1), 0.0f,
                                                      AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return std::abs (v) < 0.01f ? String ("C") : String (juce::roundToInt (std::abs (v) * 100)) + (v < 0 ? "L" : "R"); })));
        l.add (std::make_unique<AudioParameterBool> (ParameterID { "mute" + String (i), 1 }, n + " mute", false));
        l.add (std::make_unique<AudioParameterBool> (ParameterID { "solo" + String (i), 1 }, n + " solo", false));
    }
    return l;
}

GhostSplitProcessor::GhostSplitProcessor()
    : AudioProcessor (makeBuses()), juce::Thread ("GhostSplit job"), apvts (*this, nullptr, "GhostSplit", createLayout())
{
    for (int i = 0; i < kLanes; ++i)
    {
        pVol[(size_t) i] = apvts.getRawParameterValue ("vol" + String (i));
        pPan[(size_t) i] = apvts.getRawParameterValue ("pan" + String (i));
        pMute[(size_t) i] = apvts.getRawParameterValue ("mute" + String (i));
        pSolo[(size_t) i] = apvts.getRawParameterValue ("solo" + String (i));
        meters[(size_t) i].store (0);
    }
    pMaster = apvts.getRawParameterValue ("master");
    pFollow = apvts.getRawParameterValue ("follow");
    pStartBar = apvts.getRawParameterValue ("start_bar");
}

GhostSplitProcessor::~GhostSplitProcessor()
{
    cancel.store (true);
    stopThread (15000);
    cancelPendingUpdate();
}

bool GhostSplitProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()) return false;
    for (int i = 1; i < layouts.outputBuses.size(); ++i)
        if (! layouts.outputBuses[i].isDisabled() && layouts.outputBuses[i] != juce::AudioChannelSet::stereo()) return false;
    return layouts.inputBuses.isEmpty();
}

// ================================================================== source + job
bool GhostSplitProcessor::canRead (const juce::File& f)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    return r != nullptr && r->lengthInSamples > 0;
}

bool GhostSplitProcessor::loadSource (const juce::File& f)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr) { setStatus ("Couldn't read " + f.getFileName() + ". Try WAV, MP3, FLAC, AIFF or OGG."); sendChangeMessage(); return false; }
    sourceFile = f;
    const double secs = (double) r->lengthInSamples / r->sampleRate;
    sourceText = String ((int) secs / 60) + ":" + String ((int) secs % 60).paddedLeft ('0', 2) + "  |  " + String (r->sampleRate / 1000.0, 1) + " kHz  |  "
               + (r->numChannels == 1 ? "mono" : "stereo");
    setStatus ("Ready. Pick your settings and hit SPLIT.");
    // a long drum loop is probably a song and vice versa: guess the mode from the length
    if (secs < 30 && (int) p ("mode") == 0 && secs > 0.5) setParam ("mode", 1);
    else if (secs > 60 && (int) p ("mode") == 1) setParam ("mode", 0);
    sendChangeMessage();
    return true;
}

bool GhostSplitProcessor::startSplit()
{
    if (isThreadRunning()) return false;
    if (! sourceFile.existsAsFile()) { setStatus ("Load a song or drum loop first (drag it in, or click LOAD)."); sendChangeMessage(); return false; }
    Settings s;
    s.songMode = (int) p ("mode") == 0;
    s.best = (int) p ("quality") == 1;
    s.stems = (int) p ("stems") == 0 ? 4 : 6;
    s.splitDrums = p ("split_drums") > 0.5f;
    s.cleanLoop = p ("clean_loop") > 0.5f;
    s.sumMix = p ("sum_mix") > 0.5f;
    s.cleanup = p ("cleanup");
    s.drumStrength = p ("drum_strength");
    if (s.songMode && ! modelsReadyFor (s.best, s.stems))
    {
        setStatus (String (s.best ? "BEST" : "FAST") + " mode needs its AI models first. Click DOWNLOAD (about " + String (downloadMegabytes (s.best)) + " MB, once).");
        failed.store (true);
        sendChangeMessage();
        return false;
    }
    jobSettings = s;
    cancel.store (false);
    failed.store (false);
    progress.store (0);
    jobStartMs = juce::Time::getMillisecondCounterHiRes();
    setStatus ("Starting...");
    startThread (juce::Thread::Priority::low);
    sendChangeMessage();
    return true;
}

juce::String GhostSplitProcessor::jobEta() const
{
    if (! isThreadRunning()) return {};
    const double el = (juce::Time::getMillisecondCounterHiRes() - jobStartMs) / 1000.0;
    const float pr = progress.load();
    if (pr < 0.04f || el < 3) return "estimating time...";
    const double left = el * (1.0 - pr) / pr;
    if (left < 60) return "about " + String (juce::jmax (1, (int) std::round (left / 5) * 5)) + " s left";
    return "about " + String ((int) std::ceil (left / 60)) + " min left";
}

static juce::String safeName (juce::String s)
{
    s = s.replaceCharacters ("\\/:*?\"<>|", "---------").trim();
    return s.isEmpty() ? juce::String ("Untitled") : s.substring (0, 80);
}

void GhostSplitProcessor::makePeaks (LaneSet& s)
{
    constexpr int buckets = 1600;
    for (int l = 0; l < kLanes; ++l)
    {
        auto& pk = s.peaks[(size_t) l];
        pk.clear();
        if (! s.has (l)) continue;
        const auto& b = *s.audio[(size_t) l];
        pk.assign (buckets, 0.0f);
        const int n = b.getNumSamples();
        for (int k = 0; k < buckets; ++k)
        {
            const int a = (int) ((juce::int64) n * k / buckets), e = (int) ((juce::int64) n * (k + 1) / buckets);
            float m = 0;
            for (int c = 0; c < b.getNumChannels(); ++c) for (int i = a; i < e; ++i) m = std::max (m, std::abs (b.getSample (c, i)));
            pk[(size_t) k] = m;
        }
    }
}

void GhostSplitProcessor::run()
{
    const auto s = jobSettings;
    finished.reset(); finishedError.clear();
    auto fail = [this] (const String& why) { finishedError = why; failed.store (true); triggerAsyncUpdate(); };
    try
    {
        // 1. read + convert to 44.1 kHz stereo
        setStatus ("Reading " + sourceFile.getFileName() + "...");
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (sourceFile));
        if (r == nullptr) return fail ("Couldn't read the file.");
        if (r->lengthInSamples > (juce::int64) (r->sampleRate * 60 * 20)) return fail ("That file is over 20 minutes. Trim it and try again.");
        Buf in ((int) juce::jmax (1u, r->numChannels > 1 ? 2u : 1u), (int) r->lengthInSamples);
        r->read (&in, 0, (int) r->lengthInSamples, 0, true, true);
        Buf mix (2, in.getNumSamples());
        for (int c = 0; c < 2; ++c) mix.copyFrom (c, 0, in, juce::jmin (c, in.getNumChannels() - 1), 0, in.getNumSamples());
        if (std::abs (r->sampleRate - kModelRate) > 1) { setStatus ("Converting to 44.1 kHz..."); mix = gch::resample (mix, r->sampleRate / kModelRate); }
        progress.store (0.02f);
        if (cancel.load()) return fail ("Cancelled");

        auto set = std::make_shared<LaneSet>();
        set->length = mix.getNumSamples();
        set->title = safeName (sourceFile.getFileNameWithoutExtension());
        setStatus ("Finding the tempo and key...");
        const auto tempo = gch::detectTempo (mix, kModelRate);
        const auto key = gch::detectKey (mix, kModelRate);
        set->bpm = tempo.bpm; set->keyRoot = key.tonic; set->minor = key.minor;
        progress.store (0.04f);

        auto putLane = [&set] (int l, Buf&& b) { set->audio[(size_t) l] = std::make_shared<Buf> (std::move (b)); };
        const auto mp = modelPaths();
        auto drumSplit = [&] (const Buf& drums, float p0, float p1)
        {
            setStatus ("Splitting the drums into kick / snare / hats / perc...");
            DrumSplitter ds; DrumSplitSettings dss; dss.strength = s.drumStrength;
            auto parts = ds.split (drums, kModelRate, dss, &cancel, [&] (float f) { progress.store (p0 + (p1 - p0) * f); });
            if (cancel.load()) return;
            putLane (LKick, std::move (parts[Kick])); putLane (LSnare, std::move (parts[Snare]));
            putLane (LHats, std::move (parts[Hats])); putLane (LPerc, std::move (parts[Perc]));
            set->drumsSplit = true;
        };

        if (s.songMode)
        {
            SplitRequest req; req.best = s.best; req.stems = s.stems; req.sumToMix = s.sumMix; req.cleanup = s.cleanup;
            std::array<Buf, kStems> stems; std::array<bool, kStems> produced {};
            const float aiEnd = s.splitDrums ? 0.84f : 0.94f;
            auto err = Separator::run (mix, req, mp, cancel, [&] (float f, const String& stage)
            {
                progress.store (0.04f + (aiEnd - 0.04f) * f);
                setStatus ("Splitting: " + stage);
            }, stems, produced);
            if (err.isNotEmpty()) return fail (err);
            static const int laneOf[] = { LVocals, LDrums, LBass, LGuitar, LPiano, LOther };
            for (int i = 0; i < kStems; ++i) if (produced[(size_t) i]) putLane (laneOf[i], std::move (stems[(size_t) i]));
            if (s.splitDrums && set->has (LDrums)) drumSplit (*set->audio[LDrums], aiEnd, 0.94f);
        }
        else
        {
            // drum loop: optionally strip the non-drum sounds with the FAST model first
            Buf drums;
            if (s.cleanLoop && fastReady())
            {
                auto stems = Separator::runOnnx (mp.runtime, mp.sixStem, mix, Separator::defaultThreads(), cancel,
                                                 [&] (float f) { progress.store (0.04f + 0.5f * f); setStatus ("Removing the non-drum sounds (FAST model)..."); });
                if (cancel.load() || stems.size() < 4) return fail (cancel.load() ? String ("Cancelled") : String ("The model returned no drums"));
                drums = std::move (stems[0]);
                Buf rest (2, mix.getNumSamples()); rest.makeCopyOf (mix);
                for (int c = 0; c < 2; ++c) rest.addFrom (c, 0, drums, c, 0, mix.getNumSamples(), -1.0f); // everything that isn't drums
                if (s.sumMix) putLane (LOther, std::move (rest));
                else { Buf o (2, mix.getNumSamples()); o.clear(); for (size_t k = 1; k < stems.size(); ++k) for (int c = 0; c < 2; ++c) o.addFrom (c, 0, stems[k], c, 0, mix.getNumSamples()); putLane (LOther, std::move (o)); }
            }
            else drums.makeCopyOf (mix);
            drumSplit (drums, s.cleanLoop && fastReady() ? 0.55f : 0.05f, 0.94f);
        }
        if (cancel.load()) return fail ("Cancelled");

        // write the stems
        setStatus ("Saving the stems...");
        auto folder = juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("GhostSplit").getChildFile (set->title);
        if (auto env = juce::SystemStats::getEnvironmentVariable ("GHOSTSPLIT_OUT", {}); env.isNotEmpty()) folder = juce::File (env).getChildFile (set->title);
        folder.createDirectory();
        set->folder = folder;
        juce::WavAudioFormat wav;
        for (int l = 0; l < kLanes; ++l)
        {
            if (! set->has (l)) continue;
            const auto f = folder.getChildFile (set->title + " - " + laneFileName (l) + ".wav");
            f.deleteFile();
            std::unique_ptr<juce::OutputStream> os = std::make_unique<juce::FileOutputStream> (f);
            if (auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (kModelRate).withNumChannels (2).withBitsPerSample (24)))
            {
                w->writeFromAudioSampleBuffer (*set->audio[(size_t) l], 0, set->audio[(size_t) l]->getNumSamples());
                set->files[(size_t) l] = f;
            }
        }
        makePeaks (*set);
        progress.store (1.0f);
        finished = set;
        triggerAsyncUpdate();
    }
    catch (const std::bad_alloc&) { fail ("Ran out of memory. Try FAST mode or a shorter file."); }
    catch (const std::exception& e) { fail (String ("Error: ") + e.what()); }
}

void GhostSplitProcessor::publish (std::shared_ptr<LaneSet> set)
{
    {
        const juce::SpinLock::ScopedLockType l (laneLock);
        if (current != nullptr) retired.push_back (current);
        current = std::move (set);
    }
    if (retired.size() > 2) retired.erase (retired.begin()); // old sets die here (message thread), never in processBlock
    playPos.store (0);
}

void GhostSplitProcessor::handleAsyncUpdate()
{
    if (finished != nullptr)
    {
        const double secs = (juce::Time::getMillisecondCounterHiRes() - jobStartMs) / 1000.0;
        int n = 0; for (int l = 0; l < kLanes; ++l) n += finished->has (l) ? 1 : 0;
        publish (finished);
        finished.reset();
        setStatus ("Done in " + (secs < 60 ? String ((int) secs) + " s" : String (secs / 60.0, 1) + " min") + ": " + String (n)
                   + " stems. Drag any of them into FL, or DRAG ALL.");
    }
    else if (finishedError.isNotEmpty())
        setStatus (finishedError == "Cancelled" ? String ("Cancelled.") : finishedError);
    sendChangeMessage();
}

juce::StringArray GhostSplitProcessor::allLaneFiles() const
{
    juce::StringArray a;
    if (auto s = lanes())
        for (int l = 0; l < kLanes; ++l)
        {
            if (l == LDrums && s->drumsSplit) continue; // the drum parts already make up the drums
            if (s->files[(size_t) l].existsAsFile()) a.add (s->files[(size_t) l].getFullPathName());
        }
    return a;
}

bool GhostSplitProcessor::exportTo (const juce::File& folder) const
{
    auto s = lanes();
    if (s == nullptr) return false;
    bool ok = true;
    for (int l = 0; l < kLanes; ++l)
        if (s->files[(size_t) l].existsAsFile()) ok &= s->files[(size_t) l].copyFileTo (folder.getChildFile (s->files[(size_t) l].getFileName()));
    return ok;
}

std::shared_ptr<LaneSet> GhostSplitProcessor::loadFromFiles (const juce::File& folder, const juce::String& title, const std::array<bool, kLanes>& which) const
{
    auto set = std::make_shared<LaneSet>();
    set->folder = folder; set->title = title;
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    for (int l = 0; l < kLanes; ++l)
    {
        if (! which[(size_t) l]) continue;
        const auto f = folder.getChildFile (title + " - " + laneFileName (l) + ".wav");
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
        if (r == nullptr) continue;
        auto b = std::make_shared<Buf> (2, (int) r->lengthInSamples);
        r->read (b.get(), 0, (int) r->lengthInSamples, 0, true, true);
        set->audio[(size_t) l] = b; set->files[(size_t) l] = f;
        set->length = std::max (set->length, b->getNumSamples());
    }
    set->drumsSplit = set->has (LKick);
    makePeaks (*set);
    return set;
}

// ================================================================== transport + audio
void GhostSplitProcessor::seek (double fraction)
{
    if (auto s = lanes()) playPos.store (juce::jlimit (0.0, 1.0, fraction) * s->length);
}

double GhostSplitProcessor::positionFraction() const
{
    auto s = lanes();
    return s == nullptr || s->length == 0 ? 0.0 : juce::jlimit (0.0, 1.0, playPos.load() / s->length);
}

bool GhostSplitProcessor::laneAudible (int l) const
{
    bool anySolo = false;
    for (int i = 0; i < kLanes; ++i) anySolo |= pSolo[(size_t) i]->load() > 0.5f;
    if (anySolo) return pSolo[(size_t) l]->load() > 0.5f;
    return pMute[(size_t) l]->load() < 0.5f;
}

void GhostSplitProcessor::prepareToPlay (double sr, int)
{
    sampleRate = sr;
    for (int i = 0; i < kLanes; ++i) { smoothGain[(size_t) i] = 0; smoothPanL[(size_t) i] = smoothPanR[(size_t) i] = 0.7071f; }
}

void GhostSplitProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    midi.clear();
    const int n = buffer.getNumSamples();
    for (int c = 0; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);

    std::shared_ptr<const LaneSet> set;
    {
        const juce::SpinLock::ScopedTryLockType tl (laneLock);
        if (tl.isLocked()) set = current;
    }
    if (set == nullptr || set->length == 0) { for (auto& m : meters) m.store (0); return; }

    // where are we? following FL's transport, or our own preview
    double pos = playPos.load();
    bool playing = previewing.load(), hostDriven = false;
    if (pFollow->load() > 0.5f)
        if (auto* ph = getPlayHead())
            if (auto info = ph->getPosition())
                if (info->getIsPlaying())
                {
                    const double bpm = info->getBpm().orFallback (120.0);
                    const double ppq = info->getPpqPosition().orFallback (0.0) - (pStartBar->load() - 1.0) * 4.0;
                    pos = ppq * 60.0 / bpm * kModelRate;
                    playing = hostDriven = true;
                }
    const double step = kModelRate / sampleRate;
    if (! playing) { for (auto& m : meters) m.store (m.load() * 0.8f); return; }

    auto main = getBusBuffer (buffer, false, 0);
    bool anySolo = false;
    for (int i = 0; i < kLanes; ++i) anySolo |= pSolo[(size_t) i]->load() > 0.5f;
    const float master = pMaster->load() <= -59.9f ? 0.0f : juce::Decibels::decibelsToGain (pMaster->load());

    for (int l = 0; l < kLanes; ++l)
    {
        if (! set->has (l)) { meters[(size_t) l].store (0); continue; }
        if (l == LDrums && set->drumsSplit && ! (pSolo[(size_t) l]->load() > 0.5f)) { meters[(size_t) l].store (0); continue; } // parts play instead
        const bool audible = anySolo ? pSolo[(size_t) l]->load() > 0.5f : pMute[(size_t) l]->load() < 0.5f;
        const float vol = pVol[(size_t) l]->load();
        const float target = audible ? (vol <= -59.9f ? 0.0f : juce::Decibels::decibelsToGain (vol)) * master : 0.0f;
        const float pan = pPan[(size_t) l]->load();
        const float tL = std::cos ((pan + 1) * juce::MathConstants<float>::pi * 0.25f), tR = std::sin ((pan + 1) * juce::MathConstants<float>::pi * 0.25f);
        const auto& src = *set->audio[(size_t) l];
        const int len = src.getNumSamples();
        const float* sl = src.getReadPointer (0);
        const float* sr = src.getReadPointer (src.getNumChannels() > 1 ? 1 : 0);
        auto aux = l + 1 < getBusCount (false) ? getBusBuffer (buffer, false, l + 1) : juce::AudioBuffer<float>();
        const bool toAux = getBus (false, l + 1) != nullptr && getBus (false, l + 1)->isEnabled() && aux.getNumChannels() >= 2;
        float g = smoothGain[(size_t) l], gl = smoothPanL[(size_t) l], gr = smoothPanR[(size_t) l], peak = 0;
        for (int i = 0; i < n; ++i)
        {
            g += (target - g) * 0.002f; gl += (tL - gl) * 0.002f; gr += (tR - gr) * 0.002f;
            const double ps = pos + i * step;
            if (ps < 0 || ps >= len - 1) continue;
            const int i0 = (int) ps; const float fr = (float) (ps - i0);
            const float L = (sl[i0] + (sl[i0 + 1] - sl[i0]) * fr) * g * gl * 1.4142f;
            const float R = (sr[i0] + (sr[i0 + 1] - sr[i0]) * fr) * g * gr * 1.4142f;
            if (toAux) { aux.addSample (0, i, L); aux.addSample (1, i, R); }
            else { main.addSample (0, i, L); main.addSample (1, i, R); }
            peak = std::max (peak, std::max (std::abs (L), std::abs (R)));
        }
        smoothGain[(size_t) l] = g; smoothPanL[(size_t) l] = gl; smoothPanR[(size_t) l] = gr;
        meters[(size_t) l].store (std::max (peak, meters[(size_t) l].load() * 0.85f));
    }
    const double newPos = pos + n * step;
    if (! hostDriven && newPos >= set->length) { playPos.store (0); previewing.store (false); }
    else playPos.store (juce::jlimit (0.0, (double) set->length, newPos));
}

// ================================================================== state
void GhostSplitProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    juce::ValueTree extra ("GhostSplitData");
    extra.setProperty ("source", sourceFile.getFullPathName(), nullptr);
    if (auto s = lanes())
    {
        extra.setProperty ("folder", s->folder.getFullPathName(), nullptr);
        extra.setProperty ("title", s->title, nullptr);
        extra.setProperty ("bpm", s->bpm, nullptr);
        extra.setProperty ("key", s->keyRoot, nullptr);
        extra.setProperty ("minor", s->minor, nullptr);
        String which; for (int l = 0; l < kLanes; ++l) which << (s->has (l) ? "1" : "0");
        extra.setProperty ("lanes", which, nullptr);
    }
    state.appendChild (extra, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void GhostSplitProcessor::setStateInformation (const void* data, int size)
{
    auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr) return;
    auto state = juce::ValueTree::fromXml (*xml);
    auto extra = state.getChildWithName ("GhostSplitData");
    if (extra.isValid()) state.removeChild (extra, nullptr);
    apvts.replaceState (state);
    if (! extra.isValid()) return;
    const juce::File src (extra.getProperty ("source").toString());
    if (src.existsAsFile()) loadSource (src);
    const juce::File folder (extra.getProperty ("folder").toString());
    const String which = extra.getProperty ("lanes").toString();
    if (folder.isDirectory() && which.length() == kLanes)
    {
        std::array<bool, kLanes> w {};
        for (int l = 0; l < kLanes; ++l) w[(size_t) l] = which[l] == '1';
        auto set = loadFromFiles (folder, extra.getProperty ("title").toString(), w);
        set->bpm = extra.getProperty ("bpm"); set->keyRoot = extra.getProperty ("key"); set->minor = extra.getProperty ("minor");
        int found = 0; for (int l = 0; l < kLanes; ++l) found += set->has (l) ? 1 : 0;
        if (found > 0) { publish (set); setStatus ("Loaded the stems from " + folder.getFileName() + "."); }
        else setStatus ("The stems for this project were moved or deleted. Split again.");
    }
    sendChangeMessage();
}

juce::AudioProcessorEditor* GhostSplitProcessor::createEditor() { return new GhostSplitEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GhostSplitProcessor(); }
