#include "PluginProcessor.h"
#include "PluginEditor.h"

using gch::Buf;

// =================================================================================================== renderer
/** Background thread: stretch / repitch the sample so the UI and audio never wait on it. */
class GhostChopProcessor::Renderer : public juce::Thread
{
public:
    Renderer() : juce::Thread ("GhostChop render") { startThread (juce::Thread::Priority::normal); }
    ~Renderer() override { cancel = true; signalThreadShouldExit(); notify(); stopThread (5000); }

    void request (const RenderRequest& r)
    {
        { const juce::ScopedLock sl (lock); req = r; hasReq = true; }
        cancel = true;
        notify();
    }
    bool takeResult (std::shared_ptr<const Buf>& out, double& regionLen)
    {
        const juce::ScopedLock sl (lock);
        if (! hasResult) return false;
        out = result; regionLen = resultRegion; hasResult = false;
        return true;
    }
    bool busy() const { return working.load() || hasReq; }

    static Buf render (const RenderRequest& r, const std::atomic<bool>* cancel, double& regionLen)
    {
        const Buf& src = *r.src;
        const int len = src.getNumSamples();
        const int s0 = juce::jlimit (0, len - 1, (int) (r.trimS * len));
        const int s1 = juce::jlimit (s0 + 256, len, (int) (r.trimE * len));
        Buf region (src.getNumChannels(), s1 - s0);
        for (int c = 0; c < src.getNumChannels(); ++c) region.copyFrom (c, 0, src, c, s0, s1 - s0);
        if (r.reverse) region.reverse (0, region.getNumSamples());
        regionLen = region.getNumSamples();
        const double srRatio = r.srcSR / r.hostSR;
        if (r.mode == 2) // repitch: speed and pitch move together like a turntable
        {
            const double rate = (r.match ? r.hostBpm / r.sampleBpm : std::pow (2.0, r.semis / 12.0)) * r.speed;
            return std::abs (rate * srRatio - 1.0) < 1e-6 ? region : gch::resample (region, rate * srRatio);
        }
        const double alpha = (r.match ? r.sampleBpm / r.hostBpm : 1.0) / r.speed;
        const double pr = std::pow (2.0, r.semis / 12.0);
        Buf stretched = std::abs (alpha * pr - 1.0) < 1e-5 ? region
                      : (r.mode == 0 ? gch::wsola (region, alpha * pr, r.srcSR, cancel) : gch::phaseVocoder (region, alpha * pr, r.srcSR, cancel));
        return std::abs (pr * srRatio - 1.0) < 1e-6 ? stretched : gch::resample (stretched, pr * srRatio);
    }

private:
    void run() override
    {
        while (! threadShouldExit())
        {
            RenderRequest r; bool go = false;
            { const juce::ScopedLock sl (lock); if (hasReq) { r = req; hasReq = false; go = true; cancel = false; } }
            if (! go) { wait (200); continue; }
            working = true;
            double regionLen = 1;
            auto out = std::make_shared<Buf> (render (r, &cancel, regionLen));
            working = false;
            if (cancel.load()) continue; // a newer request arrived
            const juce::ScopedLock sl (lock);
            result = out; resultRegion = regionLen; hasResult = true;
        }
    }
    juce::CriticalSection lock;
    RenderRequest req; bool hasReq = false;
    std::shared_ptr<const Buf> result; double resultRegion = 1; bool hasResult = false;
    std::atomic<bool> cancel { false }, working { false };
};

// =================================================================================================== setup
GhostChopProcessor::GhostChopProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "GhostChop", gch::createLayout())
{
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm))
            params[rp->getParameterID().toStdString()] = apvts.getRawParameterValue (rp->getParameterID());
    renderer = std::make_unique<Renderer>();
    offs.reserve (256); pendingPattern.reserve (1024); audioPattern.reserve (1024); aev.reserve (1024);
    for (auto& h : heads) h = 0;
    status = "Drop a sample here (WAV, MP3, AIFF, FLAC) or click LOAD SAMPLE";
    startTimerHz (15);
}

GhostChopProcessor::~GhostChopProcessor() { stopTimer(); renderer.reset(); }

void GhostChopProcessor::setParam (const juce::String& id, float v)
{
    if (auto* rp = apvts.getParameter (id)) rp->setValueNotifyingHost (rp->convertTo0to1 (v));
}

// =================================================================================================== loading
bool GhostChopProcessor::loadFile (const juce::File& f, juce::String& error)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (f));
    if (r == nullptr) { error = "Can't read " + f.getFileName() + " (use WAV, MP3, AIFF, FLAC or OGG)."; return false; }
    const auto maxLen = (juce::int64) (r->sampleRate * 600); // 10 minutes
    const int len = (int) std::min (r->lengthInSamples, maxLen);
    if (len < 512) { error = "That file is too short."; return false; }
    Buf b (2, len);
    r->read (&b, 0, len, 0, true, true);
    if (r->numChannels == 1) b.copyFrom (1, 0, b, 0, 0, len);
    samplePath = f.getFullPathName();
    return loadBuffer (b, r->sampleRate, f.getFileNameWithoutExtension(), true);
}

