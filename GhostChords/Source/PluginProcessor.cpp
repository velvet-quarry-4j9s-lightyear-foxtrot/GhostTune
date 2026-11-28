#include "PluginProcessor.h"
#include "PluginEditor.h"

GhostChordsProcessor::GhostChordsProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    for (int i = 0; i < 24; ++i) keys.addVoice (new gc::GVoice (&soundType));
    for (int i = 0; i < 4; ++i)  bass.addVoice (new gc::GVoice (nullptr, 3));
    for (int i = 0; i < 4; ++i)  lead.addVoice (new gc::GVoice (nullptr, 4));
    keys.addSound (new gc::GSound()); bass.addSound (new gc::GSound()); lead.addSound (new gc::GSound());
    for (auto* s : { &keys, &bass, &lead }) s->setNoteStealingEnabled (true);

    playNotes.reserve (8192); pending.reserve (8192); active.reserve (512);
    setMood (0, true);
    m.opt.keyRoot = 0;
    loadProgression (gc::slotsFromProgression (gc::moods()[0].progs[0]));
}

// =================================================================================================== model
void GhostChordsProcessor::update (const std::function<void (Model&)>& fn, bool regen)
{
    fn (m);
    m.selected = juce::jlimit (-1, (int) m.slots.size() - 1, m.selected);
    soundType = m.sound; follow = m.followHost;
    muteC = m.muteChords; muteB = m.muteBass; muteM = m.muteMelody;
    standaloneBpm = m.standaloneBpm;
    if (regen) regenerate();
    publishLink();
    sendChangeMessage();
}

void GhostChordsProcessor::publishLink()
{
    if (! m.sendLink) { lastLinkSig = {}; return; }
    ghostlink::State st;
    st.key = m.opt.keyRoot;
    st.scale = m.opt.scale;
    st.bpm = bpmNow.load();
    juce::String sig = juce::String (st.key) + "/" + juce::String (st.scale);
    for (auto& s : m.slots)
    {
        st.chordRoots.push_back ((m.opt.keyRoot + s.c.root) % 12);
        st.chordBeats.push_back (s.beats);
        st.chordNames.push_back (gc::chordName (s.c, m.opt.keyRoot, m.opt.scale));
        sig << "/" << st.chordNames.back() << ":" << s.beats;
    }
    if (sig == lastLinkSig) return;
    if (ghostlink::publish (st)) lastLinkSig = sig;
}

void GhostChordsProcessor::setMood (int mood, bool applyDefaults)
{
    update ([&] (Model& x)
    {
        x.mood = mood;
        if (mood >= 0 && applyDefaults)
        {
            const auto& md = gc::moods()[(size_t) mood];
            x.opt.scale = md.scale;
            x.opt.rhythm = md.rhythm;
            x.opt.bassStyle = md.bassStyle;
            x.opt.melStyle = md.melStyle;
            x.opt.melDensity = md.melDensity;
            x.sound = md.sound;
        }
    });
}

void GhostChordsProcessor::setKey (int root, int scale)
{
    update ([&] (Model& x) { x.opt.keyRoot = (root % 12 + 12) % 12; x.opt.scale = scale; });
}

void GhostChordsProcessor::addChord (const gc::Chord& c, bool replaceSelected)
{
    update ([&] (Model& x)
    {
        constexpr int maxSlots = 8;
        const int beats = x.selected >= 0 && x.selected < (int) x.slots.size() ? x.slots[(size_t) x.selected].beats : 4;
        if (replaceSelected && x.selected >= 0)
            x.slots[(size_t) x.selected].c = c;
        else if ((int) x.slots.size() < maxSlots)
        {
            const int at = x.selected >= 0 ? x.selected + 1 : (int) x.slots.size();
            x.slots.insert (x.slots.begin() + at, { c, beats });
            x.selected = at;
        }
        else
        {
            const int at = x.selected >= 0 ? std::min (x.selected + 1, maxSlots - 1) : maxSlots - 1;
            x.slots[(size_t) at].c = c;
            x.selected = at;
        }
    });
}

