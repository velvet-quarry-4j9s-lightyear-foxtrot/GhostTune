#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"

const juce::StringArray GhostTuneProcessor::keyNames { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
const juce::StringArray GhostTuneProcessor::scaleNames { "Chromatic", "Major", "Minor", "Harmonic Minor", "Major Pentatonic",
                                                         "Minor Pentatonic", "Blues", "Dorian", "Phrygian", "Mixolydian", "Lydian" };
const juce::StringArray GhostTuneProcessor::voiceNames { "Soprano / High", "Alto / Tenor", "Low Male", "Instrument" };
const juce::StringArray GhostTuneProcessor::delayNames { "1/32", "1/16", "1/8T", "1/8", "1/8D", "1/4T", "1/4", "1/4D", "1/2", "1 bar" };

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
    { 0, 2, 4, 6, 7, 9, 11 },
};
const float voiceMin[] = { 150.0f, 85.0f, 60.0f, 60.0f };
const float voiceMax[] = { 1100.0f, 700.0f, 420.0f, 1200.0f };

} // namespace

GhostTuneProcessor::GhostTuneProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "GhostTune", createLayout())
{
    heldMidi.fill (0);
    startTimerHz (2);
}

void GhostTuneProcessor::timerCallback()
{
    // GhostLink: copy key + scale from GhostChords when "Follow GhostChords" is on
    const bool on = apvts.getRawParameterValue ("link")->load() > 0.5f;
    if (! on) { linkStamp = 0; return; }
    ghostlink::State st;
    if (! ghostlink::readIfNew (st, linkStamp)) return;
    static const int map[] = { 1, 2, 7, 8, 10, 9, 3 }; // GhostChords scale -> GhostTune scale
    auto set = [this] (const char* id, int index)
    {
        if (auto* prm = dynamic_cast<juce::AudioParameterChoice*> (apvts.getParameter (id)))
            if (prm->getIndex() != index) prm->setValueNotifyingHost (prm->convertTo0to1 ((float) index));
    };
    set ("key", st.key);
    set ("scale", map[juce::jlimit (0, 6, st.scale)]);
    linkedText = keyNames[st.key] + " " + ghostlink::scaleNames()[st.scale];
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
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { "link", 1 }, "Follow GhostChords", false));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "mix", 1 }, "Mix", NormalisableRange<float> (0, 100, 0.1f), 100.0f, pct));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Output", NormalisableRange<float> (-24, 12, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction ([] (float v, int) { return String (v, 1) + " dB"; })));

    // ---------------------------------------------------------------- FX
    auto fl = [&p] (const char* id, const char* name, float lo, float hi, float def, std::function<String (float)> fmt, float centre = 0.0f) {
        NormalisableRange<float> r (lo, hi, 0.0f);
        if (centre > lo && centre < hi) r.setSkewForCentre (centre);
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
            AudioParameterFloatAttributes().withStringFromValueFunction ([fmt] (float v, int) { return fmt (v); })));
    };
    auto onoff = [&p] (const char* id, const char* name, bool def = false) {
        p.push_back (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def));
    };
    auto choice = [&p] (const char* id, const char* name, const StringArray& items, int def) {
        p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def));
    };
    auto fPct = [] (float v) { return String (juce::roundToInt (v)) + " %"; };
    auto fDb = [] (float v) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; };
    auto fHz = [] (float v) { return v >= 1000.0f ? String (v / 1000.0f, 1) + " kHz" : String (juce::roundToInt (v)) + " Hz"; };
    auto fMs = [] (float v) { return String (v, v < 10 ? 1 : 0) + " ms"; };
    auto fSt = [] (float v) { return (v > 0 ? "+" : "") + String (juce::roundToInt (v)); };
    auto fPan = [] (float v) { int i = juce::roundToInt (v); return i == 0 ? String ("C") : (i < 0 ? String (-i) + " L" : String (i) + " R"); };

    // harmony
    choice ("harm_mode", "Harmony Mode", { "Semitones", "Scale steps" }, 0);
    fl ("harm1_int", "Voice 1 Interval", -24, 24, 12, fSt);
    fl ("harm1_lvl", "Voice 1 Level", 0, 100, 0, fPct);
    fl ("harm1_pan", "Voice 1 Pan", -100, 100, -30, fPan);
    fl ("harm2_int", "Voice 2 Interval", -24, 24, -12, fSt);
    fl ("harm2_lvl", "Voice 2 Level", 0, 100, 0, fPct);
    fl ("harm2_pan", "Voice 2 Pan", -100, 100, 30, fPan);
    fl ("harm_formant", "Harmony Formant", -12, 12, 0, [] (float v) { return (v > 0 ? "+" : "") + String (v, 1) + " st"; });
    // doubler
    onoff ("dbl_on", "Doubler On");
    fl ("dbl_mix", "Doubler Mix", 0, 100, 30, fPct);
    fl ("dbl_detune", "Doubler Detune", 0, 100, 30, fPct);
    fl ("dbl_width", "Doubler Width", 0, 100, 100, fPct);
    // tone
    onoff ("eq_on", "EQ On");
    fl ("eq_hp", "Low Cut", 20, 600, 20, [fHz] (float v) { return v <= 21 ? String ("Off") : fHz (v); }, 120);
    fl ("eq_mud", "Mud (300 Hz)", -12, 6, 0, fDb);
    fl ("eq_presence", "Presence (3.5 kHz)", -12, 12, 0, fDb);
    fl ("eq_air", "Air (10 kHz)", -12, 12, 0, fDb);
    fl ("eq_lp", "High Cut", 2000, 20000, 20000, [fHz] (float v) { return v >= 19500 ? String ("Off") : fHz (v); }, 8000);
    fl ("deess", "De-Esser", 0, 100, 0, fPct);
    onoff ("comp_on", "Compressor On");
    fl ("comp_thresh", "Threshold", -60, 0, -18, fDb);
    fl ("comp_ratio", "Ratio", 1, 20, 3, [] (float v) { return String (v, 1) + ":1"; }, 4);
    fl ("comp_attack", "Attack", 0.1f, 100, 10, fMs, 10);
    fl ("comp_release", "Release", 10, 1000, 100, fMs, 120);
    fl ("comp_makeup", "Makeup", 0, 24, 0, fDb);
    // dirt
    onoff ("sat_on", "Saturation On");
    choice ("sat_type", "Saturation Type", { "Tape", "Tube", "Fuzz", "Hard Clip" }, 0);
    fl ("sat_drive", "Drive", 0, 36, 6, fDb);
    fl ("sat_mix", "Saturation Mix", 0, 100, 50, fPct);
    onoff ("lofi_on", "Lo-Fi On");
    fl ("lofi_bits", "Bit Depth", 2, 16, 12, [] (float v) { return String (juce::roundToInt (v)) + " bit"; });
    fl ("lofi_down", "Downsample", 1, 20, 1, [] (float v) { return String (juce::roundToInt (v)) + "x"; });
    fl ("lofi_crackle", "Crackle", 0, 100, 0, fPct);
    fl ("lofi_mix", "Lo-Fi Mix", 0, 100, 100, fPct);
    // fx
    onoff ("filt_on", "Filter On");
    choice ("filt_type", "Filter Type", { "Low-pass", "High-pass", "Band-pass", "Telephone" }, 0);
    fl ("filt_cutoff", "Cutoff", 20, 20000, 1000, fHz, 1000);
    fl ("filt_reso", "Resonance", 0.3f, 10, 0.7f, [] (float v) { return String (v, 2); }, 1.5f);
    fl ("filt_mix", "Filter Mix", 0, 100, 100, fPct);
    onoff ("glitch_on", "Glitch On");
    choice ("glitch_mode", "Glitch Mode", { "Stutter", "Chop", "Reverse" }, 0);
    choice ("glitch_rate", "Glitch Rate", { "1/4", "1/8", "1/16", "1/32" }, 2);
    fl ("glitch_chance", "Glitch Chance", 0, 100, 25, fPct);
    fl ("glitch_mix", "Glitch Mix", 0, 100, 100, fPct);
    fl ("width", "Stereo Width", 0, 200, 100, fPct);
    // space
    onoff ("delay_on", "Delay On");
    choice ("delay_time", "Delay Time", delayNames, 4);
    fl ("delay_fb", "Feedback", 0, 95, 30, fPct);
    fl ("delay_tone", "Delay Tone", 300, 18000, 5000, fHz, 4000);
    onoff ("delay_ping", "Ping-Pong");
    fl ("delay_mix", "Delay Amount", 0, 100, 20, fPct);
    onoff ("rev_on", "Reverb On");
    fl ("rev_size", "Size", 0, 100, 60, fPct);
    fl ("rev_damp", "Damping", 0, 100, 50, fPct);
    fl ("rev_predelay", "Pre-delay", 0, 250, 20, fMs);
    fl ("rev_tone", "Reverb Tone", 500, 18000, 8000, fHz, 5000);
    fl ("rev_width", "Reverb Width", 0, 100, 100, fPct);
    fl ("rev_mix", "Reverb Amount", 0, 100, 20, fPct);

    return { p.begin(), p.end() };
}