bool GhostChopProcessor::loadBuffer (const Buf& in, double fileSR, const juce::String& name, bool analyse)
{
    auto b = std::make_shared<Buf> (in);
    const float pk = b->getMagnitude (0, b->getNumSamples());
    if (pk > 1e-6f) b->applyGain (0.89f / pk); // normalise to -1 dB
    source = b; sourceSR = fileSR; sampleName = name;
    if (analyse)
    {
        // analyse up to 90 s
        Buf part (2, std::min (b->getNumSamples(), (int) (fileSR * 90)));
        for (int c = 0; c < 2; ++c) part.copyFrom (c, 0, *b, c, 0, part.getNumSamples());
        const auto t = gch::detectTempo (part, fileSR);
        detectedBpm = t.bpm; sampleBpm = t.bpm;
        key = gch::detectKey (part, fileSR);
        manual.clear();
        for (auto& s : slices) s = gch::SliceSet();
        selected = 0;
        setParam ("trim_start", 0); setParam ("trim_end", 1); setParam ("pitch", 0); setParam ("fine", 0);
    }
    status = "Loaded " + name + "  |  " + juce::String (sampleBpm, 1) + " BPM  |  " + sampleKeyName();
    lastRenderSig = {};
    requestRender();
    sendChangeMessage();
    return true;
}

void GhostChopProcessor::setSampleBpm (double bpm)
{
    sampleBpm = juce::jlimit (30.0, 300.0, bpm);
    lastRenderSig = {};
    sendChangeMessage();
}

// =================================================================================================== keys
juce::String GhostChopProcessor::sampleKeyName() const { return source ? keyLabel (key.tonic, key.minor) : juce::String ("-"); }

bool GhostChopProcessor::targetKeyKnown() const { return targetKey >= 0 || (link.valid && link.key >= 0); }

juce::String GhostChopProcessor::targetKeyName() const
{
    if (targetKey >= 0) return keyLabel (targetKey % 12, targetKey >= 12);
    if (link.valid)
    {
        const bool minor = link.scale == 1 || link.scale == 2 || link.scale == 3 || link.scale == 6;
        return keyLabel (link.key, minor) + " (GhostChords)";
    }
    return "Waiting for GhostChords";
}

int GhostChopProcessor::keyShiftFor() const
{
    int tTonic, sMaj;
    bool tMinor;
    if (targetKey >= 0) { tTonic = targetKey % 12; tMinor = targetKey >= 12; }
    else if (link.valid) { tTonic = link.key; tMinor = link.scale == 1 || link.scale == 2 || link.scale == 3 || link.scale == 6; }
    else return 0;
    // compare relative majors so A minor -> C major is "already in key"
    const int tMaj = tMinor ? (tTonic + 3) % 12 : tTonic;
    sMaj = key.minor ? (key.tonic + 3) % 12 : key.tonic;
    int d = ((tMaj - sMaj) % 12 + 12) % 12;
    if (d > 6) d -= 12;
    return d;
}

bool GhostChopProcessor::matchKey (juce::String& message)
{
    if (! source) { message = "Load a sample first."; return false; }
    if (! targetKeyKnown()) { message = "Pick a target key, or open GhostChords with 'Send to Ghost plugins' on."; return false; }
    const int d = keyShiftFor();
    setParam ("pitch", (float) d);
    setParam ("fine", 0);
    const bool repitchLocked = (int) p ("mode") == 2 && p ("match_bpm") > 0.5f;
    message = "Moved " + juce::String (d >= 0 ? "+" : "") + juce::String (d) + " semitones: " + sampleKeyName() + " -> " + targetKeyName();
    if (repitchLocked) message = "Repitch + Match BPM locks the pitch to the tempo. Switch MODE to Stretch to change key without changing speed.";
    return true;
}

juce::String GhostChopProcessor::resultingKeyName() const
{
    if (! source) return "-";
    double semis;
    if ((int) p ("mode") == 2)
    {
        const double rate = (p ("match_bpm") > 0.5f ? hostBpm() / sampleBpm : std::pow (2.0, (p ("pitch") + p ("fine") / 100.0) / 12.0)) * gch::speedValue ((int) p ("speed"));
        semis = 12.0 * std::log2 (rate);
    }
    else semis = p ("pitch") + p ("fine") / 100.0;
    const int s = (int) std::lround (semis);
    juce::String extra = std::abs (semis - s) > 0.15 ? juce::String (" (") + (semis - s > 0 ? "+" : "") + juce::String ((int) std::lround ((semis - s) * 100)) + " ct)" : juce::String();
    return keyLabel (key.tonic + s, key.minor) + extra;
}

