#include "PluginProcessor.h"
#include "PluginEditor.h"

GhostDubProcessor::GhostDubProcessor()
    : AudioProcessor (BusesProperties().withInput ("Mic", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "GhostDub", gdb::createLayout())
{
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm))
            params[rp->getParameterID().toStdString()] = apvts.getRawParameterValue (rp->getParameterID());
    for (int i = 0; i < 12; ++i) synth.addVoice (new gc::GVoice (&soundType));
    synth.addSound (new gc::GSound());
    uiBuf.resize (4096); recBuf.resize (8192);
    ev.reserve (256); sched.reserve (4096); chordNotes.reserve (16); prevVoicing.reserve (16);
    startTimerHz (20);
}

// =================================================================================================== params
gdb::NoteParams GhostDubProcessor::noteParams() const
{
    gdb::NoteParams n;
    n.gateDb = p ("gate");
    n.key = (int) p ("key"); n.scale = (int) p ("scale"); n.lock = p ("lock") > 0.5f;
    n.stability = p ("stability"); n.speedMs = p ("speed");
    n.octave = (int) p ("octave"); n.transpose = (int) p ("transpose");
    n.velSens = p ("vel_sens"); n.bend = p ("bend") > 0.5f; n.bendRange = (int) p ("bend_range");
    n.legato = p ("legato") > 0.5f;
    return n;
}

gdb::ChordParams GhostDubProcessor::chordParams() const
{
    gdb::ChordParams c;
    c.type = (int) p ("chord_type"); c.voicing = (int) p ("voicing"); c.octave = (int) p ("chord_oct"); c.bass = (int) p ("bass");
    c.strumMs = p ("strum"); c.strumDown = (int) p ("strum_dir") == 1; c.melodyTop = p ("melody_top") > 0.5f;
    for (int d = 0; d < 7; ++d) c.palette[(size_t) d] = (int) p ("deg" + std::to_string (d + 1));
    return c;
}

// =================================================================================================== audio
void GhostDubProcessor::prepareToPlay (double sampleRate, int block)
{
    sr = sampleRate;
    hopLen = std::max (32, (int) std::round (sr * 0.004));
    tracker.prepare (sr);
    bb.prepare (sr);
    notes.reset();
    ring.assign (1 << 15, 0.0f); abs = 0; hopCount = 0;
    frameTmp.assign ((size_t) tracker.windowSize(), 0.0f);
    monoIn.assign ((size_t) std::max (block, 4096), 0.0f);
    synth.setCurrentPlaybackSampleRate (sr);
    kit.prepare (sr);
    sched.clear(); chordNotes.clear(); prevVoicing.clear();
}

bool GhostDubProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    return (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo()) && out == juce::AudioChannelSet::stereo();
}

void GhostDubProcessor::emit (int offset, int type, int note, int value, int late)
{
    sched.push_back ({ blockStart + offset, type, note, value });
    // recording: timestamp the musical moment (beatbox hits are recognised ~20 ms after they happen)
    if (recording.load() && (type <= 2))
    {
        const double secs = (offset - late) / sr;
        const double beat = hostPlayingNow ? ppqNow + secs * bpmNow / 60.0 : recFree + secs * bpmNow / 60.0;
        const auto w = recFifo.write (1);
        const RecEv r { type, note, value, beat };
        if (w.blockSize1 > 0) recBuf[(size_t) w.startIndex1] = r; else if (w.blockSize2 > 0) recBuf[(size_t) w.startIndex2] = r;
    }
}

void GhostDubProcessor::chordOff (int offset, int late)
{
    for (int n : chordNotes) emit (offset, 1, n, 0, late);
    chordNotes.clear();
    const juce::SpinLock::ScopedLockType l (chordLock);
    chordUi.clear();
}