void GhostChordsProcessor::removeSlot (int i)
{
    update ([&] (Model& x)
    {
        if (i < 0 || i >= (int) x.slots.size()) return;
        x.slots.erase (x.slots.begin() + i);
        if (x.selected >= (int) x.slots.size()) x.selected = (int) x.slots.size() - 1;
    });
}

void GhostChordsProcessor::loadProgression (const std::vector<gc::Slot>& s)
{
    update ([&] (Model& x) { x.slots = s; x.selected = (int) s.size() - 1; });
}

void GhostChordsProcessor::regenerate()
{
    auto n = gc::generateAll (m.slots, m.opt);
    {
        const juce::ScopedLock sl (noteLock);
        generated = n;
    }
    const double total = gc::totalBeats (m.slots);
    const juce::SpinLock::ScopedLockType l (swapLock);
    pending = std::move (n);
    pendingTotal = total;
    pendingDirty = true;
}

juce::String GhostChordsProcessor::fileBaseName() const
{
    const juce::String key = gc::noteName (m.opt.keyRoot, gc::keyUsesFlats (m.opt.keyRoot, m.opt.scale)) + (gc::scaleIsMinorish (m.opt.scale) ? "m" : "");
    const juce::String mood = m.mood >= 0 ? juce::String (gc::moods()[(size_t) m.mood].name) : juce::String ("Custom");
    return "GhostChords " + key + " " + mood;
}

juce::File GhostChordsProcessor::makeMidiFile (int partMask, const juce::String& label) const
{
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("GhostChords");
    dir.createDirectory();
    auto f = dir.getChildFile (juce::File::createLegalFileName (fileBaseName() + " - " + label + ".mid"));
    gc::writeMidi (f, notes(), partMask, currentBpm(), fileBaseName() + " " + label);
    return f;
}

// =================================================================================================== preview
void GhostChordsProcessor::audition (const std::vector<int>& pitches, bool on)
{
    auto push = [&] (int p, bool o)
    {
        const auto w = audFifo.write (1);
        if (w.blockSize1 > 0) audBuf[(size_t) w.startIndex1] = { p, o };
        else if (w.blockSize2 > 0) audBuf[(size_t) w.startIndex2] = { p, o };
    };
    if (on)
    {
        for (int p : auditioning) push (p, false);
        auditioning = pitches;
        for (int p : pitches) push (p, true);
    }
    else
    {
        for (int p : auditioning) push (p, false);
        auditioning.clear();
    }
}

void GhostChordsProcessor::auditionChord (const gc::Chord& c, bool on)
{
    if (! on) { audition ({}, false); return; }
    auto v = gc::voiceChord (c, m.opt.keyRoot, gc::VSmooth, 62 + 12 * m.opt.octave, {});
    v.insert (v.begin(), 36 + (m.opt.keyRoot + c.root) % 12); // root underneath so you hear the harmony clearly
    audition (v, true);
}

void GhostChordsProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    for (auto* s : { &keys, &bass, &lead }) s->setCurrentPlaybackSampleRate (sampleRate);
    reverb.setSampleRate (sampleRate);
    juce::Reverb::Parameters rp; rp.roomSize = 0.55f; rp.damping = 0.5f; rp.wetLevel = 0.16f; rp.dryLevel = 0.9f; rp.width = 1.0f;
    reverb.setParameters (rp);
    partBuf.setSize (2, samplesPerBlock);
    active.clear();
}

bool GhostChordsProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo() || l.getMainOutputChannelSet() == juce::AudioChannelSet::mono();
}