// =================================================================================================== rendering + slicing
GhostChopProcessor::RenderRequest GhostChopProcessor::makeRequest() const
{
    RenderRequest r;
    r.src = source; r.srcSR = sourceSR; r.hostSR = sr;
    r.trimS = p ("trim_start"); r.trimE = std::max (p ("trim_start") + 0.01f, p ("trim_end"));
    r.reverse = p ("reverse_all") > 0.5f;
    r.mode = (int) p ("mode");
    r.sampleBpm = sampleBpm; r.hostBpm = hostBpm(); r.match = p ("match_bpm") > 0.5f;
    r.speed = gch::speedValue ((int) p ("speed"));
    r.semis = p ("pitch") + p ("fine") / 100.0;
    return r;
}

juce::String GhostChopProcessor::renderSignature() const
{
    if (! source) return {};
    const auto r = makeRequest();
    return juce::String (r.trimS, 4) + "|" + juce::String (r.trimE, 4) + "|" + juce::String ((int) r.reverse) + "|" + juce::String (r.mode) + "|" + juce::String (r.sampleBpm, 3)
         + "|" + (r.match ? juce::String (r.hostBpm, 2) : juce::String ("-")) + "|" + juce::String (r.speed) + "|" + juce::String (r.semis, 3) + "|" + juce::String (sr) + "|" + juce::String ((juce::pointer_sized_int) source.get());
}

void GhostChopProcessor::requestRender()
{
    if (! source) return;
    lastRenderSig = renderSignature();
    renderer->request (makeRequest());
    rendering = true;
}

void GhostChopProcessor::waitForRender (int timeoutMs)
{
    const auto t0 = juce::Time::getMillisecondCounter();
    while (juce::Time::getMillisecondCounter() - t0 < (juce::uint32) timeoutMs)
    {
        service();
        if (! rendering.load() && prepared) return;
        juce::Thread::sleep (5);
    }
}

Buf GhostChopProcessor::regionBuffer() const
{
    double dummy;
    RenderRequest r = makeRequest();
    r.mode = 2; r.match = false; r.semis = 0; r.speed = 1; r.hostSR = r.srcSR; // region only
    return Renderer::render (r, nullptr, dummy);
}

void GhostChopProcessor::rebuildSlices()
{
    if (! prepared) return;
    const auto& a = *prepared;
    const int L = a.getNumSamples();
    const int mode = (int) p ("chop_mode");
    std::vector<int> b { 0 };
    auto pushU = [&] (double u) { const int s = (int) std::round (u * L); if (s > b.back() && s < L) b.push_back (s); };
    if (mode == 0) // grid, in the sample's own beats (scaled into the prepared audio)
    {
        const double ratio = (double) L / std::max (1.0, preparedRegionLen);
        const double beat = 60.0 / sampleBpm * sourceSR * ratio;
        const double step = gch::gridBeats ((int) p ("grid")) * beat;
        const double off = p ("offset") * step;
        if (off > 1) b.push_back ((int) off);
        for (double x = off + step; x < L - 1 && (int) b.size() < gch::kMaxSlices; x += step) b.push_back ((int) std::round (x));
    }
    else if (mode == 1) // transients, found on the original audio
    {
        const auto region = regionBuffer();
        const auto on = gch::detectOnsets (region, sourceSR, p ("sens"), p ("min_len") / 1000.0);
        for (int o : on) if (o > 0) pushU ((double) o / std::max (1, region.getNumSamples()));
    }
    else if (mode == 2)
    {
        const int n = (int) p ("slices");
        for (int i = 1; i < n; ++i) pushU ((double) i / n);
    }
    else
    {
        auto m = manual;
        std::sort (m.begin(), m.end());
        for (float u : m) pushU (u);
    }
    if ((int) b.size() > gch::kMaxSlices) b.resize (gch::kMaxSlices);
    // snap + minimum length
    if (p ("snap") > 0.5f) for (size_t i = 1; i < b.size(); ++i) b[i] = gch::snapToZero (a, b[i], (int) (sr * 0.004));
    const int minLen = (int) (p ("min_len") / 1000.0 * sr);
    std::vector<int> clean { 0 };
    for (size_t i = 1; i < b.size(); ++i) if (b[i] - clean.back() >= (mode == 3 ? 64 : minLen) && L - b[i] >= 64) clean.push_back (b[i]);
    clean.push_back (L);
    auto d = std::make_shared<gch::PlayData>();
    d->audio = prepared; d->sr = sr; d->bounds = clean; d->slices = slices;
    publish (d);
    rebuildPattern();
}

void GhostChopProcessor::publish (std::shared_ptr<gch::PlayData> d)
{
    { const juce::ScopedLock sl (dataLock); current = d; }
    const juce::SpinLock::ScopedLockType l (swapLock);
    pendingPlay = d;
    selected = juce::jlimit (0, std::max (0, d->numSlices() - 1), selected);
}

void GhostChopProcessor::editSlice (int i, const std::function<void (gch::SliceSet&)>& fn)
{
    if (! juce::isPositiveAndBelow (i, gch::kMaxSlices)) return;
    fn (slices[(size_t) i]);
    auto cur = playData();
    if (! cur) return;
    auto d = std::make_shared<gch::PlayData> (*cur);
    d->slices = slices;
    publish (d);
    sendChangeMessage();
}

