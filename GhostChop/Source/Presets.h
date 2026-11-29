#pragma once
// GhostChop presets: chop settings + slice treatment + FX + the chop pattern that suits them.
#include <juce_core/juce_core.h>
#include <vector>

namespace gch
{
enum SliceOp { opNone = 0, opReverseEveryOther, opReverseAll, opRandomFlips, opBrakeLast, opOctaveUpEveryFourth };

struct ChopPreset
{
    const char* name;
    const char* blurb;
    std::vector<std::pair<const char*, float>> values; // param id -> real value
    SliceOp op;
    int pattern; // index into patternNames()
};

inline const std::vector<ChopPreset>& chopPresets()
{
    // grid index: 3 = 1/16, 4 = 1/8 trip, 6 = 1/8, 9 = 1/4, 10 = 1/2, 11 = 1 bar
    static const std::vector<ChopPreset> p = {
        { "Clean Chop", "Straight 1/4 chops, matched to your BPM, no colour", { }, opNone, 0 },
        { "Boom Bap Flip", "1/8 chops, dusty vinyl, warm tape, flipped groove", { { "grid", 6 }, { "crackle", 0.3f }, { "wow", 0.15f }, { "flt_type", 1 }, { "flt_cutoff", 6500 },
            { "tape", 0.35f }, { "eq_low", 2 } }, opNone, 2 },
        { "Soul Chop (chipmunk)", "Sped up to your tempo on the record (pitch rides with it), cut on the transients", { { "mode", 2 }, { "chop_mode", 1 }, { "sens", 0.55f },
            { "tape", 0.25f }, { "rev_mix", 0.12f } }, opNone, 1 },
        { "Lo-fi Tape", "Bit-crushed, wobbly tape, soft top end", { { "flt_type", 1 }, { "flt_cutoff", 3800 }, { "lofi_bits", 10 }, { "lofi_down", 0.25f }, { "wow", 0.35f },
            { "crackle", 0.4f }, { "hiss", 0.4f }, { "tape", 0.4f } }, opNone, 1 },
        { "Slowed + Reverb", "Half-speed vinyl (pitch drops, still on your grid) with a big wash", { { "mode", 2 }, { "speed", 0 }, { "rev_mix", 0.45f }, { "rev_size", 0.88f },
            { "flt_type", 1 }, { "flt_cutoff", 9000 } }, opNone, 0 },
        { "Plugg Chop", "1/8 chops, airy reverb + dotted delay", { { "grid", 6 }, { "flt_type", 2 }, { "flt_cutoff", 160 }, { "rev_mix", 0.3f }, { "delay_mix", 0.25f }, { "delay_div", 3 } },
            opNone, 3 },
        { "Drill Flip", "Triplet chops, every other slice reversed, 1/4 delay", { { "grid", 4 }, { "delay_mix", 0.18f }, { "delay_div", 5 }, { "rev_mix", 0.15f }, { "width", 1.25f } },
            opReverseEveryOther, 1 },
        { "Trap Loop", "Bar-long chops, wide and glossy", { { "grid", 11 }, { "rev_mix", 0.2f }, { "width", 1.3f }, { "tape", 0.2f }, { "eq_high", 2 } }, opNone, 0 },
        { "Stutter Glitch", "Tiny 1/16 chops, crushed, stutter pattern", { { "grid", 3 }, { "lofi_down", 0.3f }, { "lofi_bits", 9 }, { "stutter_rate", 5 } }, opRandomFlips, 4 },
        { "Vaporwave", "Half-speed, wobbly, dreamy", { { "mode", 2 }, { "speed", 0 }, { "wow", 0.3f }, { "rev_mix", 0.5f }, { "flt_type", 1 }, { "flt_cutoff", 7000 },
            { "width", 1.4f } }, opNone, 0 },
        { "Telephone", "Thin, crunchy phone line", { { "flt_type", 3 }, { "flt_cutoff", 1300 }, { "flt_res", 0.35f }, { "lofi_bits", 8 }, { "tape", 0.5f } }, opNone, 1 },
        { "Underwater", "Muffled and far away", { { "flt_type", 1 }, { "flt_cutoff", 600 }, { "flt_res", 0.4f }, { "rev_mix", 0.4f }, { "wow", 0.15f } }, opNone, 0 },
        { "Dusty Vinyl", "Heavy crackle and hiss, gentle wow", { { "crackle", 0.65f }, { "hiss", 0.5f }, { "wow", 0.2f }, { "flt_type", 1 }, { "flt_cutoff", 8000 }, { "tape", 0.2f } },
            opNone, 2 },
        { "Reverse Dream", "Every slice reversed into reverb + delay", { { "rev_mix", 0.5f }, { "rev_size", 0.8f }, { "delay_mix", 0.3f }, { "delay_div", 5 } }, opReverseAll, 0 },
        { "Half-time Drag", "Stretched to half speed, same pitch", { { "speed", 0 }, { "rev_mix", 0.3f }, { "tape", 0.2f } }, opNone, 6 },
        { "Radio", "Band-limited AM radio crunch", { { "flt_type", 3 }, { "flt_cutoff", 2200 }, { "flt_res", 0.2f }, { "tape", 0.45f }, { "crackle", 0.15f }, { "hiss", 0.3f } },
            opNone, 0 },
        { "Hyperpop Crush", "Shredded bits, wide, bright", { { "lofi_bits", 6 }, { "lofi_down", 0.45f }, { "tape", 0.6f }, { "flt_type", 2 }, { "flt_cutoff", 220 }, { "width", 1.5f },
            { "eq_high", 3 } }, opRandomFlips, 7 },
        { "Turntable Brakes", "Every 4th chop stops like a turntable", { { "grid", 9 }, { "crackle", 0.2f }, { "tape", 0.2f } }, opBrakeLast, 1 },
        { "Octave Chops", "Every 4th slice jumps an octave", { { "grid", 6 }, { "rev_mix", 0.18f } }, opOctaveUpEveryFourth, 3 },
    };
    return p;
}

/** Output trim so every preset comes out at about the same loudness (measured by the test harness). */
inline float presetGain (const juce::String& name)
{
    static const std::vector<std::pair<const char*, float>> g {
        { "Clean Chop", 0.0f },
        { "Boom Bap Flip", -1.4f },
        { "Soul Chop (chipmunk)", -3.7f },
        { "Lo-fi Tape", -0.4f },
        { "Slowed + Reverb", -8.4f },
        { "Plugg Chop", 1.3f },
        { "Drill Flip", -4.7f },
        { "Trap Loop", -2.8f },
        { "Stutter Glitch", 0.2f },
        { "Vaporwave", -7.2f },
        { "Telephone", 9.7f },
        { "Underwater", -4.6f },
        { "Dusty Vinyl", 1.7f },
        { "Reverse Dream", -5.8f },
        { "Half-time Drag", -3.5f },
        { "Radio", 12.0f },
        { "Hyperpop Crush", 3.1f },
        { "Turntable Brakes", 1.7f },
        { "Octave Chops", -4.2f },
    };
    for (auto& x : g) if (name == x.first) return x.second;
    return 0.0f;
}
} // namespace gch
