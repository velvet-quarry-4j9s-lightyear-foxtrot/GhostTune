#pragma once
// GhostSynth factory presets. Each preset = parameter changes from the defaults + 4 named macros.
#include <juce_core/juce_core.h>
#include <vector>
#include "Params.h"

namespace gs
{
struct PV { const char* id; float v; };
struct MacroMap { int macro; int dst; float amt; };
struct ModSlot { int src; int dst; float amt; };
struct Preset
{
    juce::String name, category;
    juce::StringArray macros;
    std::vector<PV> values;
    std::vector<ModSlot> mods; // explicit mod-matrix slots (macro routings are appended after these)
};

// table indices
enum T { tBasic = 0, tPulse, tStack, tHarm, tVowel, tGrit, tFM, tHollow, tOrgan, tSync, tGrowl, tPluck, tChoir, tFold, tSpectral, t808, tGlass, tReese, tTalk, tNoise };
// mod sources
enum S { sEnv2 = 1, sEnv3, sL1, sL2, sVel, sWheel, sM1, sM2, sM3, sM4, sNote, sRand };
constexpr float SINE = 0.0f, TRI = 0.333f, SAW = 0.667f, SQR = 1.0f;

inline std::vector<Preset> buildPresets()
{
    std::vector<Preset> L;
    auto add = [&] (const char* name, const char* cat, juce::StringArray macros, std::vector<PV> v, std::vector<ModSlot> mods, std::vector<MacroMap> mm)
    {
        Preset p { name, cat, macros, v, mods };
        for (auto& m : mm) p.mods.push_back ({ sM1 + m.macro, m.dst, m.amt });
        // make sure the FX a macro drives are switched on (at zero they stay silent / bypassed)
        auto has = [&] (const char* id) { for (auto& x : p.values) if (juce::String (x.id) == id) return true; return false; };
        for (auto& m : mm)
        {
            if (m.dst == dRevMix && ! has ("rev_on")) { p.values.push_back ({ "rev_on", 1 }); if (! has ("rev_mix")) p.values.push_back ({ "rev_mix", 0 }); }
            if (m.dst == dDelayMix && ! has ("delay_on")) { p.values.push_back ({ "delay_on", 1 }); if (! has ("delay_mix")) p.values.push_back ({ "delay_mix", 0 }); }
            if (m.dst == dChorusMix && ! has ("chorus_on")) { p.values.push_back ({ "chorus_on", 1 }); if (! has ("chorus_mix")) p.values.push_back ({ "chorus_mix", 0 }); }
            if (m.dst == dDist && ! has ("dist_on")) { p.values.push_back ({ "dist_on", 1 }); if (! has ("dist_drive")) p.values.push_back ({ "dist_drive", 0 }); }
            if (m.dst == dHyper && ! has ("hyper_on")) { p.values.push_back ({ "hyper_on", 1 }); if (! has ("hyper_amt")) p.values.push_back ({ "hyper_amt", 0 }); }
            if (m.dst == dSubLevel && ! has ("sub_on")) { p.values.push_back ({ "sub_on", 1 }); if (! has ("sub_level")) p.values.push_back ({ "sub_level", 0 }); }
        }
        L.push_back (p);
    };
    const std::vector<MacroMap> std4 = { { 0, dCutoff, 0.45f }, { 1, dAPos, 0.5f }, { 2, dRevMix, 0.5f }, { 2, dDelayMix, 0.3f }, { 3, dDist, 0.6f } };
    const juce::StringArray stdNames { "Tone", "Shape", "Space", "Grit" };
    const std::vector<MacroMap> m808 = { { 0, dAPos, 0.6f }, { 1, dDist, 0.7f }, { 2, dSubLevel, 0.8f }, { 3, dHyper, 0.8f } };
    const juce::StringArray n808 { "Tone", "Grit", "Sub", "Squash" };
    const std::vector<ModSlot> punch { { sEnv3, dPitch, 0.6f } }; // 808 pitch punch
    const std::vector<PV> punchEnv { { "e3_a", 0.0005f }, { "e3_d", 0.035f }, { "e3_s", 0 } };
    auto cat = [] (std::vector<PV> a, const std::vector<PV>& b) { a.insert (a.end(), b.begin(), b.end()); return a; };

    add ("Init", "Init", stdNames, {}, {}, std4);

    // ------------------------------------------------------------------ 808s
    add ("808 Classic", "808s", n808, cat ({ { "a_table", t808 }, { "a_pos", 0.15f }, { "mono", 1 }, { "glide", 0.06f }, { "e1_a", 0.001f }, { "e1_d", 2.5f }, { "e1_s", 0.25f }, { "e1_r", 0.3f },
          { "flt_cutoff", 6000 }, { "dist_on", 1 }, { "dist_drive", 0.15f } }, punchEnv), punch, m808);
    add ("808 Distorted", "808s", n808, cat ({ { "a_table", t808 }, { "a_pos", 0.4f }, { "mono", 1 }, { "glide", 0.06f }, { "e1_d", 2.5f }, { "e1_s", 0.3f }, { "e1_r", 0.25f },
          { "flt_cutoff", 7000 }, { "dist_on", 1 }, { "dist_type", 1 }, { "dist_drive", 0.45f }, { "hyper_on", 1 }, { "hyper_amt", 0.3f } }, punchEnv), punch, m808);
    add ("808 Rage", "808s", n808, cat ({ { "a_table", t808 }, { "a_pos", 0.7f }, { "mono", 1 }, { "glide", 0.07f }, { "e1_d", 3 }, { "e1_s", 0.4f }, { "e1_r", 0.25f },
          { "flt_type", 6 }, { "flt_cutoff", 9000 }, { "dist_on", 1 }, { "dist_drive", 0.7f }, { "hyper_on", 1 }, { "hyper_amt", 0.5f }, { "eq_on", 1 }, { "eq_low", 3 } }, punchEnv), punch, m808);
    add ("808 Long Slide", "808s", n808, cat ({ { "a_table", t808 }, { "a_pos", 0.25f }, { "mono", 1 }, { "glide", 0.18f }, { "glide_always", 1 }, { "e1_d", 4 }, { "e1_s", 0.5f }, { "e1_r", 0.4f },
          { "flt_cutoff", 5000 }, { "dist_on", 1 }, { "dist_drive", 0.2f } }, punchEnv), punch, m808);
    add ("808 Punchy Short", "808s", n808, cat ({ { "a_table", t808 }, { "a_pos", 0.3f }, { "mono", 1 }, { "glide", 0.04f }, { "e1_d", 0.55f }, { "e1_s", 0 }, { "e1_r", 0.15f },
          { "flt_cutoff", 8000 }, { "dist_on", 1 }, { "dist_drive", 0.25f } }, punchEnv), { { sEnv3, dPitch, 0.9f } }, m808);
    add ("808 Fuzz", "808s", n808, cat ({ { "a_table", tFold }, { "a_pos", 0.2f }, { "mono", 1 }, { "glide", 0.06f }, { "e1_d", 2.5f }, { "e1_s", 0.35f }, { "e1_r", 0.25f },
          { "flt_cutoff", 7000 }, { "dist_on", 1 }, { "dist_type", 2 }, { "dist_drive", 0.4f } }, punchEnv), punch, m808);
    add ("808 Clean Sub", "808s", n808, cat ({ { "a_table", t808 }, { "a_pos", 0 }, { "mono", 1 }, { "glide", 0.05f }, { "e1_d", 3 }, { "e1_s", 0.4f }, { "e1_r", 0.3f }, { "flt_on", 0 } }, punchEnv),
        { { sEnv3, dPitch, 0.4f } }, m808);
    add ("808 Reese", "808s", n808, cat ({ { "a_table", tReese }, { "a_pos", 0.3f }, { "a_uni", 2 }, { "a_detune", 0.15f }, { "mono", 1 }, { "glide", 0.06f }, { "e1_d", 3 }, { "e1_s", 0.45f },
          { "flt_cutoff", 1800 }, { "flt_env", 0.3f }, { "e2_d", 0.5f }, { "dist_on", 1 }, { "dist_drive", 0.3f } }, punchEnv), punch, m808);

    // ------------------------------------------------------------------ Bass
    add ("Sub Bass", "Bass", { "Harmonics", "Drive", "Sub", "Squash" }, { { "a_pos", SINE }, { "mono", 1 }, { "e1_s", 1 }, { "e1_r", 0.1f }, { "flt_on", 0 } }, {},
        { { 0, dAPos, 0.4f }, { 1, dDist, 0.6f }, { 2, dSubLevel, 0.7f }, { 3, dHyper, 0.7f } });
    add ("Reese Bass", "Bass", { "Cutoff", "Movement", "Grit", "Width" }, { { "a_table", tReese }, { "a_pos", 0.5f }, { "a_uni", 4 }, { "a_detune", 0.35f }, { "b_on", 1 }, { "b_pos", SAW }, { "b_oct", -1 }, { "b_level", 0.5f },
          { "mono", 1 }, { "flt_cutoff", 1200 }, { "flt_res", 0.2f }, { "l1_rate", 0.3f } }, { { sL1, dAPos, 0.3f } },
        { { 0, dCutoff, 0.5f }, { 1, dAPos, 0.5f }, { 2, dDist, 0.6f }, { 3, dADetune, 0.5f } });
    add ("Wobble Bass", "Bass", { "Wobble Speed", "Depth", "Growl", "Grit" }, { { "a_uni", 2 }, { "a_detune", 0.2f }, { "b_on", 1 }, { "b_table", tGrowl }, { "b_pos", 0.5f }, { "b_level", 0.6f },
          { "sub_on", 1 }, { "mono", 1 }, { "flt_cutoff", 300 }, { "flt_res", 0.45f }, { "l1_sync", 1 }, { "l1_div", 7 } }, { { sL1, dCutoff, 0.6f } },
        { { 0, dL1Rate, 0.5f }, { 1, dCutoff, 0.4f }, { 2, dBPos, 0.5f }, { 3, dDist, 0.6f } });
    add ("Hyperpop Bass", "Bass", stdNames, { { "a_table", tPulse }, { "a_pos", 0.3f }, { "a_uni", 3 }, { "a_detune", 0.25f }, { "mono", 1 }, { "flt_type", 6 }, { "flt_cutoff", 2000 }, { "flt_env", 0.4f },
          { "e2_d", 0.25f }, { "dist_on", 1 }, { "dist_type", 1 }, { "dist_drive", 0.3f }, { "hyper_on", 1 }, { "hyper_amt", 0.4f } }, {}, std4);
    add ("Plugg Bass", "Bass", stdNames, { { "a_pos", TRI }, { "mono", 1 }, { "glide", 0.05f }, { "flt_type", 0 }, { "flt_cutoff", 1500 }, { "e1_s", 0.7f }, { "e1_r", 0.2f } }, {}, std4);
    add ("Growl Bass", "Bass", { "Cutoff", "Growl", "Space", "Grit" }, { { "a_table", tGrowl }, { "a_pos", 0.4f }, { "mono", 1 }, { "l1_sync", 1 }, { "l1_div", 4 }, { "l1_shape", 1 },
          { "flt_cutoff", 2500 }, { "flt_res", 0.3f }, { "dist_on", 1 }, { "dist_type", 2 }, { "dist_drive", 0.3f } }, { { sL1, dAPos, 0.5f } },
        { { 0, dCutoff, 0.45f }, { 1, dAPos, 0.4f }, { 2, dRevMix, 0.4f }, { 3, dDist, 0.5f } });

    // ------------------------------------------------------------------ Leads
    const std::vector<MacroMap> leadM = { { 0, dCutoff, 0.45f }, { 1, dADetune, 0.5f }, { 2, dDist, 0.6f }, { 3, dRevMix, 0.45f }, { 3, dDelayMix, 0.3f } };
    const juce::StringArray leadN { "Brightness", "Width", "Distortion", "Space" };
    add ("Rage Lead", "Leads", leadN, { { "a_table", tStack }, { "a_pos", 0.6f }, { "a_uni", 7 }, { "a_detune", 0.45f }, { "a_blend", 0.8f }, { "b_on", 1 }, { "b_pos", SAW }, { "b_uni", 5 },
          { "b_detune", 0.3f }, { "b_oct", 1 }, { "b_level", 0.45f }, { "flt_cutoff", 9000 }, { "flt_res", 0.15f }, { "e1_a", 0.005f }, { "e1_d", 1 }, { "e1_r", 0.35f },
          { "dist_on", 1 }, { "dist_drive", 0.35f }, { "hyper_on", 1 }, { "hyper_amt", 0.5f }, { "rev_on", 1 }, { "rev_mix", 0.25f }, { "rev_size", 0.7f }, { "delay_on", 1 }, { "delay_div", 8 }, { "delay_mix", 0.15f } },
        {}, leadM);
    add ("Carti Synth", "Leads", leadN, { { "a_table", tPulse }, { "a_pos", 0.55f }, { "a_uni", 3 }, { "a_detune", 0.2f }, { "mono", 1 }, { "glide", 0.05f }, { "l1_rate", 5.5f }, { "l1_retrig", 0 },
          { "flt_type", 0 }, { "flt_cutoff", 5000 }, { "delay_on", 1 }, { "delay_div", 7 }, { "delay_mix", 0.2f }, { "rev_on", 1 }, { "rev_mix", 0.2f } }, { { sL1, dAPitch, 0.006f } }, leadM);
    add ("Hyperpop Lead", "Leads", leadN, { { "a_pos", 0.85f }, { "a_uni", 5 }, { "a_detune", 0.3f }, { "e3_a", 0.0005f }, { "e3_d", 0.06f }, { "e3_s", 0 }, { "flt_cutoff", 11000 },
          { "dist_on", 1 }, { "dist_type", 1 }, { "dist_drive", 0.25f }, { "chorus_on", 1 }, { "chorus_mix", 0.3f }, { "rev_on", 1 }, { "rev_mix", 0.2f }, { "hyper_on", 1 }, { "hyper_amt", 0.3f } },
        { { sEnv3, dPitch, 0.08f } }, leadM);
    add ("Plugg Lead", "Leads", leadN, { { "a_pos", TRI }, { "b_on", 1 }, { "b_pos", SINE }, { "b_oct", 1 }, { "b_level", 0.25f }, { "mono", 1 }, { "glide", 0.06f }, { "l1_rate", 5 }, { "l1_retrig", 0 },
          { "flt_cutoff", 7000 }, { "delay_on", 1 }, { "delay_div", 5 }, { "delay_mix", 0.3f }, { "rev_on", 1 }, { "rev_mix", 0.35f } }, { { sL1, dAPitch, 0.004f } }, leadM);
    add ("Future Lead", "Leads", leadN, { { "a_uni", 6 }, { "a_detune", 0.5f }, { "b_on", 1 }, { "b_pos", SAW }, { "b_oct", 1 }, { "b_uni", 4 }, { "b_detune", 0.4f }, { "b_level", 0.5f },
          { "flt_cutoff", 7000 }, { "flt_env", 0.3f }, { "e2_d", 0.5f }, { "chorus_on", 1 }, { "chorus_mix", 0.25f }, { "rev_on", 1 }, { "rev_mix", 0.3f } }, {}, leadM);
    add ("Glide Lead", "Leads", leadN, { { "a_pos", SQR }, { "a_uni", 2 }, { "a_detune", 0.1f }, { "mono", 1 }, { "glide", 0.12f }, { "glide_always", 1 }, { "flt_cutoff", 4500 }, { "flt_res", 0.25f },
          { "delay_on", 1 }, { "delay_div", 7 }, { "delay_mix", 0.2f } }, {}, leadM);
    add ("Talkbox Lead", "Leads", { "Talk", "Talk Speed", "Space", "Grit" }, { { "a_table", tTalk }, { "a_pos", 0 }, { "mono", 1 }, { "glide", 0.05f }, { "l1_sync", 1 }, { "l1_div", 4 }, { "l1_shape", 1 },
          { "flt_cutoff", 8000 }, { "chorus_on", 1 }, { "chorus_mix", 0.2f } }, { { sL1, dAPos, 0.6f } },
        { { 0, dAPos, 0.4f }, { 1, dL1Rate, 0.5f }, { 2, dRevMix, 0.4f }, { 3, dDist, 0.5f } });
    add ("Chiptune Square", "Leads", { "Pulse Width", "Detune", "Echo", "Crush" }, { { "a_table", tPulse }, { "a_pos", 0 }, { "e1_a", 0.001f }, { "e1_s", 0.9f }, { "e1_r", 0.05f }, { "flt_on", 0 },
          { "l1_rate", 6 }, { "l1_retrig", 0 }, { "a_uni", 2 }, { "a_detune", 0 } }, { { sL1, dAPitch, 0.005f } }, { { 0, dAPos, 0.9f }, { 1, dADetune, 0.4f }, { 2, dDelayMix, 0.35f }, { 3, dDist, 0.7f } });
    add ("Screamer", "Leads", leadN, { { "a_table", tSync }, { "a_pos", 0.2f }, { "e2_d", 0.6f }, { "dist_on", 1 }, { "dist_drive", 0.4f }, { "flt_cutoff", 9000 }, { "rev_on", 1 }, { "rev_mix", 0.2f },
          { "mono", 1 }, { "glide", 0.03f } }, { { sEnv2, dAPos, 0.6f } }, leadM);
    add ("Emo Guitar Lead", "Leads", { "Tone", "Pick", "Space", "Overdrive" }, { { "a_table", tPluck }, { "a_pos", 0.15f }, { "e2_a", 0.001f }, { "e2_d", 0.8f }, { "e2_s", 0.3f },
          { "e1_a", 0.002f }, { "e1_d", 2 }, { "e1_s", 0.4f }, { "e1_r", 0.3f }, { "flt_cutoff", 5500 }, { "dist_on", 1 }, { "dist_drive", 0.6f }, { "chorus_on", 1 }, { "chorus_mix", 0.3f },
          { "rev_on", 1 }, { "rev_mix", 0.25f } }, { { sEnv2, dAPos, 0.6f } }, { { 0, dCutoff, 0.4f }, { 1, dAPos, -0.3f }, { 2, dRevMix, 0.4f }, { 3, dDist, 0.35f } });

    // ------------------------------------------------------------------ Plucks
    const std::vector<PV> pluckEnv { { "e1_a", 0.001f }, { "e1_d", 0.8f }, { "e1_s", 0 }, { "e1_r", 0.4f } };
    add ("Bell Pluck", "Plucks", stdNames, cat ({ { "a_table", tFM }, { "a_pos", 0.35f }, { "e1_d", 0.7f }, { "e1_r", 0.5f }, { "rev_on", 1 }, { "rev_mix", 0.3f }, { "delay_on", 1 }, { "delay_div", 8 }, { "delay_mix", 0.2f } }, pluckEnv), {}, std4);
    add ("Pluggnb Pluck", "Plucks", stdNames, cat (pluckEnv, { { "a_pos", 0.45f }, { "b_on", 1 }, { "b_pos", SINE }, { "b_oct", 1 }, { "b_level", 0.3f }, { "flt_cutoff", 1800 }, { "flt_env", 0.5f },
          { "e2_d", 0.35f }, { "e1_d", 0.9f }, { "delay_on", 1 }, { "delay_div", 4 }, { "delay_mix", 0.25f }, { "rev_on", 1 }, { "rev_mix", 0.35f }, { "rev_size", 0.7f }, { "chorus_on", 1 }, { "chorus_mix", 0.2f } }), {}, std4);
    add ("Keys Pluck", "Plucks", stdNames, cat (pluckEnv, { { "a_uni", 2 }, { "a_detune", 0.1f }, { "flt_cutoff", 900 }, { "flt_env", 0.55f }, { "e2_d", 0.3f }, { "rev_on", 1 }, { "rev_mix", 0.2f } }), {}, std4);
    add ("Glass Pluck", "Plucks", stdNames, cat (pluckEnv, { { "a_table", tGlass }, { "a_pos", 0.5f }, { "e1_d", 1.2f }, { "e1_r", 0.8f }, { "rev_on", 1 }, { "rev_mix", 0.35f }, { "delay_on", 1 }, { "delay_div", 8 }, { "delay_mix", 0.2f } }), {}, std4);
    add ("Digital Pluck", "Plucks", stdNames, cat (pluckEnv, { { "a_table", tGrit }, { "a_pos", 0.3f }, { "e2_d", 0.2f }, { "e1_d", 0.4f }, { "delay_on", 1 }, { "delay_div", 10 }, { "delay_mix", 0.2f } }), { { sEnv2, dAPos, 0.5f } }, std4);
    add ("Kalimba", "Plucks", stdNames, cat (pluckEnv, { { "a_pos", SINE }, { "b_on", 1 }, { "b_table", tFM }, { "b_pos", 0.2f }, { "b_level", 0.35f }, { "b_oct", 1 }, { "e1_d", 0.6f }, { "rev_on", 1 }, { "rev_mix", 0.25f } }), {}, std4);
    add ("Marimba", "Plucks", stdNames, cat (pluckEnv, { { "a_pos", TRI }, { "b_on", 1 }, { "b_pos", SINE }, { "b_oct", 2 }, { "b_level", 0.3f }, { "e1_d", 0.45f }, { "e1_r", 0.2f }, { "flt_type", 0 }, { "flt_cutoff", 3000 } }), {}, std4);
    add ("Harp Pluck", "Plucks", stdNames, cat (pluckEnv, { { "a_table", tPluck }, { "a_pos", 0 }, { "e2_d", 0.9f }, { "e1_d", 1.8f }, { "e1_r", 1 }, { "rev_on", 1 }, { "rev_mix", 0.4f }, { "chorus_on", 1 }, { "chorus_mix", 0.2f } }),
        { { sEnv2, dAPos, 0.7f } }, std4);

    // ------------------------------------------------------------------ Keys
    add ("Dream Rhodes", "Keys", { "Tone", "Bell", "Space", "Tremolo" }, { { "a_table", tFM }, { "a_pos", 0.12f }, { "b_on", 1 }, { "b_pos", SINE }, { "b_level", 0.5f }, { "l1_rate", 4.5f }, { "l1_shape", 1 }, { "l1_retrig", 0 },
          { "e1_a", 0.002f }, { "e1_d", 2.5f }, { "e1_s", 0.3f }, { "e1_r", 0.5f }, { "chorus_on", 1 }, { "chorus_mix", 0.35f }, { "rev_on", 1 }, { "rev_mix", 0.3f }, { "flt_type", 0 }, { "flt_cutoff", 4500 } },
        { { sVel, dCutoff, 0.3f }, { sL1, dPan, 0.3f } }, { { 0, dCutoff, 0.4f }, { 1, dAPos, 0.4f }, { 2, dRevMix, 0.4f }, { 3, dAmp, -0.4f } });
    add ("Lo-fi Keys", "Keys", { "Tone", "Vinyl", "Space", "Crush" }, { { "a_pos", 0.3f }, { "dist_on", 1 }, { "dist_type", 3 }, { "dist_drive", 0.55f }, { "dist_mix", 0.5f }, { "flt_cutoff", 2500 },
          { "l1_rate", 0.7f }, { "l1_shape", 6 }, { "l1_retrig", 0 }, { "noise_on", 1 }, { "noise_type", 2 }, { "noise_level", 0.25f }, { "rev_on", 1 }, { "rev_mix", 0.25f },
          { "e1_d", 2 }, { "e1_s", 0.2f }, { "e1_r", 0.4f } }, { { sL1, dPitch, 0.004f } }, { { 0, dCutoff, 0.4f }, { 1, dNoiseLevel, 0.4f }, { 2, dRevMix, 0.4f }, { 3, dDist, 0.4f } });
    add ("Organ", "Keys", { "Drawbars", "Rotary", "Space", "Grit" }, { { "a_table", tOrgan }, { "a_pos", 0.25f }, { "e1_a", 0.005f }, { "e1_s", 1 }, { "e1_r", 0.08f }, { "chorus_on", 1 }, { "chorus_mix", 0.5f },
          { "chorus_rate", 5.5f }, { "chorus_depth", 0.3f }, { "rev_on", 1 }, { "rev_mix", 0.2f }, { "flt_on", 0 } }, {}, { { 0, dAPos, 0.7f }, { 1, dChorusMix, 0.4f }, { 2, dRevMix, 0.4f }, { 3, dDist, 0.6f } });
    add ("Soft Keys", "Keys", stdNames, { { "a_pos", 0.2f }, { "b_on", 1 }, { "b_pos", SAW }, { "b_level", 0.2f }, { "flt_cutoff", 2200 }, { "flt_env", 0.25f }, { "e2_d", 0.8f },
          { "e1_d", 3 }, { "e1_s", 0.15f }, { "e1_r", 0.4f }, { "rev_on", 1 }, { "rev_mix", 0.25f } }, {}, std4);
    add ("Wurly", "Keys", { "Tone", "Bark", "Space", "Tremolo" }, { { "a_table", tPulse }, { "a_pos", 0.2f }, { "a_level", 0.6f }, { "b_on", 1 }, { "b_pos", SINE }, { "b_level", 0.6f }, { "dist_on", 1 }, { "dist_drive", 0.25f },
          { "l1_rate", 5 }, { "l1_retrig", 0 }, { "flt_type", 0 }, { "flt_cutoff", 3500 }, { "e1_d", 1.5f }, { "e1_s", 0.3f }, { "e1_r", 0.3f } }, { { sL1, dAmp, -0.15f } },
        { { 0, dCutoff, 0.4f }, { 1, dDist, 0.4f }, { 2, dRevMix, 0.4f }, { 3, dAmp, -0.4f } });
    add ("Toy Piano", "Keys", stdNames, { { "a_table", tGlass }, { "a_pos", 0.2f }, { "b_on", 1 }, { "b_table", tPulse }, { "b_oct", 1 }, { "b_level", 0.2f }, { "e1_d", 0.5f }, { "e1_s", 0 }, { "e1_r", 0.3f },
          { "rev_on", 1 }, { "rev_mix", 0.3f } }, {}, std4);

    // ------------------------------------------------------------------ Pads
    const std::vector<PV> padEnv { { "e1_a", 1.0f }, { "e1_d", 2 }, { "e1_s", 0.85f }, { "e1_r", 2.2f } };
    const std::vector<MacroMap> padM = { { 0, dCutoff, 0.45f }, { 1, dAPos, 0.5f }, { 2, dRevMix, 0.45f }, { 3, dChorusMix, 0.5f } };
    const juce::StringArray padN { "Brightness", "Morph", "Space", "Shimmer" };
    add ("Ethereal Pad", "Pads", padN, cat (padEnv, { { "a_table", tSpectral }, { "a_pos", 0.2f }, { "b_on", 1 }, { "b_table", tChoir }, { "b_level", 0.5f }, { "l1_rate", 0.08f }, { "l1_shape", 1 },
          { "l2_rate", 0.13f }, { "e1_a", 1.2f }, { "e1_r", 2.5f }, { "rev_on", 1 }, { "rev_mix", 0.5f }, { "rev_size", 0.9f }, { "chorus_on", 1 }, { "chorus_mix", 0.3f }, { "flt_cutoff", 6000 } }),
        { { sL1, dAPos, 0.6f }, { sL2, dBPos, 0.5f } }, padM);
    add ("Dark Pad", "Pads", padN, cat (padEnv, { { "a_table", tReese }, { "a_pos", 0.3f }, { "a_uni", 4 }, { "a_detune", 0.3f }, { "flt_cutoff", 900 }, { "flt_res", 0.2f }, { "l1_rate", 0.1f },
          { "e1_a", 1.5f }, { "e1_s", 0.9f }, { "e1_r", 3 }, { "rev_on", 1 }, { "rev_mix", 0.45f } }), { { sL1, dCutoff, 0.25f } }, padM);
    add ("Warm Analog Pad", "Pads", padN, cat (padEnv, { { "a_uni", 6 }, { "a_detune", 0.35f }, { "b_on", 1 }, { "b_pos", SQR }, { "b_oct", -1 }, { "b_level", 0.4f }, { "flt_cutoff", 1600 }, { "flt_env", 0.2f },
          { "e2_a", 0.8f }, { "e2_d", 2 }, { "e1_a", 0.8f }, { "e1_s", 0.9f }, { "e1_r", 1.8f }, { "chorus_on", 1 }, { "chorus_mix", 0.4f }, { "rev_on", 1 }, { "rev_mix", 0.35f } }), {}, padM);
    add ("Choir Pad", "Pads", padN, cat (padEnv, { { "a_table", tChoir }, { "a_pos", 0.3f }, { "a_uni", 3 }, { "a_detune", 0.2f }, { "l1_rate", 0.2f }, { "e1_a", 0.9f }, { "e1_s", 0.9f }, { "e1_r", 2 },
          { "rev_on", 1 }, { "rev_mix", 0.5f } }), { { sL1, dAPos, 0.3f } }, padM);
    add ("Glass Pad", "Pads", padN, cat (padEnv, { { "a_table", tGlass }, { "a_pos", 0.6f }, { "a_uni", 4 }, { "a_detune", 0.25f }, { "b_on", 1 }, { "b_table", tSpectral }, { "b_pos", 0.3f }, { "b_level", 0.4f },
          { "e1_a", 0.7f }, { "e1_r", 2.2f }, { "rev_on", 1 }, { "rev_mix", 0.55f }, { "delay_on", 1 }, { "delay_div", 5 }, { "delay_mix", 0.2f } }), {}, padM);
    add ("Evolving Pad", "Pads", padN, cat (padEnv, { { "a_table", tHarm }, { "a_pos", 0.2f }, { "l1_rate", 0.05f }, { "l2_rate", 0.11f }, { "l2_shape", 6 }, { "e1_a", 2 }, { "e1_r", 3 },
          { "rev_on", 1 }, { "rev_mix", 0.5f }, { "flt_cutoff", 5000 } }), { { sL1, dAPos, 0.7f }, { sL2, dCutoff, 0.3f } }, padM);
    add ("Ambient Wash", "Pads", padN, cat (padEnv, { { "a_table", tNoise }, { "a_pos", 0.8f }, { "a_level", 0.4f }, { "b_on", 1 }, { "b_table", tSpectral }, { "b_uni", 4 }, { "b_detune", 0.3f },
          { "flt_cutoff", 3000 }, { "e1_a", 2.5f }, { "e1_r", 4 }, { "rev_on", 1 }, { "rev_mix", 0.8f }, { "rev_size", 1 }, { "delay_on", 1 }, { "delay_div", 3 }, { "delay_mix", 0.3f },
          { "chorus_on", 1 }, { "chorus_mix", 0.3f } }), {}, padM);
    add ("Supersaw Pad", "Pads", padN, cat (padEnv, { { "a_table", tStack }, { "a_pos", 0.3f }, { "a_uni", 8 }, { "a_detune", 0.5f }, { "b_on", 1 }, { "b_pos", SAW }, { "b_oct", 1 }, { "b_uni", 6 },
          { "b_detune", 0.4f }, { "b_level", 0.4f }, { "e1_a", 0.4f }, { "e1_s", 0.9f }, { "e1_r", 1.5f }, { "flt_cutoff", 7000 }, { "rev_on", 1 }, { "rev_mix", 0.4f },
          { "hyper_on", 1 }, { "hyper_amt", 0.25f } }), {}, padM);

    // ------------------------------------------------------------------ Bells
    const std::vector<PV> bellEnv { { "e1_a", 0.001f }, { "e1_d", 1.5f }, { "e1_s", 0 }, { "e1_r", 1.2f } };
    add ("Music Box", "Bells", stdNames, cat (bellEnv, { { "a_table", tGlass }, { "a_pos", 0.35f }, { "a_oct", 1 }, { "e1_d", 1 }, { "e1_r", 1 }, { "rev_on", 1 }, { "rev_mix", 0.4f },
          { "delay_on", 1 }, { "delay_div", 8 }, { "delay_mix", 0.15f } }), {}, std4);
    add ("Crystal Bells", "Bells", stdNames, cat (bellEnv, { { "a_table", tFM }, { "a_pos", 0.6f }, { "b_on", 1 }, { "b_table", tGlass }, { "b_oct", 1 }, { "b_level", 0.3f }, { "e1_d", 2 },
          { "e1_r", 1.5f }, { "rev_on", 1 }, { "rev_mix", 0.45f }, { "chorus_on", 1 }, { "chorus_mix", 0.2f } }), {}, std4);
    add ("Church Bell", "Bells", stdNames, cat (bellEnv, { { "a_table", tFM }, { "a_pos", 0.9f }, { "a_oct", -1 }, { "e1_d", 4 }, { "e1_r", 3 }, { "rev_on", 1 }, { "rev_mix", 0.6f }, { "rev_size", 0.9f } }), {}, std4);
    add ("Plugg Bells", "Bells", stdNames, cat (bellEnv, { { "a_pos", SINE }, { "b_on", 1 }, { "b_table", tFM }, { "b_pos", 0.3f }, { "b_level", 0.45f }, { "b_oct", 1 }, { "e1_d", 0.9f },
          { "e1_r", 0.7f }, { "delay_on", 1 }, { "delay_div", 8 }, { "delay_mix", 0.3f }, { "rev_on", 1 }, { "rev_mix", 0.4f } }), {}, std4);

    // ------------------------------------------------------------------ Arps
    add ("Arp Saw Pluck", "Arps", stdNames, { { "a_uni", 3 }, { "a_detune", 0.2f }, { "flt_cutoff", 1400 }, { "flt_env", 0.6f }, { "e2_d", 0.18f }, { "e1_d", 0.3f }, { "e1_s", 0 },
          { "delay_on", 1 }, { "delay_div", 10 }, { "delay_mix", 0.25f } }, {}, std4);
    add ("Trance Gate", "Arps", { "Tone", "Gate Speed", "Space", "Grit" }, { { "a_table", tStack }, { "a_uni", 6 }, { "a_detune", 0.4f }, { "l1_shape", 4 }, { "l1_sync", 1 }, { "l1_div", 10 },
          { "e1_s", 1 }, { "rev_on", 1 }, { "rev_mix", 0.3f } }, { { sL1, dAmp, -0.9f } }, { { 0, dCutoff, 0.45f }, { 1, dL1Rate, 0.25f }, { 2, dRevMix, 0.4f }, { 3, dDist, 0.5f } });
    add ("Bouncy Arp", "Arps", stdNames, { { "a_table", tPulse }, { "a_pos", 0.4f }, { "flt_type", 0 }, { "flt_cutoff", 2500 }, { "flt_env", 0.4f }, { "e2_d", 0.15f }, { "e1_d", 0.25f },
          { "e1_s", 0.1f }, { "delay_on", 1 }, { "delay_div", 8 }, { "delay_mix", 0.3f } }, {}, std4);

    // ------------------------------------------------------------------ FX
    add ("Riser", "FX", { "Tone", "Noise", "Space", "Grit" }, { { "noise_on", 1 }, { "noise_type", 1 }, { "noise_level", 0.6f }, { "a_uni", 4 }, { "a_detune", 0.4f }, { "a_level", 0.5f },
          { "l1_shape", 2 }, { "l1_sync", 1 }, { "l1_div", 0 }, { "flt_type", 2 }, { "flt_cutoff", 300 }, { "rev_on", 1 }, { "rev_mix", 0.5f }, { "e1_s", 1 } },
        { { sL1, dPitch, 1.0f }, { sL1, dCutoff, 0.6f } }, { { 0, dCutoff, 0.4f }, { 1, dNoiseLevel, 0.4f }, { 2, dRevMix, 0.4f }, { 3, dDist, 0.6f } });
    add ("Vinyl Pad", "FX", padN, cat (padEnv, { { "a_table", tChoir }, { "a_pos", 0.5f }, { "noise_on", 1 }, { "noise_type", 2 }, { "noise_level", 0.4f }, { "flt_cutoff", 2500 }, { "dist_on", 1 },
          { "dist_type", 3 }, { "dist_drive", 0.4f }, { "dist_mix", 0.4f }, { "e1_a", 0.8f }, { "e1_r", 2 }, { "rev_on", 1 }, { "rev_mix", 0.4f } }), {}, padM);
    add ("Laser Zap", "FX", stdNames, { { "a_pos", SQR }, { "e3_a", 0.0005f }, { "e3_d", 0.15f }, { "e3_s", 0 }, { "e1_d", 0.25f }, { "e1_s", 0 }, { "e1_r", 0.1f }, { "delay_on", 1 }, { "delay_div", 10 }, { "delay_mix", 0.3f } },
        { { sEnv3, dPitch, 1.0f } }, std4);
    add ("Dark Drone", "FX", padN, cat (padEnv, { { "a_table", tGrowl }, { "a_pos", 0.3f }, { "a_uni", 3 }, { "a_detune", 0.2f }, { "a_oct", -1 }, { "b_on", 1 }, { "b_table", tNoise }, { "b_pos", 0.7f }, { "b_level", 0.3f },
          { "l1_rate", 0.05f }, { "flt_cutoff", 600 }, { "flt_res", 0.4f }, { "e1_a", 3 }, { "e1_s", 1 }, { "e1_r", 4 }, { "rev_on", 1 }, { "rev_mix", 0.6f } }), { { sL1, dAPos, 0.4f } }, padM);

    // ------------------------------------------------------------------ Strings & Brass
    add ("Synth Strings", "Strings & Brass", padN, { { "a_uni", 5 }, { "a_detune", 0.3f }, { "flt_cutoff", 3500 }, { "l1_rate", 5 }, { "l1_retrig", 0 }, { "e1_a", 0.35f }, { "e1_s", 0.9f }, { "e1_r", 0.8f },
          { "chorus_on", 1 }, { "chorus_mix", 0.4f }, { "rev_on", 1 }, { "rev_mix", 0.4f } }, { { sL1, dAPitch, 0.003f } }, padM);
    add ("Brass Stab", "Strings & Brass", stdNames, { { "a_uni", 3 }, { "a_detune", 0.15f }, { "flt_cutoff", 700 }, { "flt_env", 0.55f }, { "e2_a", 0.03f }, { "e2_d", 0.3f }, { "e2_s", 0.3f },
          { "e1_a", 0.02f }, { "e1_d", 0.4f }, { "e1_s", 0.7f }, { "e1_r", 0.2f }, { "rev_on", 1 }, { "rev_mix", 0.2f } }, {}, std4);
    add ("Orchestra Hit", "Strings & Brass", stdNames, { { "a_table", tStack }, { "a_pos", 0.8f }, { "a_uni", 4 }, { "a_detune", 0.3f }, { "b_on", 1 }, { "b_table", tChoir }, { "b_level", 0.5f },
          { "noise_on", 1 }, { "noise_level", 0.15f }, { "e1_d", 0.6f }, { "e1_s", 0 }, { "e1_r", 0.5f }, { "rev_on", 1 }, { "rev_mix", 0.5f }, { "rev_size", 0.8f }, { "eq_on", 1 }, { "eq_low", 3 } }, {}, std4);
    // level matching: every preset peaks around the same loudness (measured with the test harness --calibrate)
    static const std::vector<std::pair<const char*, float>> masters {
        { "Init", 2.8f },
        { "808 Classic", -1.8f },
        { "808 Distorted", -4.8f },
        { "808 Rage", -4.3f },
        { "808 Long Slide", -3.4f },
        { "808 Punchy Short", -3.1f },
        { "808 Fuzz", -8.4f },
        { "808 Clean Sub", 5.1f },
        { "808 Reese", -1.1f },
        { "Sub Bass", 5.4f },
        { "Reese Bass", 6.2f },
        { "Wobble Bass", 5.6f },
        { "Hyperpop Bass", -3.1f },
        { "Plugg Bass", 7.5f },
        { "Growl Bass", -4.1f },
        { "Rage Lead", -9.5f },
        { "Carti Synth", 7.2f },
        { "Hyperpop Lead", -10.3f },
        { "Plugg Lead", 0.9f },
        { "Future Lead", -2.4f },
        { "Glide Lead", 2.6f },
        { "Talkbox Lead", 11.3f },
        { "Chiptune Square", 8.4f },
        { "Screamer", -6.7f },
        { "Emo Guitar Lead", -6.6f },
        { "Bell Pluck", -1.3f },
        { "Pluggnb Pluck", -2.6f },
        { "Keys Pluck", -0.8f },
        { "Glass Pluck", -1.5f },
        { "Digital Pluck", 1.8f },
        { "Kalimba", -4.0f },
        { "Marimba", 2.6f },
        { "Harp Pluck", -1.4f },
        { "Dream Rhodes", -6.8f },
        { "Lo-fi Keys", -3.0f },
        { "Organ", 1.9f },
        { "Soft Keys", -5.2f },
        { "Wurly", -5.7f },
        { "Toy Piano", -1.5f },
        { "Ethereal Pad", 0.0f },
        { "Dark Pad", -2.1f },
        { "Warm Analog Pad", -3.2f },
        { "Choir Pad", -0.8f },
        { "Glass Pad", -4.0f },
        { "Evolving Pad", 1.4f },
        { "Ambient Wash", 4.4f },
        { "Supersaw Pad", -2.9f },
        { "Music Box", -1.5f },
        { "Crystal Bells", 0.4f },
        { "Church Bell", -0.8f },
        { "Plugg Bells", -4.1f },
        { "Arp Saw Pluck", 4.6f },
        { "Trance Gate", -2.1f },
        { "Bouncy Arp", 11.3f },
        { "Riser", 0.3f },
        { "Vinyl Pad", 4.7f },
        { "Laser Zap", 1.5f },
        { "Dark Drone", 6.7f },
        { "Synth Strings", -1.0f },
        { "Brass Stab", -2.4f },
        { "Orchestra Hit", 0.8f },
    };
    for (auto& p : L)
        for (auto& m : masters)
            if (p.name == m.first) p.values.push_back ({ "master", m.second });
    for (auto& p : L)
        if (p.name == "Talkbox Lead" || p.name == "Bouncy Arp" || p.name == "Chiptune Square" || p.name == "Carti Synth") p.values.push_back ({ "a_level", 1.0f });
    return L;
}

inline const std::vector<Preset>& presets() { static const auto p = buildPresets(); return p; }

inline juce::StringArray presetCategories()
{
    juce::StringArray c;
    for (auto& p : presets()) c.addIfNotAlreadyThere (p.category);
    return c;
}
} // namespace gs