bool GhostTuneProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    const bool okIn = in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
    const bool okOut = out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
    return okIn && okOut;
}

void GhostTuneProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate);
    fx.prepare (sampleRate, juce::jmax (samplesPerBlock, 32));
    fxBuffer.setSize (2, juce::jmax (samplesPerBlock, 32));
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
    s.harmDiatonic = v ("harm_mode") > 0.5f;
    s.harm[0] = { v ("harm1_int"), v ("harm1_lvl") / 100.0f };
    s.harm[1] = { v ("harm2_int"), v ("harm2_lvl") / 100.0f };
    s.harmFormant = v ("harm_formant");
    midiControlling.store (s.midiActive);
    return s;
}

ghost::FxSettings GhostTuneProcessor::readFx()
{
    auto v = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    auto b = [&v] (const char* id) { return v (id) > 0.5f; };
    ghost::FxSettings f;
    f.dblOn = b ("dbl_on"); f.dblMix = v ("dbl_mix") / 100; f.dblDetune = v ("dbl_detune") / 100; f.dblWidth = v ("dbl_width") / 100;
    f.eqOn = b ("eq_on"); f.eqHp = v ("eq_hp"); f.eqMud = v ("eq_mud"); f.eqPresence = v ("eq_presence"); f.eqAir = v ("eq_air"); f.eqLp = v ("eq_lp");
    f.deess = v ("deess") / 100;
    f.compOn = b ("comp_on"); f.compThresh = v ("comp_thresh"); f.compRatio = v ("comp_ratio"); f.compAttack = v ("comp_attack");
    f.compRelease = v ("comp_release"); f.compMakeup = v ("comp_makeup");
    f.satOn = b ("sat_on"); f.satType = (int) v ("sat_type"); f.satDrive = v ("sat_drive"); f.satMix = v ("sat_mix") / 100;
    f.lofiOn = b ("lofi_on"); f.lofiBits = v ("lofi_bits"); f.lofiDown = v ("lofi_down"); f.lofiCrackle = v ("lofi_crackle") / 100; f.lofiMix = v ("lofi_mix") / 100;
    f.filtOn = b ("filt_on"); f.filtType = (int) v ("filt_type"); f.filtCutoff = v ("filt_cutoff"); f.filtReso = v ("filt_reso"); f.filtMix = v ("filt_mix") / 100;
    f.glitchOn = b ("glitch_on"); f.glitchMode = (int) v ("glitch_mode"); f.glitchRate = (int) v ("glitch_rate");
    f.glitchChance = v ("glitch_chance") / 100; f.glitchMix = v ("glitch_mix") / 100;
    f.delayOn = b ("delay_on"); f.delayTime = (int) v ("delay_time"); f.delayFeedback = v ("delay_fb") / 100; f.delayTone = v ("delay_tone");
    f.delayPing = b ("delay_ping"); f.delayMix = v ("delay_mix") / 100;
    f.revOn = b ("rev_on"); f.revSize = v ("rev_size") / 100; f.revDamp = v ("rev_damp") / 100; f.revPredelay = v ("rev_predelay");
    f.revTone = v ("rev_tone"); f.revWidth = v ("rev_width") / 100; f.revMix = v ("rev_mix") / 100;
    f.width = v ("width") / 100;
    return f;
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
    if (fxBuffer.getNumSamples() < n) fxBuffer.setSize (2, n, false, false, true);

    auto pan = [] (float p, float& gl, float& gr) {
        const float a = (juce::jlimit (-1.0f, 1.0f, p) + 1.0f) * juce::MathConstants<float>::pi / 4.0f;
        gl = std::cos (a) * 1.41421356f; gr = std::sin (a) * 1.41421356f;
    };
    float p1l, p1r, p2l, p2r;
    pan (apvts.getRawParameterValue ("harm1_pan")->load() / 100.0f, p1l, p1r);
    pan (apvts.getRawParameterValue ("harm2_pan")->load() / 100.0f, p2l, p2r);

    float* L = fxBuffer.getWritePointer (0);
    float* R = fxBuffer.getWritePointer (1);
    for (int i = 0; i < n; ++i)
    {
        float x = 0.0f;
        for (int c = 0; c < numIn; ++c)
            x += buffer.getSample (c, i);
        x *= inScale;
        ghost::TuneOutput o;
        engine.processSample (x, o);
        const float mx = mixSmooth.getNextValue();
        const float main = o.dry * (1.0f - mx) + o.wet * mx;
        L[i] = main + o.h1 * p1l + o.h2 * p2l;
        R[i] = main + o.h1 * p1r + o.h2 * p2r;
    }

    double bpm = 120.0, ppq = 0.0;
    bool playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto q = pos->getPpqPosition()) ppq = *q;
            playing = pos->getIsPlaying();
        }
    juce::AudioBuffer<float> view (fxBuffer.getArrayOfWritePointers(), 2, n);
    fx.process (view, readFx(), bpm, playing, ppq);

    for (int i = 0; i < n; ++i)
    {
        const float g = gainSmooth.getNextValue();
        L[i] = juce::jlimit (-4.0f, 4.0f, L[i] * g);   // guard against runaway settings
        R[i] = juce::jlimit (-4.0f, 4.0f, R[i] * g);
    }
    if (numOut >= 2)
    {
        buffer.copyFrom (0, 0, fxBuffer, 0, 0, n);
        buffer.copyFrom (1, 0, fxBuffer, 1, 0, n);
        for (int c = 2; c < numOut; ++c) buffer.clear (c, 0, n);
    }
    else if (numOut == 1)
    {
        for (int i = 0; i < n; ++i) buffer.setSample (0, i, 0.5f * (L[i] + R[i]));
    }
}

int GhostTuneProcessor::getNumPrograms() { return (int) ghostpresets::all().size(); }

const juce::String GhostTuneProcessor::getProgramName (int index)
{
    const auto& list = ghostpresets::all();
    if (! juce::isPositiveAndBelow (index, (int) list.size())) return {};
    return juce::String (list[(size_t) index].category) + " / " + list[(size_t) index].name;
}

void GhostTuneProcessor::setCurrentProgram (int index)
{
    const auto& list = ghostpresets::all();
    if (! juce::isPositiveAndBelow (index, (int) list.size())) return;
    currentProgram = index;
    static const juce::StringArray keep { "key", "scale", "voice", "midi", "link" };
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (prm))
            if (! keep.contains (r->getParameterID()))
                r->setValueNotifyingHost (r->getDefaultValue());
    for (const auto& [id, value] : list[(size_t) index].values)
        if (auto* r = apvts.getParameter (id))
            r->setValueNotifyingHost (r->convertTo0to1 (value));
        else
            jassertfalse; // typo in a preset parameter id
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