void GhostDubProcessor::chordOn (int offset, int sung, int vel, int late)
{
    chordOff (offset, late);
    auto v = gdb::chordFor (sung, (int) p ("key"), (int) p ("scale"), chordParams(), prevVoicing);
    const float strum = p ("strum");
    const bool down = (int) p ("strum_dir") == 1;
    for (size_t i = 0; i < v.size(); ++i)
    {
        const size_t k = down ? v.size() - 1 - i : i;
        const int delay = (int) (strum / 1000.0f * (float) sr * (float) i);
        sched.push_back ({ blockStart + offset + delay, 0, v[k], juce::jlimit (1, 127, vel - (int) i * 3) });
        if (recording.load())
        {
            const double secs = (offset + delay - late) / sr;
            const double beat = hostPlayingNow ? ppqNow + secs * bpmNow / 60.0 : recFree + secs * bpmNow / 60.0;
            const auto w = recFifo.write (1);
            const RecEv r { 0, v[k], vel, beat };
            if (w.blockSize1 > 0) recBuf[(size_t) w.startIndex1] = r; else if (w.blockSize2 > 0) recBuf[(size_t) w.startIndex2] = r;
        }
    }
    chordNotes = v;
    const juce::SpinLock::ScopedLockType l (chordLock);
    chordUi = v;
}

void GhostDubProcessor::doHop (int offset)
{
    const int W = tracker.windowSize();
    const int mask = (int) ring.size() - 1;
    for (int i = 0; i < W; ++i) frameTmp[(size_t) i] = ring[(size_t) ((abs - W + i) & mask)];
    const int mode = (int) p ("mode");
    float lo, hi; gdb::rangeHz ((int) p ("range"), lo, hi);
    tracker.setRange (lo, hi);
    const auto f = tracker.analyse (frameTmp.data());
    inDb = f.rmsDb;
    const double hopMs = 1000.0 * hopLen / sr;
    short trig = -1;
    ev.clear();
    if (mode != lastMode) { notes.allOff (offset, ev); chordOff (offset); lastMode = mode; }
    if (mode == 2)
    {
        bb.gateDb = p ("gate");
        bb.sensitivity = p ("bb_sens");
        int vel = 100, late = 0, trained = -1;
        const juce::SpinLock::ScopedTryLockType l (bbLock);
        if (l.isLocked())
        {
            const int slot = bb.hop (abs, hopLen, [this, mask] (std::int64_t i) { return ring[(size_t) (i & mask)]; }, vel, late, trained);
            if (slot >= 0)
            {
                const int note = (int) p ("bb_note" + std::to_string (slot));
                emit (offset, 0, note, vel, late);
                sched.push_back ({ blockStart + offset + (int) (sr * 0.06), 1, note, 0 });
                if (recording.load())
                {
                    const double secs = (offset - late) / sr + 0.06;
                    const double beat = hostPlayingNow ? ppqNow + secs * bpmNow / 60.0 : recFree + secs * bpmNow / 60.0;
                    const auto w = recFifo.write (1);
                    const RecEv r { 1, note, 0, beat };
                    if (w.blockSize1 > 0) recBuf[(size_t) w.startIndex1] = r; else if (w.blockSize2 > 0) recBuf[(size_t) w.startIndex2] = r;
                }
                kit.trigger (slot == 0 ? gd::Kick : slot == 1 ? gd::Snare : slot == 2 ? gd::Hat : slot == 3 ? gd::OpenHat : slot == 4 ? gd::Clap : gd::Perc, (float) vel / 127.0f, 60, false);
                lastTrig = slot; trig = (short) slot;
            }
            if (trained >= 0) lastTrig = 100 + trained;
        }
    }
    else
    {
        const auto np = noteParams();
        notes.process (f, offset, hopMs, np, ev);
        for (auto& e : ev)
        {
            const int late = (int) (e.lateMs * 0.001 * sr);
            if (mode == 0) emit (e.offset, e.type, e.note, e.value, late);
            else if (e.type == 0) chordOn (e.offset, e.note, e.value, late);
            else if (e.type == 1) { if (notes.current() < 0) chordOff (e.offset, late); }
            else if (e.type == 2) emit (e.offset, e.type, e.note, e.value, late);
        }
        if (f.midi > 0 && f.clarity > 0.6f && f.rmsDb > np.gateDb) keyFinder.add ((int) std::lround (f.midi), hopMs / 1000.0);
    }
    curNote = notes.current();

    // expression CCs (every 3rd hop, ~12 ms)
    if (++hopIndex % 3 == 0)
    {
        if (p ("cc_expr") > 0.5f)
        {
            const int v = juce::jlimit (0, 127, (int) ((f.rmsDb - (p ("gate") - 10.0f)) / 40.0f * 127.0f));
            if (std::abs (v - ccExprLast) >= 2) { emit (offset, 3, (int) p ("cc_expr_num"), v); ccExprLast = v; }
        }
        if (p ("cc_vowel") > 0.5f && f.midi > 0 && f.rmsDb > p ("gate"))
        {
            // brightness relative to the sung pitch ~ vowel ("ooh" dark -> "eee" bright)
            const float ratio = f.centroid / std::max (60.0f, f.f0);
            const int v = juce::jlimit (0, 127, (int) (std::log2 (std::max (1.0f, ratio)) / 4.0f * 127.0f));
            if (std::abs (v - ccVowelLast) >= 2) { emit (offset, 3, (int) p ("cc_vowel_num"), v); ccVowelLast = v; }
        }
    }
    if (calibrating.load())
    {
        const int c = calibCount.load();
        if (c < (int) calib.size()) { calib[(size_t) c] = f.rmsDb; calibCount = c + 1; }
    }
    const auto w = uiFifo.write (1);
    const UiFrame u { f.clarity > 0.5f && f.rmsDb > p ("gate") ? f.midi : -1.0f, f.clarity, f.rmsDb, (short) curNote.load(), trig };
    if (w.blockSize1 > 0) uiBuf[(size_t) w.startIndex1] = u; else if (w.blockSize2 > 0) uiBuf[(size_t) w.startIndex2] = u;
}

void GhostDubProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    const int n = buffer.getNumSamples();
    const int inCh = getTotalNumInputChannels();
    if ((int) monoIn.size() < n) monoIn.resize ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        float s = 0;
        for (int c = 0; c < inCh; ++c) s += buffer.getSample (c, i);
        monoIn[(size_t) i] = inCh > 0 ? s / (float) inCh : 0.0f;
    }
    // transport (for recording)
    bpmNow = 120; hostPlayingNow = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpmNow = *b;
            if (auto q = pos->getPpqPosition()) ppqNow = *q;
            hostPlayingNow = pos->getIsPlaying() && wrapperType != wrapperType_Standalone;
        }
    if (recStartPending.exchange (false)) recFree = 0;

    blockStart = abs;
    soundType = std::min (4, (int) p ("sound"));
    const int mask = (int) ring.size() - 1;
    for (int i = 0; i < n; ++i)
    {
        ring[(size_t) (abs & mask)] = monoIn[(size_t) i];
        ++abs;
        if (++hopCount >= hopLen) { hopCount = 0; doHop (i); }
    }
    if (recording.load()) recFree += n / sr * bpmNow / 60.0;

    // due events -> MIDI out + monitor
    midi.clear();
    synthMidi.clear();
    const int ch = (int) p ("midi_ch");
    const bool drums = (int) p ("mode") == 2;
    std::stable_sort (sched.begin(), sched.end(), [] (const Sched& a, const Sched& b) { return a.at < b.at; });
    size_t used = 0;
    for (auto& s : sched)
    {
        if (s.at >= blockStart + n) break;
        const int off = (int) juce::jlimit<std::int64_t> (0, n - 1, s.at - blockStart);
        juce::MidiMessage m;
        if (s.type == 0) m = juce::MidiMessage::noteOn (ch, s.note, (juce::uint8) s.value);
        else if (s.type == 1) m = juce::MidiMessage::noteOff (ch, s.note);
        else if (s.type == 2) m = juce::MidiMessage::pitchWheel (ch, s.value);
        else m = juce::MidiMessage::controllerEvent (ch, s.note, s.value);
        midi.addEvent (m, off);
        if (! drums && s.type <= 1) synthMidi.addEvent (m, off);
        ++used;
    }
    sched.erase (sched.begin(), sched.begin() + (long) used);

    // output: monitor sound + optional dry voice
    const float dry = p ("dry");
    for (int c = 0; c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);
    const bool soundOn = (int) p ("sound") < 5;
    if (soundOn)
    {
        if (drums) kit.render (buffer.getWritePointer (0), buffer.getWritePointer (1), n);
        else synth.renderNextBlock (buffer, synthMidi, 0, n);
        buffer.applyGain (juce::Decibels::decibelsToGain (p ("monitor_vol")) * (drums ? 1.0f : 0.5f));
    }
    if (dry > 0.001f) for (int c = 0; c < 2; ++c) buffer.addFrom (c, 0, monoIn.data(), n, dry);
    for (int c = 0; c < 2; ++c) { auto* d = buffer.getWritePointer (c); for (int i = 0; i < n; ++i) d[i] = std::tanh (d[i]); }
}