void GhostChordsProcessor::renderTimeline (juce::MidiBuffer& out, double startBeat, double beats, int numSamples, double total)
{
    const double spb = (double) numSamples / beats;
    auto at = [&] (double beatInSeg, int base) { return juce::jlimit (0, numSamples - 1, base + (int) (beatInSeg * spb)); };
    double segStart = startBeat, remaining = beats;
    int base = 0;
    while (remaining > 1e-9)
    {
        const double segEnd = std::min (total, segStart + remaining), segLen = segEnd - segStart;
        auto flushOffs = [&]
        {
            for (auto it = active.begin(); it != active.end();)
                if (it->off < segEnd)
                {
                    out.addEvent (juce::MidiMessage::noteOff (it->part + 1, it->pitch), at (std::max (it->off, segStart) - segStart, base));
                    it = active.erase (it);
                }
                else ++it;
        };
        flushOffs();
        for (auto& n : playNotes)
            if (n.start >= segStart - 1e-9 && n.start < segEnd - 1e-9)
            {
                out.addEvent (juce::MidiMessage::noteOn (n.part + 1, n.pitch, (juce::uint8) n.vel), at (n.start - segStart, base));
                active.push_back ({ n.pitch, n.part, n.start + n.len });
            }
        flushOffs();
        base += (int) std::round (segLen * spb);
        remaining -= segLen;
        if (segEnd >= total - 1e-9)
        {
            for (auto& a : active) out.addEvent (juce::MidiMessage::noteOff (a.part + 1, a.pitch), juce::jlimit (0, numSamples - 1, base - 1));
            active.clear();
            segStart = 0;
        }
        else segStart = segEnd;
    }
}

void GhostChordsProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    const int n = buffer.getNumSamples();
    buffer.clear();
    if (partBuf.getNumSamples() < n) partBuf.setSize (2, n, false, false, true);

    {
        const juce::SpinLock::ScopedTryLockType l (swapLock);
        if (l.isLocked() && pendingDirty)
        {
            playNotes.assign (pending.begin(), pending.end());
            pendingDirty = false;
            playTotal = 0;
            for (auto& x : playNotes) playTotal = std::max (playTotal, x.start + x.len);
            playTotal = std::max (playTotal, pendingTotal);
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
    bpmNow = bpm; hostPlaying = hostPlay;
    const double blockBeats = (double) n / sr * bpm / 60.0;

    juce::MidiBuffer keysIn, bassIn, leadIn, gen;
    for (const auto meta : midi) keysIn.addEvent (meta.getMessage(), meta.samplePosition); // play the preview keys from your MIDI keyboard
    midi.clear();

    const bool followNow = follow.load() && hostPlay && ! isStandalone();
    const bool run = (playing.load() || followNow) && playTotal > 0 && ! playNotes.empty();
    if (stopAll.exchange (false) || (! run && ! active.empty()) || (wasHostPlaying && ! hostPlay && ! playing.load()))
    {
        for (auto& a : active) gen.addEvent (juce::MidiMessage::noteOff (a.part + 1, a.pitch), 0);
        active.clear();
        for (int c = 1; c <= 3; ++c) gen.addEvent (juce::MidiMessage::allNotesOff (c), 0);
    }
    wasHostPlaying = hostPlay;

    if (run)
    {
        if (followNow)
        {
            const double want = std::fmod (std::max (0.0, ppq), playTotal);
            if (std::abs (want - pos) > 0.05 && std::abs (want - pos) < playTotal - 0.05) // jumped (loop / seek)
            {
                for (auto& a : active) gen.addEvent (juce::MidiMessage::noteOff (a.part + 1, a.pitch), 0);
                active.clear();
            }
            pos = want;
        }
        pos = std::fmod (pos, playTotal);
        renderTimeline (gen, pos, blockBeats, n, playTotal);
        pos = std::fmod (pos + blockBeats, playTotal);
        playhead = pos;
    }
    else
    {
        playhead = -1.0;
        if (! playing.load()) pos = 0;
    }

    for (const auto meta : gen)
    {
        const auto msg = meta.getMessage();
        midi.addEvent (msg, meta.samplePosition); // MIDI out (route it to any FL instrument)
        const int ch = msg.getChannel();
        if (ch == 1 || msg.isAllNotesOff()) { if (! muteC || msg.isNoteOff() || msg.isAllNotesOff()) keysIn.addEvent (msg, meta.samplePosition); }
        if (ch == 2 || msg.isAllNotesOff()) { if (! muteB || msg.isNoteOff() || msg.isAllNotesOff()) bassIn.addEvent (msg, meta.samplePosition); }
        if (ch == 3 || msg.isAllNotesOff()) { if (! muteM || msg.isNoteOff() || msg.isAllNotesOff()) leadIn.addEvent (msg, meta.samplePosition); }
    }

    // chord audition clicks from the UI
    const int ready = audFifo.getNumReady();
    if (ready > 0)
    {
        const auto r = audFifo.read (ready);
        auto handle = [&] (int start, int size)
        {
            for (int i = 0; i < size; ++i)
            {
                const auto& e = audBuf[(size_t) (start + i)];
                keysIn.addEvent (e.on ? juce::MidiMessage::noteOn (16, e.pitch, (juce::uint8) 96) : juce::MidiMessage::noteOff (16, e.pitch), 0);
            }
        };
        handle (r.startIndex1, r.blockSize1);
        handle (r.startIndex2, r.blockSize2);
    }

    const float gains[3] = { 0.42f, 0.55f, 0.36f };
    juce::Synthesiser* synths[3] = { &keys, &bass, &lead };
    juce::MidiBuffer* ins[3] = { &keysIn, &bassIn, &leadIn };
    for (int s = 0; s < 3; ++s)
    {
        partBuf.clear (0, n); partBuf.clear (1, n);
        juce::AudioBuffer<float> view (partBuf.getArrayOfWritePointers(), 2, n);
        synths[s]->renderNextBlock (view, *ins[s], 0, n);
        for (int c = 0; c < buffer.getNumChannels(); ++c) buffer.addFrom (c, 0, view, std::min (c, 1), 0, n, gains[s]);
    }

    if (buffer.getNumChannels() >= 2) reverb.processStereo (buffer.getWritePointer (0), buffer.getWritePointer (1), n);
    else reverb.processMono (buffer.getWritePointer (0), n);
    for (int c = 0; c < buffer.getNumChannels(); ++c)
    {
        auto* d = buffer.getWritePointer (c);
        for (int i = 0; i < n; ++i) d[i] = std::tanh (d[i] * 0.9f) * 0.75f;
    }
}

// =================================================================================================== state
void GhostChordsProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::XmlElement x ("GhostChords");
    const auto& o = m.opt;
    x.setAttribute ("v", 1);
    x.setAttribute ("mood", m.mood); x.setAttribute ("allRoot", m.allRoot);
    x.setAttribute ("key", o.keyRoot); x.setAttribute ("scale", o.scale);
    x.setAttribute ("rhythm", o.rhythm); x.setAttribute ("voicing", o.voicing); x.setAttribute ("octave", o.octave);
    x.setAttribute ("humanize", o.humanize); x.setAttribute ("cbass", o.chordBassNote);
    x.setAttribute ("melOn", o.melodyOn); x.setAttribute ("melStyle", o.melStyle); x.setAttribute ("melDen", o.melDensity);
    x.setAttribute ("melOct", o.melOctave); x.setAttribute ("seed", (int) o.melSeed);
    x.setAttribute ("bassOn", o.bassOn); x.setAttribute ("bassStyle", o.bassStyle); x.setAttribute ("bassOct", o.bassOctave);
    x.setAttribute ("sound", m.sound); x.setAttribute ("follow", m.followHost);
    x.setAttribute ("muteC", m.muteChords); x.setAttribute ("muteB", m.muteBass); x.setAttribute ("muteM", m.muteMelody);
    x.setAttribute ("bpm", m.standaloneBpm); x.setAttribute ("sel", m.selected); x.setAttribute ("link", m.sendLink);
    for (auto& s : m.slots)
    {
        auto* e = x.createNewChildElement ("Slot");
        e->setAttribute ("root", s.c.root);
        e->setAttribute ("q", gc::qualities()[(size_t) s.c.q].id);
        e->setAttribute ("beats", s.beats);
    }
    copyXmlToBinary (x, dest);
}

