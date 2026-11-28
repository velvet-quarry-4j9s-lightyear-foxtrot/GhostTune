#include "PluginProcessor.h"
#include "PluginEditor.h"

GhostDrumsProcessor::GhostDrumsProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    playNotes.reserve (4096); pending.reserve (4096); events.reserve (1024); offs.reserve (512);
    m.gen.seed = 7;
    setStyle (0);
    startTimerHz (2);
}

// =================================================================================================== model
void GhostDrumsProcessor::update (const std::function<void (Model&)>& fn)
{
    fn (m);
    kitType = m.kit; decay808 = m.decay808; follow = m.followHost; standaloneBpm = m.standaloneBpm;
    for (int l = 0; l < gd::kLanes; ++l) muteA[(size_t) l] = m.mute[(size_t) l];
    regenerate();
    sendChangeMessage();
}

void GhostDrumsProcessor::setStyle (int style)
{
    update ([style] (Model& x)
    {
        x.gen.style = style;
        x.swing = gd::styles()[(size_t) style].swing;
        if (style == 10 || style == 9) x.kit = 2; // lo-fi / boom bap -> dusty kit
        else if (x.kit == 2) x.kit = 0;
        gd::generate (x.pattern, x.gen);
    });
}

void GhostDrumsProcessor::generateAll (bool newSeed)
{
    update ([newSeed] (Model& x)
    {
        if (newSeed) x.gen.seed = (juce::uint32) juce::Random::getSystemRandom().nextInt (1 << 30);
        gd::generate (x.pattern, x.gen);
    });
}

void GhostDrumsProcessor::generateLane (int lane)
{
    update ([lane] (Model& x)
    {
        auto o = x.gen;
        o.seed = (juce::uint32) juce::Random::getSystemRandom().nextInt (1 << 30);
        if (lane == gd::Bass808 || lane == gd::Kick) // keep kick + 808 locked together: regenerate both from the same seed
        {
            x.gen.seed = o.seed;
            gd::genLane (x.pattern, gd::Kick, o);
            gd::genLane (x.pattern, gd::Bass808, o);
        }
        else gd::genLane (x.pattern, lane, o);
    });
}

gd::ExportOptions GhostDrumsProcessor::exportOptions() const
{
    gd::ExportOptions e;
    e.swing = m.swing;
    e.keyRoot = m.keyRoot;
    static const int oct[] = { 48, 36, 24 };
    e.octave808 = oct[juce::jlimit (0, 2, m.octave808)];
    if (m.link808 && linkState.valid)
    {
        e.keyRoot = linkState.key;
        e.chordRoots = linkState.chordRoots;
        e.chordBeats = linkState.chordBeats;
    }
    e.mute = m.mute;
    return e;
}

void GhostDrumsProcessor::regenerate()
{
    auto n = gd::toNotes (m.pattern, exportOptions());
    {
        const juce::ScopedLock sl (noteLock);
        generated = n;
    }
    const juce::SpinLock::ScopedLockType l (swapLock);
    pending = std::move (n);
    pendingTotal = m.pattern.steps() * 0.25;
    pendingDirty = true;
}

void GhostDrumsProcessor::timerCallback()
{
    if (! m.link808) return;
    ghostlink::State st;
    if (! ghostlink::readIfNew (st, linkStamp)) return;
    linkState = st;
    juce::StringArray names;
    for (auto& s : st.chordNames) names.add (s);
    linkText = names.joinIntoString ("  ");
    regenerate();
    sendChangeMessage();
}

juce::String GhostDrumsProcessor::fileBaseName() const
{
    return "GhostDrums " + juce::String (gd::styles()[(size_t) m.gen.style].name);
}