int GhostDubProcessor::readUiFrames (UiFrame* dest, int max)
{
    const int ready = std::min (max, uiFifo.getNumReady());
    const auto r = uiFifo.read (ready);
    int k = 0;
    for (int i = 0; i < r.blockSize1; ++i) dest[k++] = uiBuf[(size_t) (r.startIndex1 + i)];
    for (int i = 0; i < r.blockSize2; ++i) dest[k++] = uiBuf[(size_t) (r.startIndex2 + i)];
    return k;
}

// =================================================================================================== message thread
void GhostDubProcessor::service()
{
    // GhostChords link
    if (p ("follow") > 0.5f)
    {
        ghostlink::State st;
        if (ghostlink::readIfNew (st, linkStamp))
        {
            link = st;
            setParam ("key", (float) st.key);
            setParam ("scale", (float) juce::jlimit (0, 6, st.scale)); // same first 7 scales as GhostChords
            linkName = gdb::keyNames[st.key] + " " + ghostlink::scaleNames()[st.scale];
            sendChangeMessage();
        }
    }
    else linkStamp = 0;

    // calibration finished?
    if (calibrating.load() && calibCount.load() >= (int) calib.size())
    {
        std::vector<float> v (calib.begin(), calib.end());
        std::sort (v.begin(), v.end());
        const float noise = v[(size_t) (v.size() * 9 / 10)];
        setParam ("gate", juce::jlimit (-70.0f, -15.0f, noise + 10.0f));
        calibrating = false;
        sendChangeMessage();
    }

    // drain recorded events into the take
    const int ready = recFifo.getNumReady();
    if (ready > 0)
    {
        const auto r = recFifo.read (ready);
        auto handle = [&] (const RecEv& e)
        {
            const juce::ScopedLock sl (takeLock);
            if (takeBase < 0) takeBase = std::floor ((e.beat + 0.125) / 4.0) * 4.0; // start the take on the bar (a hair early still counts as on it)
            const double b = std::max (0.0, e.beat - takeBase);
            if (e.type == 0) openNotes[e.note] = { b, e.value };
            else if (e.type == 1)
            {
                auto it = openNotes.find (e.note);
                if (it != openNotes.end()) { takeNotes.push_back ({ e.note, it->second.first, std::max (0.03, b - it->second.first), it->second.second }); openNotes.erase (it); }
            }
            else takeBends.push_back ({ b, e.value });
        };
        for (int i = 0; i < r.blockSize1; ++i) handle (recBuf[(size_t) (r.startIndex1 + i)]);
        for (int i = 0; i < r.blockSize2; ++i) handle (recBuf[(size_t) (r.startIndex2 + i)]);
        sendChangeMessage();
    }
}

void GhostDubProcessor::applyKeyGuess()
{
    const auto g = keyFinder.find();
    setParam ("key", (float) g.key);
    setParam ("scale", g.minor ? 1.0f : 0.0f);
    setParam ("follow", 0);
}

void GhostDubProcessor::trainSlot (int slot, int hits) { const juce::SpinLock::ScopedLockType l (bbLock); bb.arm = slot; bb.armLeft = hits; }
void GhostDubProcessor::clearSlot (int slot) { const juce::SpinLock::ScopedLockType l (bbLock); bb.train[(size_t) slot].clear(); if (bb.arm == slot) bb.arm = -1; }
int GhostDubProcessor::trainCount (int slot) const { const juce::SpinLock::ScopedLockType l (bbLock); return (int) bb.train[(size_t) slot].size(); }

void GhostDubProcessor::setRecording (bool r)
{
    if (r && ! recording.load()) recStartPending = true;
    recording = r;
    if (! r) { const juce::ScopedLock sl (takeLock); for (auto& o : openNotes) takeNotes.push_back ({ o.first, o.second.first, 0.25, o.second.second }); openNotes.clear(); }
}