void GhostChopProcessor::applyToAll (const gch::SliceSet& s)
{
    for (auto& x : slices) x = s;
    editSlice (0, [] (auto&) {});
}

void GhostChopProcessor::applySliceOp (int op)
{
    juce::Random r;
    for (int i = 0; i < gch::kMaxSlices; ++i)
    {
        auto& s = slices[(size_t) i];
        switch (op)
        {
            case gch::opReverseEveryOther: s.reverse = i % 2 == 1; break;
            case gch::opReverseAll: s.reverse = true; break;
            case gch::opRandomFlips: s.reverse = r.nextFloat() < 0.3f; s.pitch = r.nextFloat() < 0.2f ? (r.nextBool() ? 12.0f : -12.0f) : 0.0f; break;
            case gch::opBrakeLast: s.brakeMs = i % 4 == 3 ? 450.0f : 0.0f; break;
            case gch::opOctaveUpEveryFourth: s.pitch = i % 4 == 3 ? 12.0f : 0.0f; break;
            default: s = gch::SliceSet(); break;
        }
    }
    editSlice (0, [] (auto&) {});
}

void GhostChopProcessor::setManualMarkers (const std::vector<float>& m)
{
    manual = m;
    if ((int) p ("chop_mode") != 3) setParam ("chop_mode", 3);
    lastSliceSig = {};
    rebuildSlices();
    lastSliceSig = juce::String ((int) p ("chop_mode"));
    sendChangeMessage();
}

std::vector<double> GhostChopProcessor::sliceBeats() const
{
    std::vector<double> v;
    auto d = playData();
    if (! d) return v;
    const double spb = 60.0 / std::max (30.0, hostBpm()) * d->sr;
    for (int i = 0; i < d->numSlices(); ++i)
    {
        const auto& s = d->slices[(size_t) i];
        v.push_back ((d->bounds[(size_t) i + 1] - d->bounds[(size_t) i]) / spb / std::pow (2.0, (s.pitch + s.fine / 100.0) / 12.0));
    }
    return v;
}

void GhostChopProcessor::rebuildPattern()
{
    auto ev = gch::makePattern (patternStyle, sliceBeats(), patternBars, patternSeed, swing);
    { const juce::ScopedLock sl (dataLock); patternEvents = ev; patternTotal = patternBars * 4.0; }
    const juce::SpinLock::ScopedLockType l (swapLock);
    pendingPattern = ev; pendingTotal = patternBars * 4.0; patternDirty = true;
}

void GhostChopProcessor::service()
{
    // GhostChords link (target key)
    ghostlink::State st;
    if (ghostlink::readIfNew (st, linkStamp)) { link = st; sendChangeMessage(); }

    // free play data the audio thread has finished with
    { const juce::SpinLock::ScopedLockType l (swapLock); retired.clear(); }

    if (source)
    {
        const auto sig = renderSignature();
        if (sig != lastRenderSig) requestRender();
        std::shared_ptr<const Buf> out; double regionLen;
        if (renderer->takeResult (out, regionLen))
        {
            prepared = out; preparedRegionLen = regionLen;
            lastSliceSig = {};
        }
        rendering = renderer->busy();
        const auto sliceSig = juce::String ((int) p ("chop_mode")) + "|" + juce::String ((int) p ("grid")) + "|" + juce::String (p ("sens"), 3) + "|" + juce::String ((int) p ("slices"))
                            + "|" + juce::String (p ("offset"), 3) + "|" + juce::String ((int) p ("snap")) + "|" + juce::String (p ("min_len"), 1) + "|" + juce::String (sampleBpm, 3);
        if (prepared && sliceSig != lastSliceSig) { lastSliceSig = sliceSig; rebuildSlices(); sendChangeMessage(); }
    }
}

// =================================================================================================== presets
void GhostChopProcessor::loadPreset (int i)
{
    const auto& all = gch::chopPresets();
    if (! juce::isPositiveAndBelow (i, (int) all.size())) return;
    static const juce::StringArray keep { "pitch", "fine", "trim_start", "trim_end", "root", "tape_stop", "spin_back", "stutter" };
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (! keep.contains (rp->getParameterID())) rp->setValueNotifyingHost (rp->getDefaultValue());
    const auto& pr = all[(size_t) i];
    for (auto& v : pr.values) setParam (v.first, v.second);
    setParam ("out_gain", gch::presetGain (pr.name));
    presetIndex = i;
    for (auto& s : slices) s = gch::SliceSet();
    applySliceOp (pr.op);
    patternStyle = pr.pattern;
    rebuildPattern();
    sendChangeMessage();
}

// =================================================================================================== pads + audio
void GhostChopProcessor::trigger (int slice, bool on, float vel)
{
    const auto w = trigFifo.write (1);
    const Trig t { slice, on, vel };
    if (w.blockSize1 > 0) trigBuf[(size_t) w.startIndex1] = t;
    else if (w.blockSize2 > 0) trigBuf[(size_t) w.startIndex2] = t;
}