juce::File GhostDrumsProcessor::makeMidiFile (int laneMask, bool gm, const juce::String& label) const
{
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("GhostDrums");
    dir.createDirectory();
    auto f = dir.getChildFile (juce::File::createLegalFileName (fileBaseName() + " - " + label + ".mid"));
    auto e = exportOptions();
    e.mute = {}; // dragging a single lane always includes it
    const auto notesOut = gd::toNotes (m.pattern, e);
    std::vector<gd::DNote> filtered;
    for (auto& n : notesOut) if (laneMask != 0xff || ! m.mute[(size_t) n.lane]) filtered.push_back (n);
    gd::writeMidi (f, gd::toMidi (filtered, laneMask, gm, currentBpm(), m.pattern.steps() * 0.25, fileBaseName() + " " + label));
    return f;
}

void GhostDrumsProcessor::audition (int lane)
{
    const auto w = audFifo.write (1);
    if (w.blockSize1 > 0) audBuf[(size_t) w.startIndex1] = lane;
    else if (w.blockSize2 > 0) audBuf[(size_t) w.startIndex2] = lane;
}

// =================================================================================================== audio
void GhostDrumsProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    kit.prepare (sampleRate);
    offs.clear();
}

bool GhostDrumsProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo() || l.getMainOutputChannelSet() == juce::AudioChannelSet::mono();
}

void GhostDrumsProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    const int n = buffer.getNumSamples();
    buffer.clear();
    kit.kit = kitType.load();
    kit.decay808 = decay808.load();

    {
        const juce::SpinLock::ScopedTryLockType l (swapLock);
        if (l.isLocked() && pendingDirty)
        {
            playNotes.assign (pending.begin(), pending.end());
            playTotal = pendingTotal;
            pendingDirty = false;
        }
    }

    double bpm = standaloneBpm.load(), ppq = 0; bool hostPlay = false;
    if (auto* ph = getPlayHead())
        if (auto p = ph->getPosition())
        {
            if (auto b = p->getBpm(); b && ! isStandalone()) bpm = *b;
            if (auto q = p->getPpqPosition()) ppq = *q;
            hostPlay = p->getIsPlaying();
        }
    bpmNow = bpm;
    const double blockBeats = (double) n / sr * bpm / 60.0;

    // incoming MIDI: GM drum notes / C5 trigger the kit so you can finger-drum it
    events.clear();
    for (const auto meta : midi)
    {
        const auto msg = meta.getMessage();
        if (! msg.isNoteOn()) continue;
        int lane = -1;
        for (int l = 0; l < gd::kLanes; ++l) if (gd::gmNote (l) == msg.getNoteNumber()) lane = l;
        if (lane < 0 && msg.getNoteNumber() < 36) lane = gd::Bass808;
        if (lane >= 0) events.push_back ({ meta.samplePosition, 0, lane, msg.getNoteNumber(), msg.getVelocity(), false, -1 });
    }
    midi.clear();

    const bool followNow = follow.load() && hostPlay && ! isStandalone();
    const bool run = (playing.load() || followNow) && playTotal > 0;
    if (stopAll.exchange (false) || (! run && ! offs.empty()) || (wasHostPlaying && ! hostPlay && ! playing.load()))
    {
        offs.clear();
        kit.release808();
    }
    wasHostPlaying = hostPlay;

    if (run)
    {
        if (followNow)
        {
            const double want = std::fmod (std::max (0.0, ppq), playTotal);
            if (std::abs (want - pos) > 0.05 && std::abs (want - pos) < playTotal - 0.05) { offs.clear(); kit.release808(); }
            pos = want;
        }
        pos = std::fmod (pos, playTotal);
        const double spb = (double) n / blockBeats;
        double segStart = pos, remaining = blockBeats; int base = 0;
        auto at = [&] (double b, int bs) { return juce::jlimit (0, n - 1, bs + (int) (b * spb)); };
        while (remaining > 1e-9)
        {
            const double segEnd = std::min (playTotal, segStart + remaining), segLen = segEnd - segStart;
            auto flush = [&]
            {
                for (auto it = offs.begin(); it != offs.end();)
                    if (it->at < segEnd) { events.push_back ({ at (std::max (it->at, segStart) - segStart, base), 1, it->lane, it->pitch, 0, false, it->start }); it = offs.erase (it); }
                    else ++it;
            };
            flush();
            for (auto& x : playNotes)
                if (x.start >= segStart - 1e-9 && x.start < segEnd - 1e-9)
                {
                    events.push_back ({ at (x.start - segStart, base), 0, x.lane, x.pitch, x.vel, x.glide, x.start });
                    offs.push_back ({ x.start + x.len, x.lane, x.pitch, x.start });
                }
            flush();
            base += (int) std::round (segLen * spb);
            remaining -= segLen;
            if (segEnd >= playTotal - 1e-9)
            {
                for (auto& o : offs) events.push_back ({ juce::jlimit (0, n - 1, base - 1), 1, o.lane, o.pitch, 0, false, o.start });
                offs.clear();
                segStart = 0;
            }
            else segStart = segEnd;
        }
        pos = std::fmod (pos + blockBeats, playTotal);
        playhead = pos;
    }
    else
    {
        playhead = -1.0;
        if (! playing.load()) pos = 0;
    }

    const int ready = audFifo.getNumReady();
    if (ready > 0)
    {
        const auto r = audFifo.read (ready);
        for (int i = 0; i < r.blockSize1; ++i) events.push_back ({ 0, 0, audBuf[(size_t) (r.startIndex1 + i)], 57, 110, false, -2 });
        for (int i = 0; i < r.blockSize2; ++i) events.push_back ({ 0, 0, audBuf[(size_t) (r.startIndex2 + i)], 57, 110, false, -2 });
    }

    std::stable_sort (events.begin(), events.end(), [] (const Ev& a, const Ev& b) { return a.offset < b.offset; });
    auto* L = buffer.getWritePointer (0);
    auto* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : nullptr;
    juce::HeapBlock<float> tmpR;
    if (R == nullptr) { tmpR.calloc ((size_t) n); R = tmpR.get(); }
    int cur = 0;
    for (auto& e : events)
    {
        if (e.offset > cur) { kit.render (L + cur, R + cur, e.offset - cur); cur = e.offset; }
        if (e.type == 0)
        {
            if (! muteA[(size_t) e.lane].load() || e.start < -1.5) kit.trigger (e.lane, (float) e.vel / 127.0f, e.pitch, e.glide);
            if (e.lane == gd::Bass808) last808Start = e.start;
            if (e.start > -1.5) // MIDI out (not for UI auditions)
                midi.addEvent (e.lane == gd::Bass808 ? juce::MidiMessage::noteOn (2, e.pitch, (juce::uint8) e.vel)
                                                     : juce::MidiMessage::noteOn (10, gd::gmNote (e.lane), (juce::uint8) e.vel), e.offset);
        }
        else
        {
            if (e.lane == gd::Bass808 && std::abs (e.start - last808Start) < 1e-9) kit.release808();
            midi.addEvent (e.lane == gd::Bass808 ? juce::MidiMessage::noteOff (2, e.pitch) : juce::MidiMessage::noteOff (10, gd::gmNote (e.lane)), e.offset);
        }
    }
    if (cur < n) kit.render (L + cur, R + cur, n - cur);
    for (int c = 0; c < buffer.getNumChannels(); ++c) buffer.applyGain (c, 0, n, 0.8f);
}

