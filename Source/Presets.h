#pragma once
#include <vector>
#include <utility>

/** Factory presets. Each one starts from the default settings (every effect off) and then
    applies the values listed, so a preset only lists what it changes.
    Key, Scale, Input Type and MIDI Control are never touched by presets.

    Values are in real units (ms, %, dB, Hz, semitones). Choices use their index:
      sat_type     0 Tape  1 Tube  2 Fuzz  3 Hard Clip
      filt_type    0 Low-pass  1 High-pass  2 Band-pass  3 Telephone
      glitch_mode  0 Stutter  1 Chop  2 Reverse        glitch_rate 0 1/4  1 1/8  2 1/16  3 1/32
      delay_time   0 1/32 1 1/16 2 1/8T 3 1/8 4 1/8D 5 1/4T 6 1/4 7 1/4D 8 1/2 9 1 bar
      harm_mode    0 Semitones  1 Scale steps
    Artist names describe the general vibe these settings are going for. They are not affiliated with the artists. */
namespace ghostpresets
{
struct Preset
{
    const char* category;
    const char* name;
    std::vector<std::pair<const char*, float>> values;
};

inline const char* const categories[] = {
    "Tune", "Rap & Trap", "Melodic & Emo", "Hyperpop & Alt", "R&B & Pop", "Lo-fi & Vintage", "Creative FX", "ptwn.ghst."
};

// shorthand blocks reused below
#define GT_HARD     { "retune", 0 }, { "humanize", 0 }, { "flex", 0 }, { "amount", 100 }
#define GT_VOCALEQ  { "eq_on", 1 }, { "eq_hp", 100 }, { "eq_mud", -2 }, { "eq_presence", 1.5f }, { "eq_air", 2 }
#define GT_COMP(t, r) { "comp_on", 1 }, { "comp_thresh", t }, { "comp_ratio", r }, { "comp_attack", 8 }, { "comp_release", 100 }, { "comp_makeup", 3 }

inline const std::vector<Preset>& all()
{
    static const std::vector<Preset> list = {
        // ------------------------------------------------------------------ TUNE
        { "Tune", "Hard Tune (T-Pain style)", { GT_HARD } },
        { "Tune", "Melodic Trap", { { "retune", 8 }, { "humanize", 10 } } },
        { "Tune", "Modern Pop", { { "retune", 25 }, { "humanize", 30 }, { "flex", 15 } } },
        { "Tune", "Natural", { { "retune", 60 }, { "humanize", 50 }, { "flex", 30 }, { "amount", 90 } } },
        { "Tune", "Subtle Polish", { { "retune", 120 }, { "humanize", 70 }, { "flex", 50 }, { "amount", 70 } } },
        { "Tune", "Hard Tune + Vibrato", { GT_HARD, { "vibdepth", 35 }, { "vibrate", 5.5f } } },
        { "Tune", "Robot", { GT_HARD, { "formant", -2 } } },
        { "Tune", "Pitched Down (Dark)", { { "retune", 15 }, { "humanize", 20 }, { "transpose", -4 }, { "formant", -2.5f } } },
        { "Tune", "Chipmunk", { { "retune", 15 }, { "humanize", 20 }, { "transpose", 7 }, { "formant", 4 } } },
        { "Tune", "Double / Thicken", { { "retune", 5 }, { "formant", 0.3f }, { "mix", 50 } } },

        // ------------------------------------------------------------- RAP & TRAP
        { "Rap & Trap", "Clean Rap Vocal", { { "retune", 30 }, { "humanize", 30 }, { "flex", 20 }, GT_VOCALEQ, GT_COMP (-20, 4),
            { "deess", 40 }, { "rev_on", 1 }, { "rev_size", 35 }, { "rev_damp", 60 }, { "rev_mix", 8 } } },
        { "Rap & Trap", "Rap Double (tight)", { { "retune", 20 }, GT_VOCALEQ, GT_COMP (-20, 4),
            { "dbl_on", 1 }, { "dbl_mix", 45 }, { "dbl_detune", 15 }, { "dbl_width", 80 } } },
        { "Rap & Trap", "Astro Hard (Travis Scott-style)", { GT_HARD, { "eq_on", 1 }, { "eq_hp", 120 }, { "eq_mud", -3 }, { "eq_presence", 2 }, { "eq_air", 2 },
            GT_COMP (-20, 4), { "sat_on", 1 }, { "sat_type", 0 }, { "sat_drive", 8 }, { "sat_mix", 40 },
            { "dbl_on", 1 }, { "dbl_mix", 30 }, { "dbl_detune", 40 },
            { "delay_on", 1 }, { "delay_time", 7 }, { "delay_fb", 35 }, { "delay_tone", 4000 }, { "delay_ping", 1 }, { "delay_mix", 22 },
            { "rev_on", 1 }, { "rev_size", 80 }, { "rev_damp", 60 }, { "rev_predelay", 30 }, { "rev_tone", 6000 }, { "rev_mix", 30 } } },
        { "Rap & Trap", "Dark Mumble (Future-style)", { GT_HARD, { "formant", -1 }, { "eq_on", 1 }, { "eq_hp", 110 }, { "eq_mud", -2 }, { "eq_presence", 1 }, { "eq_lp", 9000 },
            GT_COMP (-22, 4), { "sat_on", 1 }, { "sat_type", 1 }, { "sat_drive", 12 }, { "sat_mix", 50 },
            { "delay_on", 1 }, { "delay_time", 4 }, { "delay_fb", 25 }, { "delay_tone", 3500 }, { "delay_mix", 15 },
            { "rev_on", 1 }, { "rev_size", 60 }, { "rev_damp", 70 }, { "rev_tone", 4000 }, { "rev_mix", 18 } } },
        { "Rap & Trap", "Baby Voice (Carti-style)", { GT_HARD, { "formant", 3 }, { "eq_on", 1 }, { "eq_hp", 200 }, { "eq_presence", 3 }, { "eq_air", 3 },
            { "sat_on", 1 }, { "sat_type", 2 }, { "sat_drive", 18 }, { "sat_mix", 35 }, { "dbl_on", 1 }, { "dbl_mix", 20 },
            { "delay_on", 1 }, { "delay_time", 3 }, { "delay_fb", 20 }, { "delay_mix", 10 },
            { "rev_on", 1 }, { "rev_size", 40 }, { "rev_mix", 15 } } },
        { "Rap & Trap", "Rage Distort (Yeat-style)", { GT_HARD, { "eq_on", 1 }, { "eq_hp", 150 }, { "eq_presence", 3 },
            { "sat_on", 1 }, { "sat_type", 3 }, { "sat_drive", 22 }, { "sat_mix", 60 },
            { "harm1_int", -12 }, { "harm1_lvl", 35 }, { "harm1_pan", 0 },
            { "delay_on", 1 }, { "delay_time", 6 }, { "delay_fb", 30 }, { "delay_mix", 18 },
            { "rev_on", 1 }, { "rev_size", 70 }, { "rev_mix", 25 } } },
        { "Rap & Trap", "Smooth Late Night (Drake-style)", { { "retune", 35 }, { "humanize", 40 }, { "flex", 15 }, { "amount", 95 },
            { "eq_on", 1 }, { "eq_hp", 100 }, { "eq_mud", -2 }, { "eq_presence", 1.5f }, { "eq_air", 1 }, { "eq_lp", 14000 },
            { "comp_on", 1 }, { "comp_thresh", -22 }, { "comp_ratio", 3 }, { "comp_attack", 10 }, { "comp_release", 120 }, { "comp_makeup", 3 },
            { "sat_on", 1 }, { "sat_type", 0 }, { "sat_drive", 4 }, { "sat_mix", 25 },
            { "delay_on", 1 }, { "delay_time", 6 }, { "delay_fb", 20 }, { "delay_tone", 3000 }, { "delay_mix", 10 },
            { "rev_on", 1 }, { "rev_size", 55 }, { "rev_damp", 70 }, { "rev_predelay", 25 }, { "rev_tone", 5000 }, { "rev_mix", 14 } } },
        { "Rap & Trap", "Ad-libs (wide + delayed)", { { "retune", 15 }, { "eq_on", 1 }, { "eq_hp", 250 }, { "eq_lp", 8000 }, GT_COMP (-20, 4),
            { "delay_on", 1 }, { "delay_time", 4 }, { "delay_fb", 30 }, { "delay_ping", 1 }, { "delay_mix", 25 },
            { "rev_on", 1 }, { "rev_size", 50 }, { "rev_mix", 20 }, { "width", 150 } } },
        { "Rap & Trap", "Ad-lib Telephone", { { "retune", 15 }, { "filt_on", 1 }, { "filt_type", 3 }, { "filt_mix", 100 },
            { "sat_on", 1 }, { "sat_type", 1 }, { "sat_drive", 8 }, { "sat_mix", 50 },
            { "delay_on", 1 }, { "delay_time", 3 }, { "delay_fb", 25 }, { "delay_mix", 20 } } },
        { "Rap & Trap", "Melodic Rap (Juice WRLD-style)", { { "retune", 10 }, { "humanize", 15 }, GT_VOCALEQ, GT_COMP (-20, 4),
            { "sat_on", 1 }, { "sat_type", 0 }, { "sat_drive", 6 }, { "sat_mix", 35 }, { "dbl_on", 1 }, { "dbl_mix", 25 },
            { "delay_on", 1 }, { "delay_time", 6 }, { "delay_fb", 30 }, { "delay_mix", 18 },
            { "rev_on", 1 }, { "rev_size", 70 }, { "rev_mix", 22 } } },
        { "Rap & Trap", "Heartbreak Robot (808s-era Kanye-style)", { GT_HARD, { "formant", -1.5f }, { "sat_on", 1 }, { "sat_type", 1 }, { "sat_drive", 6 }, { "sat_mix", 40 },
            { "delay_on", 1 }, { "delay_time", 6 }, { "delay_fb", 25 }, { "delay_mix", 15 },
            { "rev_on", 1 }, { "rev_size", 80 }, { "rev_damp", 40 }, { "rev_mix", 30 } } },

        // --------------------------------------------------------- MELODIC & EMO
        { "Melodic & Emo", "Emo Lo-fi (Lil Peep-style)", { { "retune", 12 }, { "humanize", 10 },
            { "eq_on", 1 }, { "eq_hp", 140 }, { "eq_mud", -2 }, { "eq_presence", 1 }, { "eq_lp", 9000 },
            { "sat_on", 1 }, { "sat_type", 0 }, { "sat_drive", 10 }, { "sat_mix", 45 },
            { "dbl_on", 1 }, { "dbl_mix", 35 }, { "dbl_detune", 30 },
            { "lofi_on", 1 }, { "lofi_bits", 12 }, { "lofi_crackle", 10 }, { "lofi_mix", 30 },
            { "delay_on", 1 }, { "delay_time", 6 }, { "delay_fb", 35 }, { "delay_tone", 3500 }, { "delay_mix", 22 },
            { "rev_on", 1 }, { "rev_size", 85 }, { "rev_damp", 65 }, { "rev_predelay", 20 }, { "rev_tone", 5000 }, { "rev_mix", 35 } } },
        { "Melodic & Emo", "Sad Boy Cathedral", { { "output", -2 }, { "retune", 15 }, { "humanize", 20 }, { "eq_on", 1 }, { "eq_hp", 150 }, { "eq_lp", 10000 },
            { "delay_on", 1 }, { "delay_time", 8 }, { "delay_fb", 40 }, { "delay_tone", 3000 }, { "delay_mix", 20 },
            { "rev_on", 1 }, { "rev_size", 95 }, { "rev_damp", 60 }, { "rev_predelay", 40 }, { "rev_tone", 5000 }, { "rev_mix", 45 } } },
        { "Melodic & Emo", "Ethereal Haunt (Quadeca-style)", { { "retune", 40 }, { "humanize", 50 }, { "flex", 25 },
            { "harm1_int", -12 }, { "harm1_lvl", 25 }, { "harm1_pan", -20 }, { "harm2_int", 12 }, { "harm2_lvl", 12 }, { "harm2_pan", 20 },
            { "eq_on", 1 }, { "eq_hp", 100 }, { "eq_air", 3 }, { "eq_lp", 15000 }, GT_COMP (-22, 3),
            { "sat_on", 1 }, { "sat_type", 0 }, { "sat_drive", 4 }, { "sat_mix", 25 },
            { "delay_on", 1 }, { "delay_time", 7 }, { "delay_fb", 40 }, { "delay_tone", 4500 }, { "delay_ping", 1 }, { "delay_mix", 22 },
            { "rev_on", 1 }, { "rev_size", 92 }, { "rev_damp", 50 }, { "rev_predelay", 40 }, { "rev_tone", 8000 }, { "rev_mix", 40 } } },
        { "Melodic & Emo", "Quadeca Rap (dry + present)", { { "retune", 30 }, { "humanize", 30 }, { "eq_on", 1 }, { "eq_hp", 90 }, { "eq_presence", 2 }, { "eq_air", 1 },
            GT_COMP (-20, 3), { "sat_on", 1 }, { "sat_type", 0 }, { "sat_drive", 5 }, { "sat_mix", 30 },
            { "rev_on", 1 }, { "rev_size", 30 }, { "rev_mix", 10 } } },
        { "Melodic & Emo", "Indie Choir Stack (Bon Iver-style)", { { "output", -2 }, GT_HARD, { "harm_mode", 1 },
            { "harm1_int", 2 }, { "harm1_lvl", 60 }, { "harm1_pan", -50 }, { "harm2_int", 4 }, { "harm2_lvl", 50 }, { "harm2_pan", 50 },
            { "dbl_on", 1 }, { "dbl_mix", 20 }, { "rev_on", 1 }, { "rev_size", 75 }, { "rev_mix", 30 } } },
        { "Melodic & Emo", "Hum Layers (Kid Cudi-style)", { { "output", -2 }, { "retune", 20 }, { "humanize", 30 },
            { "harm1_int", -12 }, { "harm1_lvl", 40 }, { "harm1_pan", 0 }, { "dbl_on", 1 }, { "dbl_mix", 30 },
            { "eq_on", 1 }, { "eq_hp", 90 }, { "eq_lp", 10000 }, { "rev_on", 1 }, { "rev_size", 60 }, { "rev_mix", 30 } } },
        { "Melodic & Emo", "Night Drive (The Weeknd-style)", { { "retune", 25 }, { "humanize", 35 },
            { "harm1_int", 12 }, { "harm1_lvl", 15 }, { "dbl_on", 1 }, { "dbl_mix", 25 }, GT_VOCALEQ, GT_COMP (-20, 3),
            { "delay_on", 1 }, { "delay_time", 4 }, { "delay_fb", 35 }, { "delay_ping", 1 }, { "delay_mix", 20 },
            { "rev_on", 1 }, { "rev_size", 80 }, { "rev_tone", 7000 }, { "rev_mix", 30 } } },
        { "Melodic & Emo", "Drain Angel (Bladee-style)", { GT_HARD, { "formant", 1 },
            { "dbl_on", 1 }, { "dbl_mix", 50 }, { "dbl_detune", 60 },
            { "eq_on", 1 }, { "eq_hp", 200 }, { "eq_presence", 2 }, { "eq_air", 4 },
            { "delay_on", 1 }, { "delay_time", 3 }, { "delay_fb", 25 }, { "delay_mix", 15 },
            { "rev_on", 1 }, { "rev_size", 85 }, { "rev_tone", 9000 }, { "rev_mix", 35 } } },

        // -------------------------------------------------------- HYPERPOP & ALT
        { "Hyperpop & Alt", "Glitch Pop (brakence-style)", { GT_HARD,
            { "harm1_int", 12 }, { "harm1_lvl", 30 }, { "harm1_pan", -25 }, { "harm2_int", -12 }, { "harm2_lvl", 20 }, { "harm2_pan", 25 },
            { "sat_on", 1 }, { "sat_type", 3 }, { "sat_drive", 14 }, { "sat_mix", 45 }, { "dbl_on", 1 }, { "dbl_mix", 30 },
            { "glitch_on", 1 }, { "glitch_mode", 0 }, { "glitch_rate", 2 }, { "glitch_chance", 15 }, { "glitch_mix", 100 },
            { "eq_on", 1 }, { "eq_hp", 160 }, { "eq_presence", 3 }, { "eq_air", 3 },
            { "delay_on", 1 }, { "delay_time", 1 }, { "delay_fb", 20 }, { "delay_mix", 12 },
            { "rev_on", 1 }, { "rev_size", 50 }, { "rev_mix", 15 }, { "width", 140 } } },
        { "Hyperpop & Alt", "Blown-out Crunch (brakence-style)", { GT_HARD, { "sat_on", 1 }, { "sat_type", 2 }, { "sat_drive", 24 }, { "sat_mix", 55 },
            { "lofi_on", 1 }, { "lofi_bits", 8 }, { "lofi_down", 2 }, { "lofi_mix", 25 },
            { "glitch_on", 1 }, { "glitch_mode", 0 }, { "glitch_rate", 2 }, { "glitch_chance", 20 },
            { "eq_on", 1 }, { "eq_hp", 180 }, { "eq_presence", 2 }, { "rev_on", 1 }, { "rev_size", 40 }, { "rev_mix", 12 } } },
        { "Hyperpop & Alt", "Chipmunk Chaos (100 gecs-style)", { GT_HARD, { "transpose", 7 }, { "formant", 5 },
            { "sat_on", 1 }, { "sat_type", 2 }, { "sat_drive", 20 }, { "sat_mix", 50 },
            { "lofi_on", 1 }, { "lofi_bits", 6 }, { "lofi_down", 4 }, { "lofi_mix", 35 },
            { "glitch_on", 1 }, { "glitch_mode", 0 }, { "glitch_rate", 3 }, { "glitch_chance", 25 },
            { "rev_on", 1 }, { "rev_size", 40 }, { "rev_mix", 15 } } },
        { "Hyperpop & Alt", "Nightcore", { { "retune", 5 }, { "transpose", 4 }, { "formant", 3 }, { "eq_on", 1 }, { "eq_air", 3 },
            { "rev_on", 1 }, { "rev_size", 50 }, { "rev_mix", 20 } } },
        { "Hyperpop & Alt", "Digicore Bright", { GT_HARD, { "eq_on", 1 }, { "eq_hp", 180 }, { "eq_presence", 3 }, { "eq_air", 5 },
            { "sat_on", 1 }, { "sat_type", 0 }, { "sat_drive", 8 }, { "sat_mix", 40 }, { "dbl_on", 1 }, { "dbl_mix", 40 },
            { "delay_on", 1 }, { "delay_time", 3 }, { "delay_fb", 20 }, { "delay_mix", 15 },
            { "rev_on", 1 }, { "rev_size", 50 }, { "rev_mix", 20 } } },
        { "Hyperpop & Alt", "Octave Stack", { GT_HARD, { "harm1_int", 12 }, { "harm1_lvl", 45 }, { "harm1_pan", -30 },
            { "harm2_int", -12 }, { "harm2_lvl", 45 }, { "harm2_pan", 30 } } },
        { "Hyperpop & Alt", "Stutter 1/32", { { "retune", 5 }, { "glitch_on", 1 }, { "glitch_mode", 0 }, { "glitch_rate", 3 }, { "glitch_chance", 35 } } },
        { "Hyperpop & Alt", "Reverse Glitch", { { "retune", 5 }, { "glitch_on", 1 }, { "glitch_mode", 2 }, { "glitch_rate", 1 }, { "glitch_chance", 25 },
            { "rev_on", 1 }, { "rev_size", 60 }, { "rev_mix", 20 } } },

        // ------------------------------------------------------------- R&B & POP
        { "R&B & Pop", "Silky R&B", { { "retune", 30 }, { "humanize", 40 }, { "eq_on", 1 }, { "eq_hp", 90 }, { "eq_mud", -2 }, { "eq_air", 3 },
            GT_COMP (-20, 3), { "deess", 35 }, { "dbl_on", 1 }, { "dbl_mix", 15 },
            { "delay_on", 1 }, { "delay_time", 6 }, { "delay_fb", 20 }, { "delay_mix", 10 },
            { "rev_on", 1 }, { "rev_size", 55 }, { "rev_mix", 18 } } },
        { "R&B & Pop", "Modern Pop Polish", { { "retune", 25 }, { "humanize", 30 }, { "flex", 15 }, { "eq_on", 1 }, { "eq_hp", 100 }, { "eq_presence", 2 }, { "eq_air", 3 },
            GT_COMP (-18, 4), { "deess", 40 }, { "delay_on", 1 }, { "delay_time", 3 }, { "delay_fb", 15 }, { "delay_mix", 8 },
            { "rev_on", 1 }, { "rev_size", 45 }, { "rev_mix", 12 } } },
        { "R&B & Pop", "Whisper Close (Billie Eilish-style)", { { "output", 5 }, { "retune", 40 }, { "humanize", 50 }, { "flex", 30 },
            { "eq_on", 1 }, { "eq_hp", 90 }, { "eq_mud", -1 }, { "eq_presence", 1 }, { "eq_air", 2 }, { "eq_lp", 12000 },
            { "comp_on", 1 }, { "comp_thresh", -28 }, { "comp_ratio", 5 }, { "comp_attack", 5 }, { "comp_release", 80 }, { "comp_makeup", 6 },
            { "deess", 50 }, { "dbl_on", 1 }, { "dbl_mix", 15 }, { "dbl_detune", 10 },
            { "rev_on", 1 }, { "rev_size", 25 }, { "rev_damp", 70 }, { "rev_mix", 10 } } },
        { "R&B & Pop", "Pitched Hook (Frank Ocean-style)", { { "retune", 15 }, { "transpose", 5 }, { "formant", 4 },
            { "sat_on", 1 }, { "sat_type", 0 }, { "sat_drive", 5 }, { "sat_mix", 30 }, { "rev_on", 1 }, { "rev_size", 60 }, { "rev_mix", 20 } } },
        { "R&B & Pop", "Ballad Hall", { { "retune", 50 }, { "humanize", 60 }, { "flex", 25 }, GT_VOCALEQ, GT_COMP (-20, 3),
            { "rev_on", 1 }, { "rev_size", 90 }, { "rev_predelay", 50 }, { "rev_mix", 35 } } },
        { "R&B & Pop", "Radio-Ready Lead", { { "retune", 20 }, { "humanize", 25 }, GT_VOCALEQ,
            { "comp_on", 1 }, { "comp_thresh", -18 }, { "comp_ratio", 4 }, { "comp_attack", 5 }, { "comp_release", 80 }, { "comp_makeup", 4 },
            { "deess", 40 }, { "sat_on", 1 }, { "sat_type", 0 }, { "sat_drive", 5 }, { "sat_mix", 25 },
            { "rev_on", 1 }, { "rev_size", 35 }, { "rev_mix", 10 } } },
        { "R&B & Pop", "Harmony Thirds", { { "retune", 15 }, { "harm_mode", 1 }, { "harm1_int", 2 }, { "harm1_lvl", 45 }, { "harm1_pan", -40 },
            { "harm2_int", -3 }, { "harm2_lvl", 35 }, { "harm2_pan", 40 }, { "rev_on", 1 }, { "rev_size", 50 }, { "rev_mix", 15 } } },

        // ------------------------------------------------------- LO-FI & VINTAGE
        { "Lo-fi & Vintage", "Lo-fi Tape", { { "retune", 20 }, { "sat_on", 1 }, { "sat_type", 0 }, { "sat_drive", 12 }, { "sat_mix", 60 },
            { "lofi_on", 1 }, { "lofi_bits", 12 }, { "lofi_down", 2 }, { "lofi_crackle", 25 }, { "lofi_mix", 50 },
            { "eq_on", 1 }, { "eq_hp", 200 }, { "eq_lp", 7000 }, { "rev_on", 1 }, { "rev_size", 35 }, { "rev_mix", 12 } } },
        { "Lo-fi & Vintage", "Vintage Radio", { { "output", 6 }, { "retune", 20 }, { "filt_on", 1 }, { "filt_type", 2 }, { "filt_cutoff", 1500 }, { "filt_reso", 0.8f },
            { "sat_on", 1 }, { "sat_type", 1 }, { "sat_drive", 14 }, { "sat_mix", 60 }, { "lofi_on", 1 }, { "lofi_crackle", 30 }, { "lofi_mix", 100 } } },
        { "Lo-fi & Vintage", "Telephone", { { "retune", 20 }, { "filt_on", 1 }, { "filt_type", 3 }, { "sat_on", 1 }, { "sat_drive", 10 }, { "sat_mix", 40 } } },
        { "Lo-fi & Vintage", "Walkie-Talkie", { { "retune", 20 }, { "filt_on", 1 }, { "filt_type", 3 },
            { "lofi_on", 1 }, { "lofi_bits", 6 }, { "lofi_down", 6 }, { "lofi_mix", 70 }, { "sat_on", 1 }, { "sat_type", 2 }, { "sat_drive", 18 }, { "sat_mix", 60 } } },
        { "Lo-fi & Vintage", "Slowed + Reverb", { { "retune", 30 }, { "humanize", 30 }, { "transpose", -2 }, { "formant", -1 },
            { "eq_on", 1 }, { "eq_lp", 9000 }, { "rev_on", 1 }, { "rev_size", 95 }, { "rev_damp", 60 }, { "rev_mix", 45 } } },
        { "Lo-fi & Vintage", "Vinyl Soul", { { "retune", 40 }, { "humanize", 40 }, { "sat_on", 1 }, { "sat_type", 1 }, { "sat_drive", 8 }, { "sat_mix", 50 },
            { "lofi_on", 1 }, { "lofi_bits", 14 }, { "lofi_crackle", 35 }, { "lofi_mix", 100 }, { "eq_on", 1 }, { "eq_lp", 10000 },
            { "rev_on", 1 }, { "rev_size", 50 }, { "rev_mix", 18 } } },
        { "Lo-fi & Vintage", "Cassette Demo", { { "retune", 25 }, { "sat_on", 1 }, { "sat_type", 0 }, { "sat_drive", 14 }, { "sat_mix", 60 },
            { "lofi_on", 1 }, { "lofi_bits", 10 }, { "lofi_down", 2 }, { "lofi_crackle", 15 }, { "lofi_mix", 60 },
            { "eq_on", 1 }, { "eq_hp", 150 }, { "eq_lp", 8000 } } },

        // ----------------------------------------------------------- CREATIVE FX
        { "Creative FX", "Demon", { GT_HARD, { "transpose", -12 }, { "formant", -4 }, { "sat_on", 1 }, { "sat_type", 1 }, { "sat_drive", 10 }, { "sat_mix", 50 },
            { "rev_on", 1 }, { "rev_size", 70 }, { "rev_mix", 30 } } },
        { "Creative FX", "Alien", { { "output", 6 }, GT_HARD, { "transpose", 3 }, { "formant", -5 }, { "dbl_on", 1 }, { "dbl_mix", 50 }, { "dbl_detune", 80 },
            { "filt_on", 1 }, { "filt_type", 2 }, { "filt_cutoff", 2000 }, { "filt_reso", 3 }, { "filt_mix", 50 }, { "rev_on", 1 }, { "rev_size", 60 }, { "rev_mix", 25 } } },
        { "Creative FX", "Megaphone", { { "output", 6 }, { "retune", 20 }, { "filt_on", 1 }, { "filt_type", 2 }, { "filt_cutoff", 1800 }, { "filt_reso", 1.2f },
            { "sat_on", 1 }, { "sat_type", 3 }, { "sat_drive", 22 }, { "sat_mix", 80 }, { "eq_on", 1 }, { "eq_hp", 400 } } },
        { "Creative FX", "Underwater", { { "retune", 20 }, { "filt_on", 1 }, { "filt_type", 0 }, { "filt_cutoff", 600 }, { "filt_reso", 0.9f },
            { "dbl_on", 1 }, { "dbl_mix", 40 }, { "dbl_detune", 70 }, { "rev_on", 1 }, { "rev_size", 70 }, { "rev_mix", 40 } } },
        { "Creative FX", "Ghost Whisper", { { "retune", 30 }, { "harm1_int", 12 }, { "harm1_lvl", 30 }, { "filt_on", 1 }, { "filt_type", 1 }, { "filt_cutoff", 600 },
            { "dbl_on", 1 }, { "dbl_mix", 40 }, { "dbl_detune", 70 },
            { "delay_on", 1 }, { "delay_time", 7 }, { "delay_fb", 50 }, { "delay_ping", 1 }, { "delay_mix", 30 },
            { "rev_on", 1 }, { "rev_size", 95 }, { "rev_mix", 55 } } },
        { "Creative FX", "Huge Space", { { "output", -3 }, { "retune", 20 }, { "delay_on", 1 }, { "delay_time", 8 }, { "delay_fb", 45 }, { "delay_mix", 25 },
            { "rev_on", 1 }, { "rev_size", 98 }, { "rev_predelay", 60 }, { "rev_mix", 50 } } },
        { "Creative FX", "Slapback", { { "retune", 20 }, { "delay_on", 1 }, { "delay_time", 1 }, { "delay_fb", 0 }, { "delay_tone", 6000 }, { "delay_mix", 25 } } },
        { "Creative FX", "Ping-Pong Dreams", { { "retune", 20 }, { "delay_on", 1 }, { "delay_time", 4 }, { "delay_fb", 50 }, { "delay_ping", 1 }, { "delay_mix", 30 },
            { "rev_on", 1 }, { "rev_size", 60 }, { "rev_mix", 15 } } },
        { "Creative FX", "Chorus Wide", { { "retune", 20 }, { "dbl_on", 1 }, { "dbl_mix", 60 }, { "dbl_detune", 70 }, { "dbl_width", 100 }, { "width", 140 } } },
        { "Creative FX", "Chopped Gate", { { "output", 2 }, { "retune", 10 }, { "glitch_on", 1 }, { "glitch_mode", 1 }, { "glitch_rate", 2 }, { "glitch_chance", 100 } } },

        // ------------------------------------------------------------ PTWN.GHST.
        // built from the idowhatever FL template: HP 110, -3 dB @ 300, 4:1 comp, PLATE + dotted-1/8 delay, dark DROWN verb, top rolled off
        { "ptwn.ghst.", "PTOWN GHOST Lead", { { "retune", 8 }, { "humanize", 10 },
            { "eq_on", 1 }, { "eq_hp", 110 }, { "eq_mud", -3 }, { "eq_air", 1 }, { "eq_lp", 15000 }, { "deess", 40 },
            { "comp_on", 1 }, { "comp_thresh", -22 }, { "comp_ratio", 4 }, { "comp_attack", 5 }, { "comp_release", 80 }, { "comp_makeup", 4 },
            { "delay_on", 1 }, { "delay_time", 4 }, { "delay_fb", 25 }, { "delay_tone", 5000 }, { "delay_ping", 1 }, { "delay_mix", 10 },
            { "rev_on", 1 }, { "rev_size", 45 }, { "rev_damp", 55 }, { "rev_predelay", 20 }, { "rev_tone", 6000 }, { "rev_mix", 12 } } },
        { "ptwn.ghst.", "PTOWN GHOST Ad-libs", { { "retune", 8 }, { "eq_on", 1 }, { "eq_hp", 200 }, { "eq_mud", -3 }, { "eq_lp", 12000 }, { "deess", 40 },
            GT_COMP (-22, 4), { "delay_on", 1 }, { "delay_time", 4 }, { "delay_fb", 25 }, { "delay_ping", 1 }, { "delay_mix", 25 },
            { "rev_on", 1 }, { "rev_size", 45 }, { "rev_mix", 15 }, { "width", 150 } } },
        { "ptwn.ghst.", "PTOWN GHOST Drown", { { "output", -2 }, { "retune", 8 }, { "eq_on", 1 }, { "eq_hp", 140 }, { "eq_lp", 14000 }, { "dbl_on", 1 }, { "dbl_mix", 20 },
            { "rev_on", 1 }, { "rev_size", 92 }, { "rev_damp", 75 }, { "rev_predelay", 45 }, { "rev_tone", 3500 }, { "rev_mix", 40 } } },
        { "ptwn.ghst.", "PTOWN GHOST Backing Stack", { { "retune", 8 }, { "eq_on", 1 }, { "eq_hp", 150 }, { "eq_mud", -3 }, { "eq_air", -2 },
            GT_COMP (-22, 4), { "dbl_on", 1 }, { "dbl_mix", 50 }, { "dbl_width", 100 },
            { "rev_on", 1 }, { "rev_size", 70 }, { "rev_damp", 70 }, { "rev_tone", 4000 }, { "rev_mix", 25 }, { "width", 150 } } },
        { "ptwn.ghst.", "GHOSTRIDER Outlaw", { GT_HARD, { "formant", -1 }, { "eq_on", 1 }, { "eq_hp", 120 }, { "eq_mud", -3 }, { "eq_lp", 12000 },
            { "sat_on", 1 }, { "sat_type", 1 }, { "sat_drive", 12 }, { "sat_mix", 45 },
            { "delay_on", 1 }, { "delay_time", 6 }, { "delay_fb", 35 }, { "delay_tone", 3000 }, { "delay_mix", 18 },
            { "rev_on", 1 }, { "rev_size", 85 }, { "rev_damp", 75 }, { "rev_predelay", 45 }, { "rev_tone", 3500 }, { "rev_mix", 30 } } },
    };
    return list;
}
#undef GT_HARD
#undef GT_VOCALEQ
#undef GT_COMP
} // namespace ghostpresets