int GhostChopProcessor::playheads (float* out, int max) const
{
    const int n = std::min (max, numHeads.load());
    for (int i = 0; i < n; ++i) out[i] = heads[(size_t) i].load();
    return n;
}

gch::PerfSettings GhostChopProcessor::readPerf() const
{
    gch::PerfSettings s;
    s.mono = (int) p ("poly") == 0;
    s.gate = (int) p ("trigger") == 1;
    s.velSens = p ("vel");
    s.tapeStop = p ("tape_stop") > 0.5f;
    s.spinBack = p ("spin_back") > 0.5f;
    s.stutter = p ("stutter") > 0.5f;
    s.stutterBeats = gch::stutterBeats ((int) p ("stutter_rate"));
    s.brakeTime = p ("brake_time"); s.spinupTime = p ("spinup_time");
    s.scratch = scratching.load(); s.scratchSpeed = scratchSpeed.load();
    s.bpm = bpmNow.load();
    return s;
}

gch::FxSettings GhostChopProcessor::readFx() const
{
    gch::FxSettings f;
    f.fltType = (int) p ("flt_type"); f.cutoff = p ("flt_cutoff"); f.res = p ("flt_res");
    f.bits = p ("lofi_bits"); f.down = p ("lofi_down"); f.lofiMix = p ("lofi_mix");
    f.tape = p ("tape"); f.crackle = p ("crackle"); f.wow = p ("wow"); f.hiss = p ("hiss");
    f.delayMix = p ("delay_mix"); f.delayFb = p ("delay_fb"); f.delayBeats = gch::divBeats ((int) p ("delay_div")); f.ping = p ("delay_ping") > 0.5f;
    f.revMix = p ("rev_mix"); f.revSize = p ("rev_size"); f.revDamp = p ("rev_damp");
    f.width = p ("width"); f.eqLow = p ("eq_low"); f.eqHigh = p ("eq_high"); f.gainDb = p ("out_gain");
    return f;
}

void GhostChopProcessor::prepareToPlay (double sampleRate, int block)
{
    const bool changed = std::abs (sampleRate - sr) > 1;
    sr = sampleRate;
    engine.prepare (sampleRate, block);
    offs.clear();
    if (changed && source) lastRenderSig = {}; // re-render at the new rate
}

bool GhostChopProcessor::isBusesLayoutSupported (const BusesLayout& l) const { return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo(); }

void GhostChopProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    const int n = buffer.getNumSamples();
    buffer.clear();
    {
        const juce::SpinLock::ScopedTryLockType l (swapLock);
        if (l.isLocked())
        {
            if (pendingPlay) { if (audioPlay) retired.push_back (audioPlay); audioPlay = pendingPlay; pendingPlay.reset(); }
            if (patternDirty) { audioPattern.assign (pendingPattern.begin(), pendingPattern.end()); audioTotal = pendingTotal; patternDirty = false; }
        }
    }
    double bpm = 120, ppq = 0; bool hostPlay = false;
    if (auto* ph = getPlayHead())
        if (auto pos2 = ph->getPosition())
        {
            if (auto b = pos2->getBpm()) bpm = *b;
            if (auto q = pos2->getPpqPosition()) ppq = *q;
            hostPlay = pos2->getIsPlaying();
        }
    bpmNow = bpm;
    engine.perf = readPerf();
    engine.fxs = readFx();
    auto* L = buffer.getWritePointer (0);
    auto* R = buffer.getWritePointer (1);
    if (! audioPlay) { midi.clear(); return; }
    const auto& d = *audioPlay;
    const int root = (int) p ("root");

    // gather events: host MIDI, pad clicks, pattern preview
    using E = AE;
    auto& ev = aev;
    ev.clear();
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn()) ev.push_back ({ meta.samplePosition, m.getNoteNumber() - root, true, m.getFloatVelocity() });
        else if (m.isNoteOff()) ev.push_back ({ meta.samplePosition, m.getNoteNumber() - root, false, 0 });
        else if (m.isAllNotesOff() || m.isAllSoundOff()) engine.allOff();
    }
    midi.clear();
    const int ready = trigFifo.getNumReady();
    if (ready > 0)
    {
        const auto r = trigFifo.read (ready);
        for (int i = 0; i < r.blockSize1; ++i) { const auto& t = trigBuf[(size_t) (r.startIndex1 + i)]; ev.push_back ({ 0, t.slice, t.on, t.vel }); }
        for (int i = 0; i < r.blockSize2; ++i) { const auto& t = trigBuf[(size_t) (r.startIndex2 + i)]; ev.push_back ({ 0, t.slice, t.on, t.vel }); }
    }
    const bool followNow = followHost && hostPlay && wrapperType != wrapperType_Standalone;
    const bool run = (playing.load() || followNow) && ! audioPattern.empty() && audioTotal > 0;
    if (stopAll.exchange (false) || (wasHostPlaying && ! hostPlay && ! playing.load())) { engine.allOff(); offs.clear(); }
    wasHostPlaying = hostPlay;
    if (run)
    {
        const double blockBeats = n / sr * bpm / 60.0, spb = n / blockBeats;
        if (followNow) { const double want = std::fmod (std::max (0.0, ppq), audioTotal); if (std::abs (want - pos) > 0.05 && std::abs (want - pos) < audioTotal - 0.05) offs.clear(); pos = want; }
        pos = std::fmod (pos, audioTotal);
        double segStart = pos, remaining = blockBeats; int base = 0;
        while (remaining > 1e-9)
        {
            const double segEnd = std::min (audioTotal, segStart + remaining), segLen = segEnd - segStart;
            auto at = [&] (double b) { return juce::jlimit (0, n - 1, base + (int) ((b - segStart) * spb)); };
            for (auto it = offs.begin(); it != offs.end();) if (it->at < segEnd) { ev.push_back ({ at (std::max (it->at, segStart)), it->slice, false, 0 }); it = offs.erase (it); } else ++it;
            for (auto& e : audioPattern)
                if (e.start >= segStart - 1e-9 && e.start < segEnd - 1e-9) { ev.push_back ({ at (e.start), e.slice, true, e.vel / 127.0f }); offs.push_back ({ e.start + e.len, e.slice }); }
            base += (int) std::round (segLen * spb); remaining -= segLen;
            if (segEnd >= audioTotal - 1e-9) { for (auto& o : offs) ev.push_back ({ juce::jlimit (0, n - 1, base - 1), o.slice, false, 0 }); offs.clear(); segStart = 0; }
            else segStart = segEnd;
        }
        pos = std::fmod (pos + blockBeats, audioTotal);
        playhead = pos;
    }
    else { playhead = -1; if (! playing.load()) pos = 0; }

    std::stable_sort (ev.begin(), ev.end(), [] (const E& a, const E& b) { return a.at < b.at; });
    int cur = 0;
    // render in pieces between events (the FX run per piece; they keep their state)
    auto renderTo = [&] (int to) { if (to > cur) { engine.render (L + cur, R + cur, to - cur, d); cur = to; } };
    for (auto& e : ev)
    {
        renderTo (e.at);
        if (e.on) { engine.noteOn (d, e.slice, e.vel); lastSlice = e.slice; }
        else engine.noteOff (e.slice);
    }
    renderTo (n);
    speedNow = engine.globalSpeed();
    float hp[4];
    const int nh = engine.playheads (d, hp, 4);
    for (int i = 0; i < nh; ++i) heads[(size_t) i] = hp[i];
    numHeads = nh;
}

// =================================================================================================== export
juce::File GhostChopProcessor::tempFile (const juce::String& name) const
{
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("GhostChop");
    dir.createDirectory();
    return dir.getChildFile (juce::File::createLegalFileName (name));
}

static bool writeWav (const juce::File& f, const Buf& b, double sr)
{
    f.deleteFile();
    std::unique_ptr<juce::OutputStream> os (f.createOutputStream().release());
    if (os == nullptr) return false;
    juce::WavAudioFormat wav;
    auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (sr).withNumChannels (b.getNumChannels()).withBitsPerSample (24));
    return w != nullptr && w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

Buf GhostChopProcessor::renderOffline (const std::vector<gch::PEvent>& ev, double lengthBeats, double tailSec)
{
    auto d = playData();
    const double bpm = std::max (30.0, hostBpm());
    const int total = (int) ((lengthBeats * 60.0 / bpm + tailSec) * sr);
    Buf out (2, std::max (1, total));
    out.clear();
    if (! d) return out;
    gch::ChopEngine e;
    e.prepare (sr, 512);
    e.perf = readPerf(); e.perf.tapeStop = e.perf.spinBack = e.perf.stutter = e.perf.scratch = false;
    e.fxs = readFx();
    struct X { int at; int slice; bool on; float vel; };
    std::vector<X> xs;
    for (auto& p2 : ev)
    {
        xs.push_back ({ (int) (p2.start * 60.0 / bpm * sr), p2.slice, true, p2.vel / 127.0f });
        xs.push_back ({ (int) ((p2.start + p2.len) * 60.0 / bpm * sr), p2.slice, false, 0 });
    }
    std::stable_sort (xs.begin(), xs.end(), [] (const X& a, const X& b) { return a.at < b.at; });
    int cur = 0;
    auto* L = out.getWritePointer (0); auto* R = out.getWritePointer (1);
    auto renderTo = [&] (int to) { to = std::min (to, total); while (cur < to) { const int n = std::min (512, to - cur); e.render (L + cur, R + cur, n, *d); cur += n; } };
    for (auto& x : xs) { renderTo (x.at); if (x.on) e.noteOn (*d, x.slice, x.vel); else e.noteOff (x.slice); }
    renderTo (total);
    return out;
}

