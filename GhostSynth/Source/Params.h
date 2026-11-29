#pragma once
// GhostSynth parameter list (IDs, ranges, choice lists).
#include <juce_audio_processors/juce_audio_processors.h>
#include "Wavetables.h"

namespace gs
{
inline juce::StringArray tableChoices() { auto a = builtinNames(); a.add ("Imported (WAV)"); return a; }
inline const juce::StringArray warpNames { "Off", "Sync", "Bend", "PWM", "Mirror", "FM (other osc)" };
inline const juce::StringArray subShapes { "Sine", "Triangle", "Square" };
inline const juce::StringArray noiseTypes { "White", "Pink", "Vinyl crackle" };
inline const juce::StringArray filterTypes { "Low-pass 12", "Low-pass 24", "High-pass 12", "High-pass 24", "Band-pass", "Notch", "Dirty LP" };
inline const juce::StringArray lfoShapes { "Sine", "Triangle", "Saw up", "Saw down", "Square", "Random steps", "Random smooth" };
inline const juce::StringArray divNames { "4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/4 dot", "1/4 trip", "1/8", "1/8 dot", "1/8 trip", "1/16", "1/16 trip", "1/32" };
inline double divBeats (int i) { static const double b[] = { 16, 8, 4, 2, 1, 1.5, 2.0 / 3, 0.5, 0.75, 1.0 / 3, 0.25, 1.0 / 6, 0.125 }; return b[juce::jlimit (0, 12, i)]; }
inline const juce::StringArray modSources { "None", "Env 2", "Env 3", "LFO 1", "LFO 2", "Velocity", "Mod wheel", "Macro 1", "Macro 2", "Macro 3", "Macro 4", "Note (key)", "Random" };
inline const juce::StringArray modDests { "None", "A Position", "B Position", "A Warp", "B Warp", "A Pitch", "B Pitch", "Pitch (all)", "A Level", "B Level",
                                          "Sub Level", "Noise Level", "Cutoff", "Resonance", "Filter Drive", "A Detune", "B Detune", "Pan", "Volume",
                                          "LFO 1 Rate", "LFO 2 Rate", "Dist Drive", "Delay Mix", "Reverb Mix", "Chorus Mix", "Hyper Amount" };
enum Dest { dNone = 0, dAPos, dBPos, dAWarp, dBWarp, dAPitch, dBPitch, dPitch, dALevel, dBLevel, dSubLevel, dNoiseLevel, dCutoff, dRes, dDrive,
            dADetune, dBDetune, dPan, dAmp, dL1Rate, dL2Rate, dDist, dDelayMix, dRevMix, dChorusMix, dHyper, dCount };
inline const juce::StringArray distTypes { "Tube", "Hard clip", "Wavefold", "Bitcrush", "Downsample" };
constexpr int kModSlots = 8;

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto fl = [&] (const String& id, const String& name, float lo, float hi, float def, float skewCentre = -1, const String& suffix = {})
    {
        NormalisableRange<float> r (lo, hi);
        if (skewCentre > 0) r.setSkewForCentre (skewCentre);
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def, AudioParameterFloatAttributes().withLabel (suffix)));
    };
    auto in = [&] (const String& id, const String& name, int lo, int hi, int def) { p.push_back (std::make_unique<AudioParameterInt> (ParameterID { id, 1 }, name, lo, hi, def)); };
    auto ch = [&] (const String& id, const String& name, const StringArray& items, int def) { p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def)); };
    auto bo = [&] (const String& id, const String& name, bool def) { p.push_back (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def)); };

    for (auto o : { String ("a"), String ("b") })
    {
        const String N = o.toUpperCase() + " ";
        bo (o + "_on", N + "On", o == "a");
        ch (o + "_table", N + "Wavetable", tableChoices(), 0);
        fl (o + "_pos", N + "Position", 0, 1, o == "a" ? 0.66f : 0.0f);
        ch (o + "_warp", N + "Warp", warpNames, 0);
        fl (o + "_warpamt", N + "Warp Amount", 0, 1, 0);
        in (o + "_oct", N + "Octave", -3, 3, 0);
        in (o + "_semi", N + "Semi", -12, 12, 0);
        fl (o + "_fine", N + "Fine", -100, 100, 0, -1, "ct");
        fl (o + "_level", N + "Level", 0, 1, 0.75f);
        fl (o + "_pan", N + "Pan", -1, 1, 0);
        in (o + "_uni", N + "Unison", 1, 8, 1);
        fl (o + "_detune", N + "Detune", 0, 1, 0.2f);
        fl (o + "_blend", N + "Unison Blend", 0, 1, 0.75f);
        fl (o + "_width", N + "Unison Width", 0, 1, 0.8f);
    }
    bo ("sub_on", "Sub On", false); ch ("sub_shape", "Sub Shape", subShapes, 0); in ("sub_oct", "Sub Octave", -2, -1, -1); fl ("sub_level", "Sub Level", 0, 1, 0.6f);
    bo ("noise_on", "Noise On", false); ch ("noise_type", "Noise Type", noiseTypes, 0); fl ("noise_level", "Noise Level", 0, 1, 0.2f);

    bo ("flt_on", "Filter On", true);
    ch ("flt_type", "Filter Type", filterTypes, 1);
    fl ("flt_cutoff", "Cutoff", 20, 20000, 20000, 1000, "Hz");
    fl ("flt_res", "Resonance", 0, 1, 0.1f);
    fl ("flt_drive", "Filter Drive", 0, 1, 0);
    fl ("flt_key", "Key Track", 0, 1, 0);
    fl ("flt_env", "Filter Env", -1, 1, 0);

    for (int e = 1; e <= 3; ++e)
    {
        const String id = "e" + String (e) + "_", N = "Env " + String (e) + " ";
        fl (id + "a", N + "Attack", 0.0005f, 10, e == 1 ? 0.003f : 0.002f, 0.4f, "s");
        fl (id + "d", N + "Decay", 0.001f, 10, e == 1 ? 0.6f : 0.4f, 0.6f, "s");
        fl (id + "s", N + "Sustain", 0, 1, e == 1 ? 0.8f : 0.0f);
        fl (id + "r", N + "Release", 0.001f, 12, e == 1 ? 0.25f : 0.3f, 0.6f, "s");
    }
    for (int l = 1; l <= 2; ++l)
    {
        const String id = "l" + String (l) + "_", N = "LFO " + String (l) + " ";
        ch (id + "shape", N + "Shape", lfoShapes, 0);
        fl (id + "rate", N + "Rate", 0.01f, 30, 2, 2, "Hz");
        bo (id + "sync", N + "Sync", false);
        ch (id + "div", N + "Division", divNames, 4);
        bo (id + "retrig", N + "Retrigger", true);
    }
    for (int s = 1; s <= kModSlots; ++s)
    {
        const String id = "m" + String (s) + "_", N = "Mod " + String (s) + " ";
        ch (id + "src", N + "Source", modSources, 0);
        ch (id + "dst", N + "Destination", modDests, 0);
        fl (id + "amt", N + "Amount", -1, 1, 0);
    }
    for (int m = 1; m <= 4; ++m) fl ("macro" + String (m), "Macro " + String (m), 0, 1, 0);

    bo ("mono", "Mono", false); bo ("legato", "Legato", true);
    fl ("glide", "Glide", 0, 2, 0, 0.25f, "s"); bo ("glide_always", "Glide Always", false);
    in ("bend", "Pitch Bend Range", 0, 24, 2);
    fl ("vel_sens", "Velocity Sensitivity", 0, 1, 0.6f);
    fl ("master", "Master Volume", -36, 12, -3, -1, "dB");

    bo ("hyper_on", "Hyper On", false); fl ("hyper_amt", "Hyper Amount", 0, 1, 0.4f);
    bo ("dist_on", "Distortion On", false); ch ("dist_type", "Distortion Type", distTypes, 0); fl ("dist_drive", "Dist Drive", 0, 1, 0.3f); fl ("dist_mix", "Dist Mix", 0, 1, 1);
    bo ("chorus_on", "Chorus On", false); fl ("chorus_rate", "Chorus Rate", 0.05f, 5, 0.6f, 0.8f, "Hz"); fl ("chorus_depth", "Chorus Depth", 0, 1, 0.4f); fl ("chorus_mix", "Chorus Mix", 0, 1, 0.4f);
    bo ("delay_on", "Delay On", false); ch ("delay_div", "Delay Time", divNames, 8); fl ("delay_fb", "Delay Feedback", 0, 0.95f, 0.35f);
    fl ("delay_mix", "Delay Mix", 0, 1, 0.2f); bo ("delay_ping", "Ping-pong", true); fl ("delay_tone", "Delay Tone", 500, 20000, 6000, 3000, "Hz");
    bo ("rev_on", "Reverb On", false); fl ("rev_size", "Reverb Size", 0, 1, 0.6f); fl ("rev_damp", "Reverb Damping", 0, 1, 0.5f);
    fl ("rev_width", "Reverb Width", 0, 1, 1); fl ("rev_mix", "Reverb Mix", 0, 1, 0.25f);
    bo ("eq_on", "EQ On", false); fl ("eq_low", "EQ Low", -12, 12, 0, -1, "dB"); fl ("eq_high", "EQ High", -12, 12, 0, -1, "dB");
    return { p.begin(), p.end() };
}
} // namespace gs
