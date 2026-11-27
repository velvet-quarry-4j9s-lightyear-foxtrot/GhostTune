#include "PluginProcessor.h"
#include "PluginEditor.h"

const juce::StringArray GhostTuneProcessor::keyNames { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
const juce::StringArray GhostTuneProcessor::scaleNames { "Chromatic", "Major", "Minor", "Harmonic Minor", "Major Pentatonic",
                                                         "Minor Pentatonic", "Blues", "Dorian", "Phrygian", "Mixolydian" };
const juce::StringArray GhostTuneProcessor::voiceNames { "Soprano / High", "Alto / Tenor", "Low Male", "Instrument" };

namespace
{
const std::vector<std::vector<int>> scaleIntervals {
    { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 },
    { 0, 2, 4, 5, 7, 9, 11 },
    { 0, 2, 3, 5, 7, 8, 10 },
    { 0, 2, 3, 5, 7, 8, 11 },
    { 0, 2, 4, 7, 9 },
    { 0, 3, 5, 7, 10 },
    { 0, 3, 5, 6, 7, 10 },
    { 0, 2, 3, 5, 7, 9, 10 },
    { 0, 1, 3, 5, 7, 8, 10 },
    { 0, 2, 4, 5, 7, 9, 10 },
};
const float voiceMin[] = { 150.0f, 85.0f, 60.0f, 60.0f };
const float voiceMax[] = { 1100.0f, 700.0f, 420.0f, 1200.0f };

struct Preset
{
    const char* name;
    float retune, humanize, flex, amount, transpose, formant, vibDepth, vibRate, mix;
};
// retune ms | humanize % | flex % | amount % | transpose st | formant st | vibrato cents | rate Hz | mix %
const Preset presets[] = {
    { "Hard Tune (T-Pain style)",  0.0f,  0.0f,  0.0f, 100.0f,  0.0f,  0.0f,  0.0f, 5.5f, 100.0f },
    { "Melodic Trap",              8.0f, 10.0f,  0.0f, 100.0f,  0.0f,  0.0f,  0.0f, 5.5f, 100.0f },
    { "Modern Pop",               25.0f, 30.0f, 15.0f, 100.0f,  0.0f,  0.0f,  0.0f, 5.5f, 100.0f },
    { "Natural",                  60.0f, 50.0f, 30.0f,  90.0f,  0.0f,  0.0f,  0.0f, 5.5f, 100.0f },
    { "Subtle Polish",           120.0f, 70.0f, 50.0f,  70.0f,  0.0f,  0.0f,  0.0f, 5.5f, 100.0f },
    { "Robot",                     0.0f,  0.0f,  0.0f, 100.0f,  0.0f, -2.0f,  0.0f, 5.5f, 100.0f },
    { "Hard Tune + Vibrato",       0.0f,  0.0f,  0.0f, 100.0f,  0.0f,  0.0f, 35.0f, 5.5f, 100.0f },
    { "Pitched Down (Dark)",      15.0f, 20.0f,  0.0f, 100.0f, -4.0f, -2.5f,  0.0f, 5.5f, 100.0f },
    { "Chipmunk",                 15.0f, 20.0f,  0.0f, 100.0f,  7.0f,  4.0f,  0.0f, 5.5f, 100.0f },
    { "Double / Thicken (50% mix)", 5.0f, 0.0f,  0.0f, 100.0f,  0.0f,  0.3f,  0.0f, 5.5f,  50.0f },
};
constexpr int numPresets = (int) (sizeof (presets) / sizeof (presets[0]));
} // namespace

GhostTuneProcessor::GhostTuneProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "GhostTune", createLayout())
{
    heldMidi.fill (0);
}

juce::AudioProcessorValueTreeState::ParameterLayout GhostTuneProcessor::createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    auto pct = AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (juce::roundToInt (v)) + " %"; });

    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "key", 1 }, "Key", keyNames, 0));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "scale", 1 }, "Scale", scaleNames, 2));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { "voice", 1 }, "Input Type", voiceNames, 1));

    NormalisableRange<float> retuneRange (0.0f, 400.0f, 0.1f);
    retuneRange.setSkewForCentre (40.0f);
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "retune", 1 }, "Retune Speed", retuneRange, 8.0f,
        AudioParameterFloatAttributes().withLabel ("ms").withStringFromValueFunction ([] (float v, int) {
            return v < 0.5f ? String ("0 ms (hard)") : String (v, v < 10.0f ? 1 : 0) + " ms"; })));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "humanize", 1 }, "Humanize", NormalisableRange<float> (0, 100, 0.1f), 10.0f, pct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "flex", 1 }, "Flex Tune", NormalisableRange<float> (0, 100, 0.1f), 0.0f, pct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "amount", 1 }, "Correction Amount", NormalisableRange<float> (0, 100, 0.1f), 100.0f, pct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "transpose", 1 }, "Transpose", NormalisableRange<float> (-12, 12, 1), 0.0f,
        AudioParameterFloatAttributes().withLabel ("st").withStringFromValueFunction ([] (float v, int) {
            return (v > 0 ? "+" : "") + String (juce::roundToInt (v)) + " st"; })));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "formant", 1 }, "Formant", NormalisableRange<float> (-12, 12, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("st").withStringFromValueFunction ([] (float v, int) {
            return (v > 0 ? "+" : "") + String (v, 1) + " st"; })));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "vibdepth", 1 }, "Vibrato Depth", NormalisableRange<float> (0, 100, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("cents").withStringFromValueFunction ([] (float v, int) { return String (juce::roundToInt (v)) + " ct"; })));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "vibrate", 1 }, "Vibrato Rate", NormalisableRange<float> (1, 10, 0.01f), 5.5f,
        AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " Hz"; })));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "midi", 1 }, "MIDI Control", false));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Mix", NormalisableRange<float> (0, 100, 0.1f), 100.0f, pct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-24, 12, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; })));
    return { p.begin(), p.end() };
}