juce::File GhostChopProcessor::exportSliceWav (int slice)
{
    auto d = playData();
    if (! d || ! juce::isPositiveAndBelow (slice, d->numSlices())) return {};
    const auto& s = d->slices[(size_t) slice];
    const double beats = (d->bounds[(size_t) slice + 1] - d->bounds[(size_t) slice]) / d->sr / std::pow (2.0, (s.pitch + s.fine / 100) / 12.0) * hostBpm() / 60.0;
    const bool tails = p ("rev_mix") > 0.01f || p ("delay_mix") > 0.01f;
    const auto buf = renderOffline ({ { slice, 0.0, beats + (s.brakeMs > 0 ? 2.0 : 0.0), 110 } }, beats + (s.brakeMs > 0 ? s.brakeMs / 1000.0 * hostBpm() / 60.0 : 0.0), tails ? 1.5 : 0.02);
    auto f = tempFile (sampleName + " chop " + juce::String (slice + 1) + ".wav");
    writeWav (f, buf, sr);
    return f;
}

juce::File GhostChopProcessor::exportPatternWav()
{
    const bool tails = p ("rev_mix") > 0.01f || p ("delay_mix") > 0.01f;
    const auto buf = renderOffline (pattern(), patternBars * 4.0, tails ? 1.5 : 0.0);
    auto f = tempFile (sampleName + " flip (" + gch::patternNames()[patternStyle] + ").wav");
    writeWav (f, buf, sr);
    return f;
}

juce::File GhostChopProcessor::exportFullWav()
{
    auto d = playData();
    if (! d) return {};
    std::vector<gch::PEvent> ev;
    const double spb = 60.0 / std::max (30.0, hostBpm()) * d->sr;
    for (int i = 0; i < d->numSlices(); ++i)
        ev.push_back ({ i, d->bounds[(size_t) i] / spb, (d->bounds[(size_t) i + 1] - d->bounds[(size_t) i]) / spb, 110 });
    const double beats = d->audio->getNumSamples() / spb;
    const bool tails = p ("rev_mix") > 0.01f || p ("delay_mix") > 0.01f;
    const auto buf = renderOffline (ev, beats, tails ? 1.5 : 0.0);
    auto f = tempFile (sampleName + " (" + juce::String (hostBpm(), 0) + " BPM, " + resultingKeyName() + ").wav");
    writeWav (f, buf, sr);
    return f;
}

juce::File GhostChopProcessor::exportPatternMidi()
{
    auto f = tempFile (sampleName + " flip (" + gch::patternNames()[patternStyle] + ").mid");
    f.deleteFile();
    juce::FileOutputStream os (f);
    if (os.openedOk()) gch::patternMidi (pattern(), (int) p ("root"), hostBpm(), patternBars * 4.0, sampleName + " flip").writeTo (os, 1);
    return f;
}

int GhostChopProcessor::saveAllSlices (const juce::File& folder)
{
    int n = 0;
    for (int i = 0; i < numSlices(); ++i)
    {
        auto f = exportSliceWav (i);
        if (f.existsAsFile() && f.copyFileTo (folder.getChildFile (f.getFileName()))) ++n;
    }
    return n;
}

// =================================================================================================== state
void GhostChopProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto x = apvts.copyState().createXml();
    auto* m = x->createNewChildElement ("GhostChopModel");
    m->setAttribute ("name", sampleName); m->setAttribute ("path", samplePath);
    m->setAttribute ("sampleBpm", sampleBpm); m->setAttribute ("detectedBpm", detectedBpm);
    m->setAttribute ("keyTonic", key.tonic); m->setAttribute ("keyMinor", key.minor); m->setAttribute ("keyConf", key.confidence);
    m->setAttribute ("targetKey", targetKey); m->setAttribute ("selected", selected); m->setAttribute ("preset", presetIndex);
    m->setAttribute ("pStyle", patternStyle); m->setAttribute ("pBars", patternBars); m->setAttribute ("pSeed", (int) patternSeed); m->setAttribute ("swing", swing);
    m->setAttribute ("follow", followHost);
    juce::StringArray man; for (float u : manual) man.add (juce::String (u, 6));
    m->setAttribute ("manual", man.joinIntoString (","));
    for (int i = 0; i < gch::kMaxSlices; ++i)
    {
        const auto& s = slices[(size_t) i];
        if (s == gch::SliceSet()) continue;
        auto* e = m->createNewChildElement ("Slice");
        e->setAttribute ("i", i);
        e->setAttribute ("v", juce::String (s.pitch) + "," + juce::String (s.fine) + "," + juce::String (s.gainDb) + "," + juce::String (s.pan) + "," + juce::String (s.attackMs) + ","
                              + juce::String (s.releaseMs) + "," + juce::String (s.brakeMs) + "," + juce::String (s.spinMs) + "," + juce::String (s.tone) + ","
                              + juce::String ((int) s.reverse) + "," + juce::String ((int) s.loop) + "," + juce::String ((int) s.mute));
    }
    // embed the sample (FLAC) so the project still opens if the file moves; up to 4 minutes
    if (source && source->getNumSamples() < sourceSR * 240)
    {
        juce::MemoryOutputStream* mo = new juce::MemoryOutputStream();
        std::unique_ptr<juce::OutputStream> os (mo);
        juce::FlacAudioFormat flac;
        if (auto w = flac.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (sourceSR).withNumChannels (2).withBitsPerSample (16)))
        {
            w->writeFromAudioSampleBuffer (*source, 0, source->getNumSamples());
            w->flush();
            m->setAttribute ("sr", sourceSR);
            m->setAttribute ("audio", mo->getMemoryBlock().toBase64Encoding());
            w.reset();
        }
    }
    copyXmlToBinary (*x, dest);
}

