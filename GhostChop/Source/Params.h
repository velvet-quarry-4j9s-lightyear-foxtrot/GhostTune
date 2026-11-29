#pragma once
// GhostChop parameters (automatable in FL) and their choice lists.
#include <juce_audio_processors/juce_audio_processors.h>

namespace gch
{
inline const juce::StringArray modeNames { "Stretch - Beats", "Stretch - Tonal", "Repitch (vinyl)" };
inline const juce::StringArray speedNames { "1/2x  half-time", "3/4x", "1x", "1.5x", "2x  double-time" };
inline double speedValue (int i) { static const double s[] = { 0.5, 0.75, 1.0, 1.5, 2.0 }; return s[juce::jlimit (0, 4, i)]; }
inline const juce::StringArray chopModes { "Grid", "Transients", "Equal slices", "Manual" };
inline const juce::StringArray gridNames { "1/64", "1/32", "1/16 trip", "1/16", "1/8 trip", "1/16 dot", "1/8", "1/4 trip", "1/8 dot", "1/4", "1/2", "1 bar", "2 bars", "4 bars" };
inline double gridBeats (int i) { static const double b[] = { 0.0625, 0.125, 1.0 / 6, 0.25, 1.0 / 3, 0.375, 0.5, 2.0 / 3, 0.75, 1, 2, 4, 8, 16 }; return b[juce::jlimit (0, 13, i)]; }
inline const juce::StringArray stutterNames { "1/4", "1/8", "1/8 trip", "1/16", "1/16 trip", "1/32" };
inline double stutterBeats (int i) { static const double b[] = { 1, 0.5, 1.0 / 3, 0.25, 1.0 / 6, 0.125 }; return b[juce::jlimit (0, 5, i)]; }
inline const juce::StringArray divNames { "1/16", "1/8 trip", "1/8", "1/8 dot", "1/4 trip", "1/4", "1/4 dot", "1/2", "1 bar" };
inline double divBeats (int i) { static const double b[] = { 0.25, 1.0 / 3, 0.5, 0.75, 2.0 / 3, 1, 1.5, 2, 4 }; return b[juce::jlimit (0, 8, i)]; }
inline const juce::StringArray filterNames { "Off", "Low-pass", "High-pass", "Band-pass" };
inline const juce::StringArray keyNames { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto fl = [&] (const String& id, const String& name, float lo, float hi, float def, float centre = -1, const String& lab = {})
    {
        NormalisableRange<float> r (lo, hi);
        if (centre > 0) r.setSkewForCentre (centre);
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def, AudioParameterFloatAttributes().withLabel (lab)));
    };
    auto ch = [&] (const String& id, const String& name, const StringArray& c, int def) { p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, c, def)); };
    auto bo = [&] (const String& id, const String& name, bool def) { p.push_back (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def)); };
    auto in = [&] (const String& id, const String& name, int lo, int hi, int def) { p.push_back (std::make_unique<AudioParameterInt> (ParameterID { id, 1 }, name, lo, hi, def)); };

    // time + pitch
    bo ("match_bpm", "Match BPM", true);
    ch ("mode", "Stretch Mode", modeNames, 0);
    ch ("speed", "Speed", speedNames, 2);
    in ("pitch", "Pitch", -24, 24, 0);
    fl ("fine", "Fine Tune", -100, 100, 0, -1, "ct");
    bo ("reverse_all", "Reverse Whole Sample", false);
    fl ("trim_start", "Trim Start", 0, 1, 0);
    fl ("trim_end", "Trim End", 0, 1, 1);
    // chopping
    ch ("chop_mode", "Chop Mode", chopModes, 0);
    ch ("grid", "Chop Grid", gridNames, 9);
    fl ("sens", "Transient Sensitivity", 0, 1, 0.5f);
    in ("slices", "Equal Slices", 2, 64, 16);
    fl ("offset", "Grid Offset", 0, 1, 0);
    bo ("snap", "Snap To Zero", true);
    fl ("min_len", "Min Slice Length", 20, 1000, 60, 150, "ms");
    // playback
    in ("root", "First Pad Note", 0, 100, 60);
    ch ("poly", "Voice Mode", StringArray { "Mono (chop cuts)", "Poly (layer)" }, 0);
    ch ("trigger", "Trigger Mode", StringArray { "One-shot", "Gate (hold)" }, 0);
    fl ("vel", "Velocity Sensitivity", 0, 1, 0.4f);
    // performance (automate these in FL to hit them anywhere in the song)
    bo ("tape_stop", "Tape Stop", false);
    bo ("spin_back", "Spin Back", false);
    bo ("stutter", "Stutter", false);
    ch ("stutter_rate", "Stutter Rate", stutterNames, 3);
    fl ("brake_time", "Tape Stop Time", 0.05f, 4, 0.8f, 0.7f, "s");
    fl ("spinup_time", "Spin-up Time", 0.02f, 2, 0.3f, 0.3f, "s");
    // FX
    ch ("flt_type", "Filter", filterNames, 0);
    fl ("flt_cutoff", "Filter Cutoff", 20, 20000, 20000, 1000, "Hz");
    fl ("flt_res", "Filter Resonance", 0, 1, 0.15f);
    fl ("lofi_bits", "Bit Depth", 4, 16, 16, -1, "bit");
    fl ("lofi_down", "Downsample", 0, 1, 0);
    fl ("lofi_mix", "Lo-fi Mix", 0, 1, 1);
    fl ("tape", "Tape Saturation", 0, 1, 0);
    fl ("crackle", "Vinyl Crackle", 0, 1, 0);
    fl ("wow", "Wow + Flutter", 0, 1, 0);
    fl ("hiss", "Hiss", 0, 1, 0);
    fl ("delay_mix", "Delay Mix", 0, 1, 0);
    ch ("delay_div", "Delay Time", divNames, 3);
    fl ("delay_fb", "Delay Feedback", 0, 0.95f, 0.35f);
    bo ("delay_ping", "Ping-pong", true);
    fl ("rev_mix", "Reverb Mix", 0, 1, 0);
    fl ("rev_size", "Reverb Size", 0, 1, 0.6f);
    fl ("rev_damp", "Reverb Damping", 0, 1, 0.5f);
    fl ("width", "Stereo Width", 0, 2, 1);
    fl ("eq_low", "Low EQ", -12, 12, 0, -1, "dB");
    fl ("eq_high", "High EQ", -12, 12, 0, -1, "dB");
    fl ("out_gain", "Output", -24, 12, 0, -1, "dB");
    return { p.begin(), p.end() };
}
} // namespace gch