// =================================================================================================== state
void GhostDrumsProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::XmlElement x ("GhostDrums");
    x.setAttribute ("v", 1);
    x.setAttribute ("style", m.gen.style); x.setAttribute ("cx", m.gen.complexity); x.setAttribute ("rolls", m.gen.rolls);
    x.setAttribute ("glide", m.gen.glide); x.setAttribute ("seed", (int) m.gen.seed);
    x.setAttribute ("swing", m.swing); x.setAttribute ("kit", m.kit); x.setAttribute ("decay808", m.decay808);
    x.setAttribute ("key", m.keyRoot); x.setAttribute ("oct808", m.octave808); x.setAttribute ("link", m.link808);
    x.setAttribute ("follow", m.followHost); x.setAttribute ("bpm", m.standaloneBpm); x.setAttribute ("bars", m.pattern.bars);
    for (int l = 0; l < gd::kLanes; ++l)
    {
        auto* e = x.createNewChildElement ("Lane");
        e->setAttribute ("mute", m.mute[(size_t) l]);
        juce::String s;
        for (int i = 0; i < gd::kMaxSteps; ++i)
        {
            const auto& st = m.pattern.s[(size_t) l][(size_t) i];
            if (! st.on) continue;
            s << i << ":" << (int) st.vel << ":" << (int) st.rat << ":" << (int) st.pitch << ":" << (st.glide ? 1 : 0) << ";";
        }
        e->setAttribute ("steps", s);
    }
    copyXmlToBinary (x, dest);
}

void GhostDrumsProcessor::setStateInformation (const void* data, int size)
{
    auto x = getXmlFromBinary (data, size);
    if (x == nullptr || ! x->hasTagName ("GhostDrums")) return;
    update ([&] (Model& md)
    {
        md.gen.style = juce::jlimit (0, (int) gd::styles().size() - 1, x->getIntAttribute ("style", 0));
        md.gen.complexity = (float) x->getDoubleAttribute ("cx", 0.5);
        md.gen.rolls = (float) x->getDoubleAttribute ("rolls", 0.5);
        md.gen.glide = (float) x->getDoubleAttribute ("glide", 0.5);
        md.gen.seed = (juce::uint32) x->getIntAttribute ("seed", 7);
        md.swing = (float) x->getDoubleAttribute ("swing", 0);
        md.kit = juce::jlimit (0, 2, x->getIntAttribute ("kit", 0));
        md.decay808 = (float) x->getDoubleAttribute ("decay808", 0.5);
        md.keyRoot = juce::jlimit (0, 11, x->getIntAttribute ("key", 9));
        md.octave808 = juce::jlimit (0, 2, x->getIntAttribute ("oct808", 0));
        md.link808 = x->getBoolAttribute ("link", true);
        md.followHost = x->getBoolAttribute ("follow", true);
        md.standaloneBpm = juce::jlimit (40.0, 240.0, x->getDoubleAttribute ("bpm", 145));
        md.pattern.bars = juce::jlimit (1, 4, x->getIntAttribute ("bars", 2));
        if (md.pattern.bars == 3) md.pattern.bars = 4;
        int l = 0;
        for (auto* e : x->getChildWithTagNameIterator ("Lane"))
        {
            if (l >= gd::kLanes) break;
            md.mute[(size_t) l] = e->getBoolAttribute ("mute", false);
            md.pattern.clearLane (l);
            for (auto& tok : juce::StringArray::fromTokens (e->getStringAttribute ("steps"), ";", ""))
            {
                auto f = juce::StringArray::fromTokens (tok, ":", "");
                if (f.size() < 5) continue;
                const int i = f[0].getIntValue();
                if (i < 0 || i >= gd::kMaxSteps) continue;
                auto& st = md.pattern.s[(size_t) l][(size_t) i];
                st.on = true; st.vel = (juce::uint8) juce::jlimit (1, 127, f[1].getIntValue());
                st.rat = (juce::uint8) juce::jlimit (1, 4, f[2].getIntValue());
                st.pitch = (juce::int8) juce::jlimit (-24, 24, f[3].getIntValue());
                st.glide = f[4].getIntValue() != 0;
            }
            ++l;
        }
    });
}

juce::AudioProcessorEditor* GhostDrumsProcessor::createEditor() { return new GhostDrumsEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GhostDrumsProcessor(); }
