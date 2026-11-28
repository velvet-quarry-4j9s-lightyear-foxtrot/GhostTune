#pragma once
#include <vector>
#include <utility>

/** Instrument presets ("what's on this channel?").
    Every preset starts from defaults (all modules off, macros at 0) and applies only what it lists.
    Values are real units: Hz, dB, ms, %, and index for choices:
      hp_slope 0=12 1=24 2=48 dB/oct | sat_type 0 Tape 1 Tube 2 Fuzz 3 Hard Clip | rev_type 0 Plate 1 Room 2 Hall 3 Drown
      mono_bass 0 Off 1 80 Hz 2 120 Hz 3 150 Hz 4 200 Hz | dly_time 0 1/32 1 1/16 2 1/8T 3 1/8 4 1/8D 5 1/4T 6 1/4 7 1/4D 8 1/2 9 1 bar
    `target` is the loudness Auto Level aims the channel at (LUFS). These are the GhostMix balance targets
    minus 6 dB, so the master keeps headroom. The Master preset's Auto Level drives the limiter to lim_target instead.
    Built from the idowhatever FL template: HP/LP points, mud cuts, 4:1 vocal comp, PLATE/DROWN verbs, 808 sidechain. */
namespace gmpresets
{
struct Role
{
    const char* category;
    const char* name;
    float target;
    std::vector<std::pair<const char*, float>> values;
};

inline const std::vector<Role>& roles()
{
    static const std::vector<Role> r = {
        // ------------------------------------------------------------------ DRUMS
        { "Drums", "Kick", -23.5f, { { "hp_on", 1 }, { "hp_freq", 30 }, { "hp_slope", 1 },
            { "eq_on", 1 }, { "ls_f", 60 }, { "ls_g", 2 }, { "b1_f", 300 }, { "b1_g", -3 }, { "b1_q", 1.4f }, { "b2_f", 4000 }, { "b2_g", 2 }, { "b2_q", 0.8f },
            { "c_on", 1 }, { "c_thr", -16 }, { "c_ratio", 4 }, { "c_att", 15 }, { "c_rel", 80 }, { "c_makeup", 2 },
            { "tr_on", 1 }, { "tr_att", 30 }, { "tr_sus", -10 }, { "sat_on", 1 }, { "sat_type", 0 }, { "sat_drive", 6 }, { "sat_mix", 30 },
            { "clip_on", 1 }, { "clip_amt", 3 }, { "mono", 1 } } },
        { "Drums", "Snare", -25.5f, { { "hp_on", 1 }, { "hp_freq", 170 }, { "lp_on", 1 }, { "lp_freq", 13000 },
            { "eq_on", 1 }, { "ls_f", 200 }, { "ls_g", 1.5f }, { "b1_f", 500 }, { "b1_g", -3 }, { "b1_q", 1.4f }, { "b2_f", 5000 }, { "b2_g", 2 }, { "b2_q", 0.8f },
            { "c_on", 1 }, { "c_thr", -20 }, { "c_ratio", 4 }, { "c_att", 15 }, { "c_rel", 60 }, { "c_makeup", 3 },
            { "tr_on", 1 }, { "tr_att", 20 }, { "sat_on", 1 }, { "sat_type", 1 }, { "sat_drive", 8 }, { "sat_mix", 30 },
            { "rev_on", 1 }, { "rev_type", 0 }, { "rev_mix", 18 }, { "rev_pre", 20 }, { "rev_tone", 6000 } } },
        { "Drums", "Clap", -26.0f, { { "hp_on", 1 }, { "hp_freq", 250 }, { "lp_on", 1 }, { "lp_freq", 13000 },
            { "eq_on", 1 }, { "b1_f", 600 }, { "b1_g", -2 }, { "b2_f", 2500 }, { "b2_g", 1.5f }, { "b2_q", 0.9f },
            { "c_on", 1 }, { "c_thr", -20 }, { "c_ratio", 4 }, { "c_att", 10 }, { "c_rel", 80 }, { "c_makeup", 3 },
            { "sat_on", 1 }, { "sat_drive", 6 }, { "sat_mix", 25 }, { "width", 120 },
            { "rev_on", 1 }, { "rev_type", 0 }, { "rev_mix", 22 }, { "rev_pre", 15 }, { "rev_tone", 6000 } } },
        { "Drums", "Hi-Hats", -31.0f, { { "hp_on", 1 }, { "hp_freq", 450 }, { "lp_on", 1 }, { "lp_freq", 15000 },
            { "eq_on", 1 }, { "b2_f", 7000 }, { "b2_g", -2.5f }, { "b2_q", 1.4f },
            { "c_on", 1 }, { "c_thr", -22 }, { "c_ratio", 3 }, { "c_att", 5 }, { "c_rel", 40 }, { "c_makeup", 2 },
            { "pan", 6 }, { "width", 110 } } },
        { "Drums", "Open Hat / Cymbals", -32.0f, { { "hp_on", 1 }, { "hp_freq", 500 }, { "lp_on", 1 }, { "lp_freq", 12000 },
            { "eq_on", 1 }, { "b2_f", 7000 }, { "b2_g", -2.5f }, { "b2_q", 1.4f },
            { "c_on", 1 }, { "c_thr", -22 }, { "c_ratio", 3 }, { "c_att", 5 }, { "c_rel", 40 }, { "c_makeup", 1.5f }, { "pan", -22 } } },
        { "Drums", "Percussion", -31.0f, { { "hp_on", 1 }, { "hp_freq", 300 }, { "lp_on", 1 }, { "lp_freq", 12000 },
            { "tr_on", 1 }, { "tr_att", 15 }, { "width", 130 }, { "rev_on", 1 }, { "rev_type", 1 }, { "rev_mix", 14 } } },
        { "Drums", "Drum Bus", -21.0f, { { "c_on", 1 }, { "c_thr", -14 }, { "c_ratio", 2 }, { "c_att", 10 }, { "c_rel", 100 }, { "c_makeup", 1.5f },
            { "sat_on", 1 }, { "sat_type", 0 }, { "sat_drive", 4 }, { "sat_mix", 20 }, { "clip_on", 1 }, { "clip_amt", 1.5f } } },

        // ------------------------------------------------------------------- BASS
        { "Bass", "808", -22.5f, { { "hp_on", 1 }, { "hp_freq", 28 }, { "hp_slope", 2 },
            { "eq_on", 1 }, { "ls_f", 55 }, { "ls_g", 1.5f }, { "b1_f", 250 }, { "b1_g", -2 }, { "b1_q", 1.4f }, { "b2_f", 1500 }, { "b2_g", 1.5f }, { "b2_q", 1.0f },
            { "c_on", 1 }, { "c_thr", -16 }, { "c_ratio", 4 }, { "c_att", 1 }, { "c_rel", 100 }, { "c_makeup", 2 },
            { "sat_on", 1 }, { "sat_type", 0 }, { "sat_drive", 9 }, { "sat_mix", 35 },
            { "clip_on", 1 }, { "clip_amt", 2 }, { "mono", 1 }, { "duck_on", 1 }, { "duck_amt", 4 }, { "duck_rel", 100 } } },
        { "Bass", "Bass", -23.5f, { { "hp_on", 1 }, { "hp_freq", 30 }, { "hp_slope", 2 },
            { "eq_on", 1 }, { "b1_f", 250 }, { "b1_g", -2 }, { "b1_q", 1.4f }, { "b2_f", 900 }, { "b2_g", 1 },
            { "c_on", 1 }, { "c_thr", -18 }, { "c_ratio", 4 }, { "c_att", 5 }, { "c_rel", 100 }, { "c_makeup", 2 },
            { "sat_on", 1 }, { "sat_type", 1 }, { "sat_drive", 6 }, { "sat_mix", 25 }, { "mono", 1 }, { "duck_on", 1 }, { "duck_amt", 3 } } },

        // ----------------------------------------------------------------- VOCALS
        { "Vocals", "Lead Vocal", -22.0f, { { "hp_on", 1 }, { "hp_freq", 110 },
            { "eq_on", 1 }, { "ls_f", 200 }, { "ls_g", 0 }, { "b1_f", 300 }, { "b1_g", -3 }, { "b1_q", 1.4f }, { "b2_f", 3500 }, { "b2_g", 1.5f }, { "b2_q", 0.9f },
            { "hs_f", 10000 }, { "hs_g", 2 }, { "ds_on", 1 }, { "ds_freq", 6500 }, { "ds_amt", 50 },
            { "c_on", 1 }, { "c_thr", -24 }, { "c_ratio", 4 }, { "c_att", 5 }, { "c_rel", 80 }, { "c_makeup", 5 },
            { "sat_on", 1 }, { "sat_type", 0 }, { "sat_drive", 4 }, { "sat_mix", 20 }, { "mono", 1 },
            { "rev_on", 1 }, { "rev_type", 0 }, { "rev_mix", 12 }, { "rev_pre", 20 }, { "rev_tone", 6000 },
            { "dly_on", 1 }, { "dly_time", 4 }, { "dly_fb", 25 }, { "dly_mix", 10 }, { "dly_ping", 1 }, { "dly_tone", 5000 } } },
        { "Vocals", "Backing Vocals", -28.0f, { { "hp_on", 1 }, { "hp_freq", 150 },
            { "eq_on", 1 }, { "b1_f", 300 }, { "b1_g", -3 }, { "b1_q", 1.4f }, { "hs_f", 10000 }, { "hs_g", -2 },
            { "ds_on", 1 }, { "ds_freq", 6500 }, { "ds_amt", 60 },
            { "c_on", 1 }, { "c_thr", -26 }, { "c_ratio", 4 }, { "c_att", 5 }, { "c_rel", 80 }, { "c_makeup", 4 },
            { "width", 150 }, { "rev_on", 1 }, { "rev_type", 2 }, { "rev_mix", 18 }, { "rev_pre", 30 }, { "rev_tone", 5000 } } },
        { "Vocals", "Ad-libs", -28.5f, { { "hp_on", 1 }, { "hp_freq", 200 }, { "lp_on", 1 }, { "lp_freq", 12000 },
            { "eq_on", 1 }, { "b1_f", 300 }, { "b1_g", -3 }, { "b1_q", 1.4f }, { "b2_f", 2500 }, { "b2_g", 1.5f },
            { "ds_on", 1 }, { "ds_freq", 6500 }, { "ds_amt", 50 },
            { "c_on", 1 }, { "c_thr", -24 }, { "c_ratio", 4 }, { "c_att", 5 }, { "c_rel", 80 }, { "c_makeup", 4 },
            { "width", 130 }, { "rev_on", 1 }, { "rev_type", 0 }, { "rev_mix", 15 },
            { "dly_on", 1 }, { "dly_time", 4 }, { "dly_fb", 30 }, { "dly_mix", 25 }, { "dly_ping", 1 } } },
        { "Vocals", "Vocal Bus", -21.0f, { { "eq_on", 1 }, { "b1_f", 250 }, { "b1_g", -2 }, { "b1_q", 1.4f },
            { "c_on", 1 }, { "c_thr", -16 }, { "c_ratio", 2.5f }, { "c_att", 10 }, { "c_rel", 120 }, { "c_makeup", 1.5f },
            { "sat_on", 1 }, { "sat_drive", 3 }, { "sat_mix", 20 } } },

        // ------------------------------------------------------------------ MUSIC
        { "Music", "Piano / Keys", -27.0f, { { "hp_on", 1 }, { "hp_freq", 140 }, { "lp_on", 1 }, { "lp_freq", 10000 },
            { "eq_on", 1 }, { "b1_f", 350 }, { "b1_g", -3 }, { "b1_q", 1.4f }, { "b2_f", 3000 }, { "b2_g", -1.5f }, { "b2_q", 1.0f },
            { "sat_on", 1 }, { "sat_type", 0 }, { "sat_drive", 6 }, { "sat_mix", 25 }, { "width", 130 },
            { "rev_on", 1 }, { "rev_type", 3 }, { "rev_mix", 30 }, { "rev_pre", 45 }, { "rev_tone", 3500 },
            { "dly_on", 1 }, { "dly_time", 6 }, { "dly_fb", 20 }, { "dly_mix", 10 } } },
        { "Music", "Synth Lead", -26.0f, { { "hp_on", 1 }, { "hp_freq", 150 }, { "eq_on", 1 }, { "b1_f", 400 }, { "b1_g", -2 },
            { "b2_f", 3000 }, { "b2_g", -1.5f }, { "c_on", 1 }, { "c_thr", -20 }, { "c_ratio", 3 }, { "c_att", 10 }, { "c_rel", 100 }, { "c_makeup", 2 },
            { "width", 120 }, { "dly_on", 1 }, { "dly_time", 4 }, { "dly_fb", 25 }, { "dly_mix", 12 }, { "rev_on", 1 }, { "rev_type", 2 }, { "rev_mix", 15 } } },
        { "Music", "Pad", -31.0f, { { "hp_on", 1 }, { "hp_freq", 260 }, { "lp_on", 1 }, { "lp_freq", 7000 },
            { "eq_on", 1 }, { "b2_f", 3000 }, { "b2_g", -2 }, { "width", 160 }, { "rev_on", 1 }, { "rev_type", 3 }, { "rev_mix", 40 }, { "rev_pre", 45 }, { "rev_tone", 3500 } } },
        { "Music", "Bells / Pluck", -29.0f, { { "hp_on", 1 }, { "hp_freq", 220 }, { "lp_on", 1 }, { "lp_freq", 13000 },
            { "eq_on", 1 }, { "b2_f", 3000 }, { "b2_g", -1.5f }, { "width", 130 },
            { "dly_on", 1 }, { "dly_time", 4 }, { "dly_fb", 30 }, { "dly_mix", 15 }, { "rev_on", 1 }, { "rev_type", 2 }, { "rev_mix", 25 } } },
        { "Music", "Guitar", -27.0f, { { "hp_on", 1 }, { "hp_freq", 100 }, { "lp_on", 1 }, { "lp_freq", 12000 },
            { "eq_on", 1 }, { "b1_f", 300 }, { "b1_g", -2 }, { "b2_f", 3000 }, { "b2_g", -1.5f },
            { "c_on", 1 }, { "c_thr", -20 }, { "c_ratio", 3 }, { "c_att", 15 }, { "c_rel", 120 }, { "c_makeup", 2 },
            { "width", 120 }, { "rev_on", 1 }, { "rev_type", 1 }, { "rev_mix", 15 } } },
        { "Music", "Strings", -28.0f, { { "hp_on", 1 }, { "hp_freq", 120 }, { "lp_on", 1 }, { "lp_freq", 12000 },
            { "eq_on", 1 }, { "b1_f", 350 }, { "b1_g", -2 }, { "width", 150 }, { "rev_on", 1 }, { "rev_type", 2 }, { "rev_mix", 30 }, { "rev_pre", 30 } } },
        { "Music", "Full Beat (2-track)", -22.5f, { { "hp_on", 1 }, { "hp_freq", 25 }, { "eq_on", 1 }, { "b2_f", 2500 }, { "b2_g", -2 }, { "b2_q", 1.0f },
            { "c_on", 1 }, { "c_thr", -16 }, { "c_ratio", 2 }, { "c_att", 30 }, { "c_rel", 150 }, { "c_makeup", 1 }, { "mono_bass", 2 } } },
        { "Music", "FX / Risers", -33.0f, { { "hp_on", 1 }, { "hp_freq", 200 }, { "lp_on", 1 }, { "lp_freq", 12000 },
            { "width", 140 }, { "rev_on", 1 }, { "rev_type", 3 }, { "rev_mix", 20 } } },
        { "Music", "Music Bus", -24.0f, { { "hp_on", 1 }, { "hp_freq", 90 }, { "hp_slope", 0 }, { "lp_on", 1 }, { "lp_freq", 14000 },
            { "sat_on", 1 }, { "sat_type", 0 }, { "sat_drive", 5 }, { "sat_mix", 15 },
            { "c_on", 1 }, { "c_thr", -18 }, { "c_ratio", 2 }, { "c_att", 20 }, { "c_rel", 150 }, { "c_makeup", 1 } } },

        // ----------------------------------------------------------------- MASTER
        { "Master", "Master", -11.0f, { { "hp_on", 1 }, { "hp_freq", 24 }, { "mono_bass", 3 },
            { "eq_on", 1 }, { "hs_f", 15000 }, { "hs_g", -1.5f },
            { "mb_on", 1 }, { "mb_low", -18 }, { "mb_mid", -16 }, { "mb_high", -22 },
            { "c_on", 1 }, { "c_thr", -14 }, { "c_ratio", 2 }, { "c_att", 30 }, { "c_rel", 200 }, { "c_makeup", 1 },
            { "clip_on", 1 }, { "clip_amt", 1 }, { "lim_on", 1 }, { "lim_ceil", -1 }, { "lim_drive", 4 }, { "lim_rel", 80 } } },
        { "Master", "Blank (everything off)", -22.0f, {} },
    };
    return r;
}

inline const char* const styleNames[] = { "PTOWN GHOST (your template)", "Clean", "Bright & Modern", "Dark & Heavy" };
} // namespace gmpresets
