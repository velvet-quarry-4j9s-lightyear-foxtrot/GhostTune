#include "PluginProcessor.h"
#include "PluginEditor.h"

GhostSynthProcessor::GhostSynthProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "GhostSynth", gs::createLayout())
{
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            params[rp->getParameterID().toStdString()] = apvts.getRawParameterValue (rp->getParameterID());
    builtin = gs::builtins();
    engine.ctx.builtin = builtin.get();
    loadFactoryPreset (0);
}

// =================================================================================================== presets
void GhostSynthProcessor::loadFactoryPreset (int index)
{
    const auto& all = gs::presets();
    if (! juce::isPositiveAndBelow (index, (int) all.size())) return;
    const auto& p = all[(size_t) index];
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm))
            rp->setValueNotifyingHost (rp->getDefaultValue());
    auto set = [this] (const juce::String& id, float value)
    {
        if (auto* rp = apvts.getParameter (id)) rp->setValueNotifyingHost (rp->convertTo0to1 (value));
        else jassertfalse;
    };
    for (auto& pv : p.values) set (pv.id, pv.v);
    int slot = 1;
    for (auto& m : p.mods)
    {
        if (slot > gs::kModSlots) break;
        const juce::String s = "m" + juce::String (slot++) + "_";
        set (s + "src", (float) m.src); set (s + "dst", (float) m.dst); set (s + "amt", m.amt);
    }
    presetName = p.name; presetCategory = p.category; macroNames = p.macros;
    factoryIndex = index;
    sendChangeMessage();
}

juce::File GhostSynthProcessor::userPresetDir()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("ptwn.ghst").getChildFile ("GhostSynth Presets");
}

juce::Array<juce::File> GhostSynthProcessor::userPresets() const
{
    auto files = userPresetDir().findChildFiles (juce::File::findFiles, false, "*.gspreset");
    files.sort();
    return files;
}

bool GhostSynthProcessor::saveUserPreset (const juce::String& name)
{
    auto dir = userPresetDir();
    dir.createDirectory();
    presetName = name; presetCategory = "User";
    auto x = stateXml();
    const bool ok = x->writeTo (dir.getChildFile (juce::File::createLegalFileName (name) + ".gspreset"));
    sendChangeMessage();
    return ok;
}

bool GhostSynthProcessor::loadUserPreset (const juce::File& f)
{
    auto x = juce::XmlDocument::parse (f);
    if (x == nullptr) return false;
    restoreXml (*x);
    presetCategory = "User";
    sendChangeMessage();
    return true;
}

// =================================================================================================== wavetables
const gs::Wavetable* GhostSynthProcessor::tableFor (int osc) const
{
    const int t = (int) apvts.getRawParameterValue (osc == 0 ? "a_table" : "b_table")->load();
    if (t < (int) builtin->size()) return &(*builtin)[(size_t) t];
    const juce::ScopedLock sl (tableLock);
    return imported[osc] ? imported[osc].get() : &(*builtin)[0];
}

bool GhostSynthProcessor::importWavetable (int osc, const juce::File& f, juce::String& error)
{
    auto t = gs::importTable (f, error);
    if (t == nullptr) return false;
    std::shared_ptr<gs::Wavetable> sp (t.release());
    {
        const juce::ScopedLock sl (tableLock);
        imported[osc] = sp;
    }
    {
        const juce::SpinLock::ScopedLockType l (audioTableLock);
        audioImported[osc] = sp;
    }
    if (auto* rp = apvts.getParameter (osc == 0 ? "a_table" : "b_table")) rp->setValueNotifyingHost (rp->convertTo0to1 ((float) builtin->size()));
    sendChangeMessage();
    return true;
}

// =================================================================================================== audio
void GhostSynthProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    sr = sampleRate;
    engine.prepare (sampleRate);
    fx.prepare (sampleRate, samplesPerBlock);
    keyboard.reset();
}

bool GhostSynthProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