void GhostChordsProcessor::setStateInformation (const void* data, int size)
{
    auto x = getXmlFromBinary (data, size);
    if (x == nullptr || ! x->hasTagName ("GhostChords")) return;
    update ([&] (Model& md)
    {
        auto& o = md.opt;
        md.mood = juce::jlimit (-1, (int) gc::moods().size() - 1, x->getIntAttribute ("mood", 0));
        md.allRoot = x->getIntAttribute ("allRoot", 0) % 12;
        o.keyRoot = x->getIntAttribute ("key", 0) % 12;
        o.scale = juce::jlimit (0, (int) gc::scales().size() - 1, x->getIntAttribute ("scale", gc::Minor));
        o.rhythm = juce::jlimit (0, gc::rhythmNames().size() - 1, x->getIntAttribute ("rhythm", 0));
        o.voicing = juce::jlimit (0, 3, x->getIntAttribute ("voicing", 0));
        o.octave = juce::jlimit (-1, 1, x->getIntAttribute ("octave", 0));
        o.humanize = x->getBoolAttribute ("humanize", true);
        o.chordBassNote = x->getBoolAttribute ("cbass", false);
        o.melodyOn = x->getBoolAttribute ("melOn", false);
        o.melStyle = juce::jlimit (0, 3, x->getIntAttribute ("melStyle", 0));
        o.melDensity = juce::jlimit (0, 2, x->getIntAttribute ("melDen", 1));
        o.melOctave = juce::jlimit (-1, 1, x->getIntAttribute ("melOct", 0));
        o.melSeed = (juce::uint32) x->getIntAttribute ("seed", 1);
        o.bassOn = x->getBoolAttribute ("bassOn", false);
        o.bassStyle = juce::jlimit (0, gc::bassNames().size() - 1, x->getIntAttribute ("bassStyle", 0));
        o.bassOctave = juce::jlimit (-1, 1, x->getIntAttribute ("bassOct", 0));
        md.sound = juce::jlimit (0, 2, x->getIntAttribute ("sound", 0));
        md.followHost = x->getBoolAttribute ("follow", true);
        md.muteChords = x->getBoolAttribute ("muteC", false);
        md.muteBass = x->getBoolAttribute ("muteB", false);
        md.muteMelody = x->getBoolAttribute ("muteM", false);
        md.standaloneBpm = juce::jlimit (40.0, 240.0, x->getDoubleAttribute ("bpm", 140));
        md.sendLink = x->getBoolAttribute ("link", true);
        md.slots.clear();
        for (auto* e : x->getChildWithTagNameIterator ("Slot"))
        {
            gc::Slot s;
            s.c.root = juce::jlimit (0, 11, e->getIntAttribute ("root", 0));
            const auto qid = e->getStringAttribute ("q", "maj").toStdString();
            s.c.q = 0;
            for (int i = 0; i < (int) gc::qualities().size(); ++i) if (qid == gc::qualities()[(size_t) i].id) s.c.q = i;
            s.beats = juce::jlimit (1, 16, e->getIntAttribute ("beats", 4));
            md.slots.push_back (s);
        }
        md.selected = x->getIntAttribute ("sel", (int) md.slots.size() - 1);
    });
}

juce::AudioProcessorEditor* GhostChordsProcessor::createEditor() { return new GhostChordsEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GhostChordsProcessor(); }