void GhostChopProcessor::setStateInformation (const void* data, int size)
{
    auto x = getXmlFromBinary (data, size);
    if (x == nullptr) return;
    auto model = std::unique_ptr<juce::XmlElement> (nullptr);
    if (auto* m = x->getChildByName ("GhostChopModel")) model = std::make_unique<juce::XmlElement> (*m);
    x->deleteAllChildElementsWithTagName ("GhostChopModel");
    if (x->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*x));
    if (! model) return;
    auto& m = *model;
    targetKey = m.getIntAttribute ("targetKey", -1);
    selected = m.getIntAttribute ("selected", 0);
    presetIndex = m.getIntAttribute ("preset", 0);
    patternStyle = m.getIntAttribute ("pStyle", 1); patternBars = m.getIntAttribute ("pBars", 2);
    patternSeed = (juce::uint32) m.getIntAttribute ("pSeed", 1); swing = (float) m.getDoubleAttribute ("swing", 0);
    followHost = m.getBoolAttribute ("follow", true);
    manual.clear();
    for (auto& t : juce::StringArray::fromTokens (m.getStringAttribute ("manual"), ",", "")) if (t.isNotEmpty()) manual.push_back (t.getFloatValue());
    for (auto& s : slices) s = gch::SliceSet();
    for (auto* e : m.getChildWithTagNameIterator ("Slice"))
    {
        const int i = e->getIntAttribute ("i");
        auto v = juce::StringArray::fromTokens (e->getStringAttribute ("v"), ",", "");
        if (! juce::isPositiveAndBelow (i, gch::kMaxSlices) || v.size() < 12) continue;
        auto& s = slices[(size_t) i];
        s.pitch = v[0].getFloatValue(); s.fine = v[1].getFloatValue(); s.gainDb = v[2].getFloatValue(); s.pan = v[3].getFloatValue();
        s.attackMs = v[4].getFloatValue(); s.releaseMs = v[5].getFloatValue(); s.brakeMs = v[6].getFloatValue(); s.spinMs = v[7].getFloatValue();
        s.tone = v[8].getFloatValue(); s.reverse = v[9].getIntValue() != 0; s.loop = v[10].getIntValue() != 0; s.mute = v[11].getIntValue() != 0;
    }
    sampleBpm = m.getDoubleAttribute ("sampleBpm", 120); detectedBpm = m.getDoubleAttribute ("detectedBpm", sampleBpm);
    key.tonic = m.getIntAttribute ("keyTonic", 0); key.minor = m.getBoolAttribute ("keyMinor", false); key.confidence = (float) m.getDoubleAttribute ("keyConf", 0);
    // audio: embedded copy first, then the original file
    bool loaded = false;
    const auto name = m.getStringAttribute ("name");
    samplePath = m.getStringAttribute ("path");
    if (m.hasAttribute ("audio"))
    {
        juce::MemoryBlock mb;
        mb.fromBase64Encoding (m.getStringAttribute ("audio"));
        juce::FlacAudioFormat flac;
        std::unique_ptr<juce::AudioFormatReader> r (flac.createReaderFor (new juce::MemoryInputStream (mb, true), true));
        if (r != nullptr)
        {
            Buf b (2, (int) r->lengthInSamples);
            r->read (&b, 0, b.getNumSamples(), 0, true, true);
            loaded = loadBuffer (b, r->sampleRate, name, false);
        }
    }
    if (! loaded && samplePath.isNotEmpty() && juce::File (samplePath).existsAsFile())
    {
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (samplePath)));
        if (r != nullptr)
        {
            Buf b (2, (int) std::min<juce::int64> (r->lengthInSamples, (juce::int64) (r->sampleRate * 600)));
            r->read (&b, 0, b.getNumSamples(), 0, true, true);
            if (r->numChannels == 1) b.copyFrom (1, 0, b, 0, 0, b.getNumSamples());
            loaded = loadBuffer (b, r->sampleRate, name, false);
        }
    }
    juce::ignoreUnused (loaded);
    lastRenderSig = {};
    sendChangeMessage();
}

juce::AudioProcessorEditor* GhostChopProcessor::createEditor() { return new GhostChopEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GhostChopProcessor(); }
