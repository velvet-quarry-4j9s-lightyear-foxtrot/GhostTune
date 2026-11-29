#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Beatbox.h"
#include "Notes.h"
#include "Pitch.h"

namespace gdb
{
inline const juce::StringArray modeNames { "NOTES", "CHORDS", "BEATBOX" };
inline const juce::StringArray rangeNames { "Low voice (50-500 Hz)", "Mid voice (70-800 Hz)", "High voice (100-1200 Hz)", "Whistle (300-2500 Hz)" };
inline void rangeHz (int i, float& lo, float& hi) { static const float r[4][2] = { { 50, 500 }, { 70, 800 }, { 100, 1200 }, { 300, 2500 } }; lo = r[juce::jlimit (0, 3, i)][0]; hi = r[juce::jlimit (0, 3, i)][1]; }
inline const juce::StringArray soundNames { "Keys", "Pad", "Pluck", "Bass", "Lead", "Off (MIDI only)" };
inline const juce::StringArray quantNames { "Off", "1/32", "1/16", "1/8", "1/4" };
inline double quantBeats (int i) { static const double q[] = { 0, 0.125, 0.25, 0.5, 1.0 }; return q[juce::jlimit (0, 4, i)]; }
inline const juce::StringArray keyNames { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto fl = [&] (const String& id, const String& name, float lo, float hi, float def, float centre = -1, const String& lab = {})
    {
        NormalisableRange<float> r (lo, hi); if (centre > 0) r.setSkewForCentre (centre);
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def, AudioParameterFloatAttributes().withLabel (lab)));
    };
    auto ch = [&] (const String& id, const String& name, const StringArray& c, int def) { p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, c, def)); };
    auto bo = [&] (const String& id, const String& name, bool def) { p.push_back (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def)); };
    auto in = [&] (const String& id, const String& name, int lo, int hi, int def) { p.push_back (std::make_unique<AudioParameterInt> (ParameterID { id, 1 }, name, lo, hi, def)); };

    ch ("mode", "Mode", modeNames, 0);
    // key
    ch ("key", "Key", keyNames, 9);
    ch ("scale", "Scale", scaleNames(), 1);
    bo ("lock", "Snap To Key", true);
    bo ("follow", "Follow GhostChords", false);
    // notes
    ch ("range", "Voice Range", rangeNames, 1);
    fl ("gate", "Input Threshold", -70, -10, -45, -1, "dB");
    fl ("stability", "Stability", 0, 1, 0.5f);
    fl ("speed", "Speed vs Accuracy", 10, 120, 25, 40, "ms");
    in ("octave", "Octave", -3, 3, 0);
    in ("transpose", "Transpose", -12, 12, 0);
    fl ("vel_sens", "Velocity Sensitivity", 0, 1, 0.7f);
    bo ("bend", "Pitch Bend", false);
    in ("bend_range", "Bend Range", 1, 12, 2);
    bo ("legato", "Legato", false);
    // chords
    ch ("chord_type", "Chord Type", chordTypeNames(), 0);
    ch ("voicing", "Voicing", StringArray { "Smooth (auto)", "Root position", "Open", "Wide (bass + top)" }, 0);
    in ("chord_oct", "Chord Octave", -2, 2, 0);
    ch ("bass", "Bass Note", StringArray { "Off", "1 octave down", "2 octaves down" }, 1);
    fl ("strum", "Strum", 0, 150, 0, 40, "ms");
    ch ("strum_dir", "Strum Direction", StringArray { "Up", "Down" }, 0);
    bo ("melody_top", "Sung Note On Top", false);
    for (int d = 1; d <= 7; ++d) ch ("deg" + String (d), "Degree " + String (d) + " Chord", paletteNames(), 0);
    // beatbox
    fl ("bb_sens", "Beatbox Sensitivity", 0, 1, 0.55f);
    for (int s = 0; s < kSlots; ++s) in ("bb_note" + String (s), slotNames()[s].toLowerCase() + " note", 0, 127, slotDefaultNote (s));
    // expression
    bo ("cc_expr", "Volume To CC", false);
    in ("cc_expr_num", "Volume CC", 1, 127, 11);
    bo ("cc_vowel", "Vowel To CC", false);
    in ("cc_vowel_num", "Vowel CC", 1, 127, 74);
    in ("midi_ch", "MIDI Channel", 1, 16, 1);
    // monitor
    ch ("sound", "Monitor Sound", soundNames, 0);
    fl ("monitor_vol", "Monitor Volume", -40, 6, -6, -1, "dB");
    fl ("dry", "Hear My Voice", 0, 1, 0);
    ch ("quant", "Take Quantize", quantNames, 0);
    return { p.begin(), p.end() };
}
} // namespace gdb