void GhostDubProcessor::clearTake() { const juce::ScopedLock sl (takeLock); takeNotes.clear(); takeBends.clear(); openNotes.clear(); takeBase = -1; }

double GhostDubProcessor::takeLength() const
{
    const juce::ScopedLock sl (takeLock);
    double e = 0; for (auto& t : takeNotes) e = std::max (e, t.start + t.len);
    return e;
}

juce::File GhostDubProcessor::exportTake()
{
    constexpr int ppq = 960;
    const double q = gdb::quantBeats ((int) p ("quant"));
    juce::MidiMessageSequence seq;
    seq.addEvent (juce::MidiMessage::textMetaEvent (3, "GhostDub take"), 0);
    seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::round (60000000.0 / juce::jlimit (30.0, 300.0, bpmNow))), 0);
    seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0);
    std::vector<TakeNote> t; std::vector<TakeBend> bends;
    { const juce::ScopedLock sl (takeLock); t = takeNotes; bends = takeBends; }
    double end = 0;
    for (auto& n : t)
    {
        double s = n.start, l = n.len;
        if (q > 0) { s = std::round (s / q) * q; l = std::max (q, std::round (l / q) * q); }
        seq.addEvent (juce::MidiMessage::noteOn (1, n.note, (juce::uint8) n.vel), std::round (s * ppq));
        seq.addEvent (juce::MidiMessage::noteOff (1, n.note), std::round ((s + l) * ppq) - 1);
        end = std::max (end, s + l);
    }
    for (auto& b : bends) seq.addEvent (juce::MidiMessage::pitchWheel (1, b.value), std::round (b.at * ppq));
    seq.addEvent (juce::MidiMessage::endOfTrack(), std::round (std::ceil (end / 4.0) * 4.0 * ppq));
    seq.updateMatchedPairs();
    juce::MidiFile mf; mf.setTicksPerQuarterNote (ppq); mf.addTrack (seq);
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("GhostDub");
    dir.createDirectory();
    const juce::String modeName = gdb::modeNames[(int) p ("mode")].toLowerCase();
    auto f = dir.getChildFile ("GhostDub " + modeName + " take.mid");
    f.deleteFile();
    juce::FileOutputStream os (f);
    if (os.openedOk()) mf.writeTo (os, 1);
    return f;
}

// =================================================================================================== state
void GhostDubProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto x = apvts.copyState().createXml();
    auto* t = x->createNewChildElement ("Training");
    const juce::SpinLock::ScopedLockType l (bbLock);
    for (int s = 0; s < gdb::kSlots; ++s)
        for (auto& f : bb.train[(size_t) s])
        {
            auto* e = t->createNewChildElement ("Hit");
            e->setAttribute ("slot", s);
            juce::StringArray v; for (float x2 : f) v.add (juce::String (x2, 5));
            e->setAttribute ("f", v.joinIntoString (","));
        }
    copyXmlToBinary (*x, dest);
}

void GhostDubProcessor::setStateInformation (const void* data, int size)
{
    auto x = getXmlFromBinary (data, size);
    if (x == nullptr) return;
    std::array<std::vector<gdb::Feature>, gdb::kSlots> tr;
    if (auto* t = x->getChildByName ("Training"))
        for (auto* e : t->getChildWithTagNameIterator ("Hit"))
        {
            const int s = e->getIntAttribute ("slot");
            auto v = juce::StringArray::fromTokens (e->getStringAttribute ("f"), ",", "");
            if (! juce::isPositiveAndBelow (s, gdb::kSlots) || v.size() != gdb::kFeat) continue;
            gdb::Feature f {};
            for (int k = 0; k < gdb::kFeat; ++k) f[(size_t) k] = v[k].getFloatValue();
            tr[(size_t) s].push_back (f);
        }
    x->deleteAllChildElementsWithTagName ("Training");
    if (x->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*x));
    { const juce::SpinLock::ScopedLockType l (bbLock); bb.train = tr; }
    sendChangeMessage();
}

juce::AudioProcessorEditor* GhostDubProcessor::createEditor() { return new GhostDubEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GhostDubProcessor(); }
