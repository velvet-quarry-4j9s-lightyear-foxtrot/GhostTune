#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "../../GhostSynth/Source/PluginProcessor.h"
#include "BinaryData.h"

using namespace juce;

namespace { SpinLock noteLock; std::atomic<float> volumeNow { 0.8f }; }

StringArray GhostTheoryProcessor::contentFiles (const String& prefix)
{
    // .gtl files sorted by name (theory_01_..., plugins_01_...)
    std::vector<std::pair<String, String>> v;
    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
    {
        const String file = BinaryData::originalFilenames[i];
        if (! file.endsWith (".gtl") || ! file.startsWith (prefix)) continue;
        int size = 0;
        if (auto* data = BinaryData::getNamedResource (BinaryData::namedResourceList[i], size))
            v.push_back ({ file, String::fromUTF8 (data, size) });
    }
    std::sort (v.begin(), v.end());
    StringArray r; for (auto& p : v) r.add (p.second);
    return r;
}

MemoryBlock GhostTheoryProcessor::bravuraFont() { return MemoryBlock (BinaryData::Bravura_otf, BinaryData::Bravura_otfSize); }

GhostTheoryProcessor::GhostTheoryProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true))
{
    theory = gth::parseCourse ("Music Theory", contentFiles ("theory_"));
    plugins = gth::parseCourse ("Ghost Plugins", contentFiles ("plugins_"));
    progress.load();
    volumeNow.store (progress.volume);
    keyboard.addListener (this);
    labSynth = std::make_unique<GhostSynthProcessor>();
}

GhostTheoryProcessor::~GhostTheoryProcessor()
{
    keyboard.removeListener (this);
    progress.save();
}

bool GhostTheoryProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == AudioChannelSet::stereo();
}

void GhostTheoryProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    keys.prepare (sr); drums.prepare (sr);
    labSynth->setRateAndBufferSizeDetails (sampleRate, samplesPerBlock);
    labSynth->prepareToPlay (sampleRate, samplesPerBlock);
    labBuf.setSize (2, jmax (512, samplesPerBlock));
    labMidi.ensureSize (512); liveMidi.ensureSize (512);
}

void GhostTheoryProcessor::handleNoteOn (MidiKeyboardState*, int, int note, float)
{
    const SpinLock::ScopedLockType l (noteLock);
    int s1, n1, s2, n2;
    noteFifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 > 0) noteBuf[(size_t) s1] = { note, true, Time::getMillisecondCounterHiRes() * 0.001 };
    noteFifo.finishedWrite (n1);
}
void GhostTheoryProcessor::handleNoteOff (MidiKeyboardState*, int, int note, float)
{
    const SpinLock::ScopedLockType l (noteLock);
    int s1, n1, s2, n2;
    noteFifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 > 0) noteBuf[(size_t) s1] = { note, false, Time::getMillisecondCounterHiRes() * 0.001 };
    noteFifo.finishedWrite (n1);
}

std::vector<GhostTheoryProcessor::NoteEvent> GhostTheoryProcessor::popNoteEvents()
{
    std::vector<NoteEvent> r;
    int s1, n1, s2, n2;
    noteFifo.prepareToRead (noteFifo.getNumReady(), s1, n1, s2, n2);
    for (int i = 0; i < n1; ++i) r.push_back (noteBuf[(size_t) (s1 + i)]);
    for (int i = 0; i < n2; ++i) r.push_back (noteBuf[(size_t) (s2 + i)]);
    noteFifo.finishedRead (n1 + n2);
    return r;
}

void GhostTheoryProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals nd;
    const int n = buffer.getNumSamples();
    buffer.clear();
    keyboard.processNextMidiBuffer (midi, 0, n, true);
    liveMidi.clear(); labMidi.clear();
    const bool toLab = labActive.load();
    for (const auto m : midi)
    {
        const auto msg = m.getMessage();
        if (toLab) { liveMidi.addEvent (msg, m.samplePosition); continue; }
        if (msg.isNoteOn()) keys.noteOn (msg.getNoteNumber(), msg.getFloatVelocity());
        else if (msg.isNoteOff()) keys.noteOff (msg.getNoteNumber());
        else if (msg.isAllNotesOff() || msg.isAllSoundOff()) keys.allOff();
    }
    player.advance (n, sr,
        [&] (int off, int note, float vel, int inst)
        {
            if (inst == gth::keys) keys.noteOn (note, vel);
            else if (inst == gth::lab) labMidi.addEvent (MidiMessage::noteOn (1, note, vel), off);
            else drums.trigger (inst, vel, note);
        },
        [&] (int off, int note, int inst)
        {
            if (inst == gth::keys) keys.noteOff (note);
            else if (inst == gth::lab) labMidi.addEvent (MidiMessage::noteOff (1, note), off);
        });
    auto* L = buffer.getWritePointer (0);
    auto* R = buffer.getWritePointer (buffer.getNumChannels() > 1 ? 1 : 0);
    const float vol = volumeNow.load();
    keys.render (L, R, n, 0.5f * vol);
    drums.render (L, R, n, 0.7f * vol);
    if (toLab || ! labMidi.isEmpty() || labActive.load())
    {
        if (labBuf.getNumSamples() < n) labBuf.setSize (2, n, false, false, true);
        AudioBuffer<float> view (labBuf.getArrayOfWritePointers(), 2, n);
        view.clear();
        labMidi.addEvents (liveMidi, 0, n, 0);
        labSynth->processBlock (view, labMidi);
        buffer.addFrom (0, 0, view, 0, 0, n, vol);
        if (buffer.getNumChannels() > 1) buffer.addFrom (1, 0, view, 1, 0, n, vol);
    }
}

void GhostTheoryProcessor::getStateInformation (MemoryBlock& dest)
{
    ValueTree t ("GhostTheoryState");
    t.setProperty ("tab", lastTab, nullptr);
    MemoryBlock lab; labSynth->getStateInformation (lab);
    t.setProperty ("lab", lab.toBase64Encoding(), nullptr);
    if (auto x = t.createXml()) copyXmlToBinary (*x, dest);
    volumeNow.store (progress.volume);
    progress.save();
}

void GhostTheoryProcessor::setStateInformation (const void* data, int size)
{
    if (auto x = getXmlFromBinary (data, size))
    {
        auto t = ValueTree::fromXml (*x);
        lastTab = t.getProperty ("tab", 0);
        MemoryBlock lab;
        if (lab.fromBase64Encoding (t["lab"].toString()) && lab.getSize() > 0) labSynth->setStateInformation (lab.getData(), (int) lab.getSize());
    }
}

AudioProcessorEditor* GhostTheoryProcessor::createEditor() { return new GhostTheoryEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GhostTheoryProcessor(); }

// volume setter used by the editor
void gthSetVolume (float v) { volumeNow.store (v); }