bool GhostTuneProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    const bool okIn = in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
    const bool okOut = out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
    return okIn && okOut;
}

void GhostTuneProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
    setLatencySamples (engine.getLatencySamples());
    mixSmooth.reset (sampleRate, 0.05);
    gainSmooth.reset (sampleRate, 0.05);
    mixSmooth.setCurrentAndTargetValue (apvts.getRawParameterValue ("mix")->load() / 100.0f);
    gainSmooth.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));
    heldMidi.fill (0);
}

std::array<bool, 12> GhostTuneProcessor::getAllowedNotes() const
{
    std::array<bool, 12> a {};
    const int key = (int) apvts.getRawParameterValue ("key")->load();
    const int scale = juce::jlimit (0, (int) scaleIntervals.size() - 1, (int) apvts.getRawParameterValue ("scale")->load());
    for (int iv : scaleIntervals[(size_t) scale])
        a[(size_t) ((key + iv) % 12)] = true;
    return a;
}

ghost::TuneSettings GhostTuneProcessor::readSettings()
{
    auto v = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    ghost::TuneSettings s;
    s.allowed = getAllowedNotes();
    s.retuneMs = v ("retune");
    s.humanize = v ("humanize") / 100.0f;
    s.flex = v ("flex") / 100.0f;
    s.amount = v ("amount") / 100.0f;
    s.transpose = std::round (v ("transpose"));
    s.formant = v ("formant");
    s.vibratoDepth = v ("vibdepth");
    s.vibratoRate = v ("vibrate");
    const int voice = juce::jlimit (0, 3, (int) v ("voice"));
    s.minHz = voiceMin[voice];
    s.maxHz = voiceMax[voice];
    if (v ("midi") > 0.5f)
    {
        for (int n = 0; n < 128; ++n)
            if (heldMidi[(size_t) n] > 0) { s.midiAllowed[(size_t) (n % 12)] = true; s.midiActive = true; }
    }
    midiControlling.store (s.midiActive);
    return s;
}

void GhostTuneProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn()) heldMidi[(size_t) m.getNoteNumber()]++;
        else if (m.isNoteOff()) heldMidi[(size_t) m.getNoteNumber()] = std::max (0, heldMidi[(size_t) m.getNoteNumber()] - 1);
        else if (m.isAllNotesOff() || m.isAllSoundOff()) heldMidi.fill (0);
    }
    midi.clear();

    engine.setSettings (readSettings());
    mixSmooth.setTargetValue (apvts.getRawParameterValue ("mix")->load() / 100.0f);
    gainSmooth.setTargetValue (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("output")->load()));

    const int numIn = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    const int n = buffer.getNumSamples();
    const float inScale = numIn > 1 ? 0.5f : 1.0f;

    for (int i = 0; i < n; ++i)
    {
        float x = 0.0f;
        for (int c = 0; c < numIn; ++c)
            x += buffer.getSample (c, i);
        x *= inScale;
        float wet, dry;
        engine.processSample (x, wet, dry);
        const float mx = mixSmooth.getNextValue();
        const float y = (dry * (1.0f - mx) + wet * mx) * gainSmooth.getNextValue();
        for (int c = 0; c < numOut; ++c)
            buffer.setSample (c, i, y);
    }
}

int GhostTuneProcessor::getNumPrograms() { return numPresets; }

const juce::String GhostTuneProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, numPresets) ? juce::String (presets[index].name) : juce::String();
}

void GhostTuneProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, numPresets)) return;
    currentProgram = index;
    const auto& p = presets[index];
    auto set = [this] (const char* id, float value) {
        if (auto* prm = apvts.getParameter (id))
            prm->setValueNotifyingHost (prm->convertTo0to1 (value));
    };
    set ("retune", p.retune);
    set ("humanize", p.humanize);
    set ("flex", p.flex);
    set ("amount", p.amount);
    set ("transpose", p.transpose);
    set ("formant", p.formant);
    set ("vibdepth", p.vibDepth);
    set ("vibrate", p.vibRate);
    set ("mix", p.mix);
}

void GhostTuneProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("program", currentProgram, nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void GhostTuneProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            currentProgram = tree.getProperty ("program", 0);
            apvts.replaceState (tree);
        }
}

juce::AudioProcessorEditor* GhostTuneProcessor::createEditor() { return new GhostTuneEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GhostTuneProcessor(); }