gs::Patch GhostSynthProcessor::readPatch (double bpm)
{
    gs::Patch p;
    auto osc = [&] (gs::OscP& o, const std::string& n)
    {
        o.on = v (n + "_on") > 0.5f;
        o.table = (int) v (n + "_table");
        o.pos = v (n + "_pos");
        o.warp = (int) v (n + "_warp");
        o.warpAmt = v (n + "_warpamt");
        o.tune = 12.0f * v (n + "_oct") + v (n + "_semi") + v (n + "_fine") / 100.0f;
        o.level = v (n + "_level");
        o.pan = v (n + "_pan");
        o.uni = (int) v (n + "_uni");
        o.detune = v (n + "_detune");
        o.blend = v (n + "_blend");
        o.width = v (n + "_width");
    };
    osc (p.a, "a"); osc (p.b, "b");
    p.subOn = v ("sub_on") > 0.5f; p.subShape = (int) v ("sub_shape"); p.subOct = (int) v ("sub_oct"); p.subLevel = v ("sub_level");
    p.noiseOn = v ("noise_on") > 0.5f; p.noiseType = (int) v ("noise_type"); p.noiseLevel = v ("noise_level");
    p.fltOn = v ("flt_on") > 0.5f; p.fltType = (int) v ("flt_type"); p.cutoff = v ("flt_cutoff"); p.res = v ("flt_res");
    p.drive = v ("flt_drive"); p.key = v ("flt_key"); p.envAmt = v ("flt_env");
    for (int e = 0; e < 3; ++e)
    {
        const std::string id = "e" + std::to_string (e + 1) + "_";
        p.env[(size_t) e] = { v (id + "a"), v (id + "d"), v (id + "s"), v (id + "r") };
    }
    for (int l = 0; l < 2; ++l)
    {
        const std::string id = "l" + std::to_string (l + 1) + "_";
        auto& lp = p.lfo[(size_t) l];
        lp.shape = (int) v (id + "shape");
        lp.retrig = v (id + "retrig") > 0.5f;
        lp.rate = v (id + "sync") > 0.5f ? (float) (bpm / 60.0 / gs::divBeats ((int) v (id + "div"))) : v (id + "rate");
    }
    for (int s = 0; s < gs::kModSlots; ++s)
    {
        const std::string id = "m" + std::to_string (s + 1) + "_";
        p.mods[(size_t) s] = { (int) v (id + "src"), (int) v (id + "dst"), v (id + "amt") };
    }
    for (int m = 0; m < 4; ++m) p.macros[(size_t) m] = v ("macro" + std::to_string (m + 1));
    p.mono = v ("mono") > 0.5f; p.legato = v ("legato") > 0.5f; p.glide = v ("glide"); p.glideAlways = v ("glide_always") > 0.5f;
    p.bend = (int) v ("bend"); p.velSens = v ("vel_sens");
    return p;
}

gs::FxP GhostSynthProcessor::readFx (const gs::Engine& e)
{
    gs::FxP f;
    auto c01 = [] (float x) { return juce::jlimit (0.0f, 1.0f, x); };
    f.hyperOn = v ("hyper_on") > 0.5f; f.hyper = c01 (v ("hyper_amt") + e.fxMod (gs::dHyper));
    f.distOn = v ("dist_on") > 0.5f; f.distType = (int) v ("dist_type"); f.distDrive = c01 (v ("dist_drive") + e.fxMod (gs::dDist)); f.distMix = v ("dist_mix");
    f.chorusOn = v ("chorus_on") > 0.5f; f.chorusRate = v ("chorus_rate"); f.chorusDepth = v ("chorus_depth"); f.chorusMix = c01 (v ("chorus_mix") + e.fxMod (gs::dChorusMix));
    f.delayOn = v ("delay_on") > 0.5f; f.delayBeats = gs::divBeats ((int) v ("delay_div")); f.delayFb = v ("delay_fb");
    f.delayMix = c01 (v ("delay_mix") + e.fxMod (gs::dDelayMix)); f.ping = v ("delay_ping") > 0.5f; f.delayTone = v ("delay_tone");
    f.revOn = v ("rev_on") > 0.5f; f.revSize = v ("rev_size"); f.revDamp = v ("rev_damp"); f.revWidth = v ("rev_width"); f.revMix = c01 (v ("rev_mix") + e.fxMod (gs::dRevMix));
    f.eqOn = v ("eq_on") > 0.5f; f.eqLow = v ("eq_low"); f.eqHigh = v ("eq_high");
    f.master = v ("master");
    return f;
}

void GhostSynthProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    const int n = buffer.getNumSamples();
    buffer.clear();
    keyboard.processNextMidiBuffer (midi, 0, n, true);

    double bpm = 120;
    if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition()) if (auto b = pos->getBpm()) bpm = *b;

    {
        const juce::SpinLock::ScopedTryLockType l (audioTableLock);
        if (l.isLocked()) { engine.ctx.imported[0] = audioImported[0].get(); engine.ctx.imported[1] = audioImported[1].get(); }
    }
    engine.patch = readPatch (bpm);

    auto* L = buffer.getWritePointer (0);
    auto* R = buffer.getWritePointer (1);
    int cur = 0;
    for (const auto meta : midi)
    {
        const int at = juce::jlimit (0, n, meta.samplePosition);
        if (at > cur) { engine.render (L + cur, R + cur, at - cur); cur = at; }
        engine.handleMidi (meta.getMessage());
    }
    if (cur < n) engine.render (L + cur, R + cur, n - cur);
    midi.clear();

    fx.process (buffer, readFx (engine), bpm);
    voicesNow = engine.activeVoices();
    float pk = 0;
    for (int c = 0; c < 2; ++c) pk = std::max (pk, buffer.getMagnitude (c, 0, n));
    peak = std::max (peak.load(), pk);
}

// =================================================================================================== state
std::unique_ptr<juce::XmlElement> GhostSynthProcessor::stateXml()
{
    auto x = apvts.copyState().createXml();
    x->setAttribute ("presetName", presetName);
    x->setAttribute ("presetCategory", presetCategory);
    x->setAttribute ("factoryIndex", factoryIndex);
    x->setAttribute ("macroNames", macroNames.joinIntoString ("|"));
    const juce::ScopedLock sl (tableLock);
    for (int o = 0; o < 2; ++o)
    {
        if (! imported[o]) continue;
        auto* e = x->createNewChildElement ("ImportedTable");
        e->setAttribute ("osc", o);
        e->setAttribute ("name", imported[o]->name);
        juce::MemoryOutputStream mo;
        for (auto& fr : imported[o]->raw) for (float s : fr) mo.writeShort ((short) juce::jlimit (-32767, 32767, (int) std::round (s * 32767.0f)));
        e->setAttribute ("frames", (int) imported[o]->raw.size());
        e->setAttribute ("data", mo.getMemoryBlock().toBase64Encoding());
    }
    return x;
}

void GhostSynthProcessor::restoreXml (const juce::XmlElement& x)
{
    for (auto* e : x.getChildWithTagNameIterator ("ImportedTable"))
    {
        const int o = juce::jlimit (0, 1, e->getIntAttribute ("osc"));
        juce::MemoryBlock mb;
        mb.fromBase64Encoding (e->getStringAttribute ("data"));
        const int frames = e->getIntAttribute ("frames");
        if (frames <= 0 || (int) mb.getSize() < frames * gs::kFrameLen * 2) continue;
        juce::MemoryInputStream mi (mb, false);
        std::vector<std::vector<float>> raw ((size_t) frames, std::vector<float> ((size_t) gs::kFrameLen));
        for (auto& fr : raw) for (auto& s : fr) s = (float) mi.readShort() / 32767.0f;
        auto t = std::make_shared<gs::Wavetable>();
        t->build (e->getStringAttribute ("name"), raw, false);
        { const juce::ScopedLock sl (tableLock); imported[o] = t; }
        { const juce::SpinLock::ScopedLockType l (audioTableLock); audioImported[o] = t; }
    }
    auto copy = std::make_unique<juce::XmlElement> (x);
    copy->deleteAllChildElementsWithTagName ("ImportedTable");
    if (copy->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*copy));
    presetName = x.getStringAttribute ("presetName", "Init");
    presetCategory = x.getStringAttribute ("presetCategory", "Init");
    factoryIndex = x.getIntAttribute ("factoryIndex", 0);
    macroNames = juce::StringArray::fromTokens (x.getStringAttribute ("macroNames", "Tone|Shape|Space|Grit"), "|", "");
    while (macroNames.size() < 4) macroNames.add ("Macro " + juce::String (macroNames.size() + 1));
}

void GhostSynthProcessor::getStateInformation (juce::MemoryBlock& dest) { copyXmlToBinary (*stateXml(), dest); }

void GhostSynthProcessor::setStateInformation (const void* data, int size)
{
    if (auto x = getXmlFromBinary (data, size)) { restoreXml (*x); sendChangeMessage(); }
}

juce::AudioProcessorEditor* GhostSynthProcessor::createEditor() { return new GhostSynthEditor (*this); }
#ifndef GHOSTSYNTH_EMBEDDED   // GhostTheory compiles GhostSynth in for its sound design lab
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GhostSynthProcessor(); }
#endif
