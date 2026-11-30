#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets.h"
#include "AssistSession.h"
#include <map>

using namespace juce;

GhostMixProcessor::GhostMixProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", AudioChannelSet::stereo(), true)
                          .withOutput ("Output", AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "GhostMix", createLayout())
{
    loadRole (0, 0, true);
    linkSlot = gm::Link::get().acquire (this);
    linkSc.assign ((size_t) gm::LinkSlot::ringSize, 0.0f);
    assistSession = std::make_unique<gm::AssistSession> (*this);
    startTimer (1000);
}

GhostMixProcessor::~GhostMixProcessor()
{
    stopTimer();
    cancelPendingUpdate();
    assistSession.reset();                 // stops a running analysis before our slot goes away
    gm::Link::get().release (linkSlot);
}

gm::AssistSession& GhostMixProcessor::assist() { return *assistSession; }

const StringArray& GhostMixProcessor::assistParamIds()
{
    static const StringArray ids { "a_on", "a_allow", "a1_f", "a1_g", "a1_q", "a2_f", "a2_g", "a2_q", "a3_f", "a3_g", "a3_q", "duck_src" };
    return ids;
}

AudioProcessorValueTreeState::ParameterLayout GhostMixProcessor::createLayout()
{
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto fl = [&p] (const char* id, const char* name, float lo, float hi, float def, std::function<String (float)> fmt, float centre = 0, float step = 0) {
        NormalisableRange<float> r (lo, hi, step);
        if (centre > lo && centre < hi) r.setSkewForCentre (centre);
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
            AudioParameterFloatAttributes().withStringFromValueFunction ([fmt] (float v, int) { return fmt (v); })));
    };
    auto on = [&p] (const char* id, const char* name, bool def = false) { p.push_back (std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def)); };
    auto ch = [&p] (const char* id, const char* name, StringArray items, int def) { p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { id, 1 }, name, items, def)); };
    auto dB = [] (float v) { return (v > 0.05f ? "+" : "") + String (v, 1) + " dB"; };
    auto hz = [] (float v) { return v >= 1000 ? String (v / 1000.0f, v >= 10000 ? 1 : 2) + " kHz" : String (roundToInt (v)) + " Hz"; };
    auto ms = [] (float v) { return String (v, v < 10 ? 1 : 0) + " ms"; };
    auto pct = [] (float v) { return String (roundToInt (v)) + " %"; };
    auto bip = [] (float v) { const int i = roundToInt (v); return i == 0 ? String ("0") : (i > 0 ? "+" : "") + String (i); };
    auto panF = [] (float v) { const int i = roundToInt (v); return i == 0 ? String ("C") : (i < 0 ? String (-i) + " L" : String (i) + " R"); };

    // macros
    fl ("m_punch", "Punch", -100, 100, 0, bip);
    fl ("m_body", "Body", -100, 100, 0, bip);
    fl ("m_bright", "Bright", -100, 100, 0, bip);
    fl ("m_smooth", "Smooth", -100, 100, 0, bip);
    fl ("m_grit", "Grit", 0, 100, 0, pct);
    fl ("m_space", "Space", -100, 100, 0, bip);
    fl ("m_width", "Width", -100, 100, 0, bip);
    fl ("trim", "Input Trim", -24, 24, 0, dB);
    fl ("out", "Output", -24, 24, 0, dB);
    on ("compare", "Compare (bypass, level-matched)");
    // gate + filters + EQ
    on ("gate_on", "Gate"); fl ("gate_thr", "Gate Threshold", -80, 0, -50, dB); fl ("gate_range", "Gate Range", 0, 40, 20, dB);
    on ("hp_on", "Low Cut"); fl ("hp_freq", "Low Cut Freq", 20, 1000, 30, hz, 150); ch ("hp_slope", "Low Cut Slope", { "12 dB/oct", "24 dB/oct", "48 dB/oct" }, 1);
    on ("lp_on", "High Cut"); fl ("lp_freq", "High Cut Freq", 1000, 22000, 20000, hz, 8000);
    on ("eq_on", "EQ");
    fl ("ls_f", "Low Shelf Freq", 30, 500, 100, hz, 120); fl ("ls_g", "Low Shelf", -12, 12, 0, dB);
    fl ("b1_f", "Low-Mid Freq", 80, 2000, 300, hz, 400); fl ("b1_g", "Low-Mid", -12, 12, 0, dB); fl ("b1_q", "Low-Mid Q", 0.3f, 6, 1.4f, [] (float v) { return String (v, 2); }, 1.5f);
    fl ("b2_f", "High-Mid Freq", 500, 12000, 3500, hz, 3000); fl ("b2_g", "High-Mid", -12, 12, 0, dB); fl ("b2_q", "High-Mid Q", 0.3f, 6, 1.0f, [] (float v) { return String (v, 2); }, 1.5f);
    fl ("hs_f", "High Shelf Freq", 2000, 18000, 10000, hz, 8000); fl ("hs_g", "High Shelf", -12, 12, 0, dB);
    // dynamics
    on ("ds_on", "De-Esser"); fl ("ds_freq", "De-Ess Freq", 3000, 12000, 6500, hz, 6500); fl ("ds_amt", "De-Ess Amount", 0, 100, 50, pct);
    on ("c_on", "Compressor"); fl ("c_thr", "Threshold", -60, 0, -18, dB); fl ("c_ratio", "Ratio", 1, 20, 4, [] (float v) { return String (v, 1) + ":1"; }, 4);
    fl ("c_att", "Attack", 0.1f, 100, 10, ms, 10); fl ("c_rel", "Release", 10, 1000, 100, ms, 120); fl ("c_makeup", "Makeup", 0, 24, 0, dB); fl ("c_mix", "Comp Mix", 0, 100, 100, pct);
    on ("tr_on", "Transient Shaper"); fl ("tr_att", "Attack Punch", -100, 100, 0, bip); fl ("tr_sus", "Sustain", -100, 100, 0, bip);
    // color & space
    on ("sat_on", "Saturation"); ch ("sat_type", "Saturation Type", { "Tape", "Tube", "Fuzz", "Hard Clip" }, 0);
    fl ("sat_drive", "Drive", 0, 36, 6, dB); fl ("sat_mix", "Saturation Mix", 0, 100, 50, pct);
    on ("mono", "Mono"); fl ("width", "Stereo Width", 0, 200, 100, pct); fl ("pan", "Pan", -100, 100, 0, panF);
    ch ("mono_bass", "Mono Bass", { "Off", "Below 80 Hz", "Below 120 Hz", "Below 150 Hz", "Below 200 Hz" }, 0);
    on ("rev_on", "Reverb"); ch ("rev_type", "Reverb Type", { "Plate", "Room", "Hall", "Drown (dark)" }, 0);
    fl ("rev_mix", "Reverb Amount", 0, 100, 15, pct); fl ("rev_pre", "Pre-delay", 0, 250, 20, ms); fl ("rev_tone", "Reverb Tone", 1000, 16000, 6000, hz, 5000);
    on ("dly_on", "Delay"); ch ("dly_time", "Delay Time", { "1/32", "1/16", "1/8T", "1/8", "1/8D", "1/4T", "1/4", "1/4D", "1/2", "1 bar" }, 4);
    fl ("dly_fb", "Feedback", 0, 95, 25, pct); fl ("dly_mix", "Delay Amount", 0, 100, 12, pct); fl ("dly_tone", "Delay Tone", 1000, 16000, 5000, hz, 5000);
    on ("dly_ping", "Ping-Pong", true);
    // output
    on ("duck_on", "Sidechain Duck"); fl ("duck_amt", "Duck Depth", 0, 12, 4, dB); fl ("duck_rel", "Duck Release", 30, 500, 100, ms, 120);
    on ("mb_on", "Multiband"); fl ("mb_low", "Low Band Thresh", -40, 0, -18, dB); fl ("mb_mid", "Mid Band Thresh", -40, 0, -16, dB); fl ("mb_high", "High Band Thresh", -40, 0, -20, dB);
    on ("clip_on", "Clipper"); fl ("clip_amt", "Clip Amount", 0, 6, 1, dB);
    on ("lim_on", "Limiter"); fl ("lim_ceil", "Ceiling", -3, 0, -1, [] (float v) { return String (v, 1) + " dBTP"; });
    fl ("lim_drive", "Limiter Drive", 0, 24, 0, dB); fl ("lim_rel", "Limiter Release", 20, 500, 80, ms, 100);
    fl ("lim_target", "Master Target", -16, -6, -11, [] (float v) { return String (v, 1) + " LUFS"; }, 0, 0.5f);
    // ASSIST (its own tab): fix bands it sets, separate from the preset EQ, and the linked sidechain source
    on ("a_on", "ASSIST Fixes", true);
    on ("a_allow", "Let ASSIST Change This Track", true);
    const float aDefF[] = { 60, 300, 3000 };
    for (int k = 0; k < 3; ++k)
    {
        static const char* ids[3][3] = { { "a1_f", "a1_g", "a1_q" }, { "a2_f", "a2_g", "a2_q" }, { "a3_f", "a3_g", "a3_q" } };
        static const char* names[3][3] = { { "ASSIST Fix 1 Freq", "ASSIST Fix 1 Gain", "ASSIST Fix 1 Q" }, { "ASSIST Fix 2 Freq", "ASSIST Fix 2 Gain", "ASSIST Fix 2 Q" },
                                           { "ASSIST Fix 3 Freq", "ASSIST Fix 3 Gain", "ASSIST Fix 3 Q" } };
        fl (ids[k][0], names[k][0], 20, 20000, aDefF[k], hz, 1000);
        fl (ids[k][1], names[k][1], -12, 12, 0, dB);
        fl (ids[k][2], names[k][2], 0.3f, 8, 1, [] (float v) { return String (v, 2); }, 1.5f);
    }
    ch ("duck_src", "Duck Source", { "Sidechain input", "Linked: Kick" }, 0);
    return { p.begin(), p.end() };
}

bool GhostMixProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    const bool ok = (in == AudioChannelSet::mono() || in == AudioChannelSet::stereo()) && (out == AudioChannelSet::mono() || out == AudioChannelSet::stereo());
    if (! ok) return false;
    if (l.inputBuses.size() > 1)
    {
        const auto sc = l.getChannelSet (true, 1);
        if (! (sc.isDisabled() || sc == AudioChannelSet::mono() || sc == AudioChannelSet::stereo())) return false;
    }
    return true;
}

int GhostMixProcessor::getNumPrograms() { return (int) gmpresets::roles().size(); }
const String GhostMixProcessor::getProgramName (int i)
{
    const auto& r = gmpresets::roles();
    return isPositiveAndBelow (i, (int) r.size()) ? String (r[(size_t) i].name) : String();
}
float GhostMixProcessor::getRoleTarget() const
{
    if (isMasterRole()) return apvts.getRawParameterValue ("lim_target")->load();
    return gmpresets::roles()[(size_t) role].target;
}
bool GhostMixProcessor::isMasterRole() const { return String (gmpresets::roles()[(size_t) role].name) == "Master"; }

void GhostMixProcessor::setParam (const char* id, float value)
{
    if (auto* prm = apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (value));
}

void GhostMixProcessor::loadRole (int r, int s, bool resetMacrosAndGain)
{
    const auto& list = gmpresets::roles();
    if (! isPositiveAndBelow (r, (int) list.size())) return;
    role = r; style = jlimit (0, 3, s);
    apvts.state.setProperty ("role", role, nullptr);
    apvts.state.setProperty ("style", style, nullptr);
    static const StringArray keepAlways = [] { StringArray a { "compare", "lim_target" }; a.addArray (assistParamIds()); return a; }();
    static const StringArray keepIfNoReset { "m_punch", "m_body", "m_bright", "m_smooth", "m_grit", "m_space", "m_width", "trim", "out" };
    std::map<String, float> v;
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
        {
            const auto id = rp->getParameterID();
            if (keepAlways.contains (id) || (! resetMacrosAndGain && keepIfNoReset.contains (id))) continue;
            v[id] = rp->convertFrom0to1 (rp->getDefaultValue());
        }
    for (const auto& [id, val] : list[(size_t) r].values) v[id] = val;
    const bool master = String (list[(size_t) r].name) == "Master";
    // styles: small, predictable twists on the template
    auto has = [&v] (const char* id) { return v[id] > 0.5f; };
    if (style == 1) // Clean
    {
        v["sat_on"] = 0; if (! master) v["clip_on"] = 0; else v["clip_amt"] = 0.5f;
        v["tr_att"] *= 0.5f; v["rev_mix"] *= 0.6f; v["dly_mix"] *= 0.6f;
        if (has ("lp_on")) v["lp_freq"] = std::max (v["lp_freq"], 16000.0f);
        if (master) v["hs_g"] = 0;
    }
    else if (style == 2) // Bright & Modern
    {
        v["eq_on"] = 1;
        if (std::abs (v["hs_g"]) < 0.01f) v["hs_f"] = master ? 12000.0f : 10000.0f;
        v["hs_g"] = master ? 1.5f : v["hs_g"] + 2.0f;
        if (has ("lp_on")) v["lp_freq"] = std::max (v["lp_freq"], 16000.0f);
    }
    else if (style == 3) // Dark & Heavy
    {
        if (has ("lp_on")) v["lp_freq"] *= 0.8f; else if (! master) { v["lp_on"] = 1; v["lp_freq"] = 14000; }
        v["eq_on"] = 1; v["hs_g"] -= 1.5f;
        if (has ("sat_on")) v["sat_drive"] += 4; else if (! master) { v["sat_on"] = 1; v["sat_drive"] = 6; v["sat_mix"] = 20; }
        if (has ("clip_on")) v["clip_amt"] += 1;
    }
    // artist sound on top
    const auto& arts = gmpresets::artists();
    if (isPositiveAndBelow (artist, (int) arts.size()) && artist > 0)
    {
        const String cat = list[(size_t) r].category, nm = list[(size_t) r].name;
        const bool vocal = cat == "Vocals" && nm != "Vocal Bus";
        const bool isBlank = nm.startsWith ("Blank");
        std::map<String, float> a;
        for (const auto& [id, val] : arts[(size_t) artist].values) a[id] = val;
        if (vocal)
        {
            for (const auto& [id, val] : a)
            {
                if (id == "mono" && nm == "Backing Vocals") continue;          // backing stacks stay wide
                v[id] = val;
            }
            if (a.count ("hp_freq")) v["hp_on"] = 1;
            if (a.count ("b1_g") || a.count ("b2_g") || a.count ("hs_g")) v["eq_on"] = 1;
            if (a.count ("b1_g")) { v["b1_f"] = 300; v["b1_q"] = 1.4f; }
            if (a.count ("hs_g") && ! a.count ("hs_f")) v["hs_f"] = 10000;
        }
        else if (! master && ! isBlank)
        {
            // just the vibe, scaled so the beat doesn't drown
            if (a.count ("sat_on") && a["sat_on"] > 0.5f)
            {
                v["sat_on"] = 1; v["sat_type"] = a["sat_type"];
                v["sat_drive"] = std::max (v["sat_drive"], a["sat_drive"] * 0.6f);
                v["sat_mix"] = std::max (v["sat_mix"], a["sat_mix"] * 0.7f);
            }
            if (a.count ("rev_on") && a["rev_on"] > 0.5f)
            {
                v["rev_on"] = 1; v["rev_type"] = a["rev_type"];
                v["rev_mix"] = std::max (v["rev_mix"], a["rev_mix"] * 0.6f);
                if (a.count ("rev_tone")) v["rev_tone"] = a["rev_tone"];
                if (a.count ("rev_pre")) v["rev_pre"] = a["rev_pre"];
            }
            if (a.count ("dly_on") && a["dly_on"] > 0.5f && v["dly_on"] > 0.5f)
            {
                v["dly_time"] = a["dly_time"]; v["dly_mix"] = std::max (v["dly_mix"], a["dly_mix"] * 0.5f);
            }
            if (a.count ("hs_g") && std::abs (a["hs_g"]) > 0.01f)
            {
                v["eq_on"] = 1; if (std::abs (v["hs_g"]) < 0.01f) v["hs_f"] = 10000;
                v["hs_g"] += a["hs_g"] * 0.5f;
            }
            if (a.count ("lp_freq") && v["lp_on"] > 0.5f) v["lp_freq"] = std::min (v["lp_freq"], a["lp_freq"] * 1.2f);
        }
        else if (master && a.count ("hs_g")) v["hs_g"] += a["hs_g"] * 0.3f;
    }
    for (const auto& [id, val] : v) setParam (id.toRawUTF8(), val);
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

void GhostMixProcessor::setArtist (int a)
{
    artist = jlimit (0, (int) gmpresets::artists().size() - 1, a);
    apvts.state.setProperty ("artist", artist, nullptr);
    loadRole (role, style, false);
}

gm::StripParams GhostMixProcessor::effectiveParams()
{
    auto g = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    auto b = [&g] (const char* id) { return g (id) > 0.5f; };
    gm::StripParams p;
    p.trimDb = g ("trim"); p.outDb = g ("out"); p.mono = b ("mono");
    p.gateOn = b ("gate_on"); p.gateThr = g ("gate_thr"); p.gateRange = g ("gate_range");
    p.hpOn = b ("hp_on"); p.hpFreq = g ("hp_freq"); p.hpOrder = (int) g ("hp_slope") == 0 ? 2 : (int) g ("hp_slope") == 1 ? 4 : 8;
    p.lpOn = b ("lp_on"); p.lpFreq = g ("lp_freq");
    p.eqOn = b ("eq_on"); p.lsF = g ("ls_f"); p.lsG = g ("ls_g"); p.b1F = g ("b1_f"); p.b1G = g ("b1_g"); p.b1Q = g ("b1_q");
    p.b2F = g ("b2_f"); p.b2G = g ("b2_g"); p.b2Q = g ("b2_q"); p.hsF = g ("hs_f"); p.hsG = g ("hs_g");
    p.dsOn = b ("ds_on"); p.dsFreq = g ("ds_freq"); p.dsAmt = g ("ds_amt");
    p.compOn = b ("c_on"); p.cThr = g ("c_thr"); p.cRatio = g ("c_ratio"); p.cAtt = g ("c_att"); p.cRel = g ("c_rel"); p.cMakeup = g ("c_makeup"); p.cMix = g ("c_mix") / 100;
    p.trOn = b ("tr_on"); p.trAtt = g ("tr_att") / 100; p.trSus = g ("tr_sus") / 100;
    p.satOn = b ("sat_on"); p.satType = (int) g ("sat_type"); p.satDrive = g ("sat_drive"); p.satMix = g ("sat_mix") / 100;
    p.duckOn = b ("duck_on"); p.duckAmt = g ("duck_amt"); p.duckRel = g ("duck_rel");
    p.width = g ("width") / 100; p.pan = g ("pan") / 100;
    static const int mbHz[] = { 0, 80, 120, 150, 200 };
    p.monoBass = mbHz[jlimit (0, 4, (int) g ("mono_bass"))];
    p.revOn = b ("rev_on"); p.revType = (int) g ("rev_type"); p.revMix = g ("rev_mix") / 100; p.revPre = g ("rev_pre"); p.revTone = g ("rev_tone");
    p.dlyOn = b ("dly_on"); p.dlyTime = (int) g ("dly_time"); p.dlyFb = g ("dly_fb") / 100; p.dlyMix = g ("dly_mix") / 100; p.dlyTone = g ("dly_tone"); p.dlyPing = b ("dly_ping");
    p.mbOn = b ("mb_on"); p.mbLow = g ("mb_low"); p.mbMid = g ("mb_mid"); p.mbHigh = g ("mb_high");
    p.clipOn = b ("clip_on"); p.clipAmt = g ("clip_amt");
    p.limOn = b ("lim_on"); p.limCeil = g ("lim_ceil"); p.limDrive = g ("lim_drive"); p.limRel = g ("lim_rel");
    p.assistOn = b ("a_on");
    p.aF[0] = g ("a1_f"); p.aG[0] = g ("a1_g"); p.aQ[0] = g ("a1_q");
    p.aF[1] = g ("a2_f"); p.aG[1] = g ("a2_g"); p.aQ[1] = g ("a2_q");
    p.aF[2] = g ("a3_f"); p.aG[2] = g ("a3_g"); p.aQ[2] = g ("a3_q");

    // ---------------------------------------------------------------- macros
    const float punch = g ("m_punch") / 100, body = g ("m_body") / 100, bright = g ("m_bright") / 100, smooth = g ("m_smooth") / 100;
    const float grit = g ("m_grit") / 100, space = g ("m_space") / 100, width = g ("m_width") / 100;
    if (std::abs (punch) > 0.001f)
    {
        p.trOn = true;
        p.trAtt = jlimit (-1.0f, 1.0f, p.trAtt + punch * (punch > 0 ? 0.6f : 0.5f));
        p.cAtt = jlimit (0.1f, 100.0f, p.cAtt * (1.0f + (punch > 0 ? punch : punch * 0.5f)));
    }
    if (std::abs (body) > 0.001f)
    {
        if (! p.eqOn) { p.eqOn = true; p.lsF = 120; p.b1F = 300; p.lsG = p.b1G = p.b2G = p.hsG = 0; }
        p.lsG += body * 4.0f; p.b1G += body * 1.0f;
    }
    if (std::abs (bright) > 0.001f)
    {
        if (! p.eqOn) { p.eqOn = true; p.lsG = p.b1G = p.b2G = p.hsG = 0; p.b2F = 3500; p.hsF = 10000; }
        p.hsG += bright * 4.0f; p.b2G += bright * 1.5f;
    }
    if (std::abs (smooth) > 0.001f)
    {
        if (! p.compOn && smooth > 0) { p.compOn = true; p.cThr = -22; p.cRatio = 2.5f; p.cAtt = 15; p.cRel = 120; p.cMakeup = 2; p.cMix = 1; }
        if (p.compOn) { p.cThr -= smooth * 8.0f; p.cMakeup += smooth * 3.0f; }
        if (p.dsOn) p.dsAmt = jlimit (0.0f, 100.0f, p.dsAmt + smooth * 30.0f);
    }
    if (grit > 0.001f)
    {
        if (! p.satOn) { p.satOn = true; p.satType = 0; p.satDrive = 4; p.satMix = 0.2f; }
        p.satDrive += grit * 18.0f; p.satMix = jlimit (0.0f, 1.0f, p.satMix + grit * 0.5f);
    }
    if (std::abs (space) > 0.001f)
    {
        if (! p.revOn && space > 0) { p.revOn = true; p.revType = 2; p.revMix = 0; p.revPre = 25; p.revTone = 6000; }
        p.revMix = jlimit (0.0f, 1.0f, p.revMix * (1.0f + space) + std::max (0.0f, space) * 0.12f);
        if (p.dlyOn) p.dlyMix = jlimit (0.0f, 1.0f, p.dlyMix * (1.0f + space));
    }
    if (std::abs (width) > 0.001f && ! p.mono) p.width = jlimit (0.0f, 2.0f, p.width + width * 0.6f);
    return p;
}

void GhostMixProcessor::prepareToPlay (double sr, int block)
{
    currentSr = sr;
    const int maxB = jmax (block, 32);
    strip.prepare (sr, maxB);
    work.setSize (2, maxB);
    dryL.assign ((size_t) maxB, 0.0f); dryR.assign ((size_t) maxB, 0.0f);
    if ((int) linkSc.size() < maxB) linkSc.assign ((size_t) maxB, 0.0f);
    monitor.mode = -1;
    inLoud.prepare (sr); outLoud.prepare (sr); dryLoud.prepare (sr);
    for (auto& d : dryDelay) d.prepare (strip.latency() + 8);
    setLatencySamples (strip.latency());
    matchGain = 1.0f;
}

void GhostMixProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n == 0) return;
    if (work.getNumSamples() < n) work.setSize (2, n, false, false, true);
    auto main = getBusBuffer (buffer, true, 0);
    const int inCh = main.getNumChannels();
    // copy main input to a stereo work buffer
    work.copyFrom (0, 0, main, 0, 0, n);
    work.copyFrom (1, 0, main, inCh > 1 ? 1 : 0, 0, n);

    const float* scPtr[2] = { nullptr, nullptr };
    const float* const* sc = nullptr;
    if (getBusCount (true) > 1 && getBus (true, 1) != nullptr && getBus (true, 1)->isEnabled())
    {
        auto side = getBusBuffer (buffer, true, 1);
        if (side.getNumChannels() > 0)
        {
            scPtr[0] = side.getReadPointer (0); scPtr[1] = side.getReadPointer (side.getNumChannels() > 1 ? 1 : 0);
            sc = scPtr;
        }
    }
    realSidechain.store (sc != nullptr);
    // linked duck: key from the Kick's GhostMix, no routing needed
    if (apvts.getRawParameterValue ("duck_on")->load() > 0.5f && apvts.getRawParameterValue ("duck_src")->load() > 0.5f && n <= (int) linkSc.size())
    {
        const int src = duckSourceSlot.load();
        if (auto* s = gm::Link::get().slot (src); s != nullptr && s != linkSlot && s->used.load())
        {
            s->readLatest (linkSc.data(), n);
            scPtr[0] = scPtr[1] = linkSc.data();
            sc = scPtr;
        }
    }

    // raw input loudness (for Auto Level) and delayed dry copy (for level-matched compare)
    float* L = work.getWritePointer (0); float* R = work.getWritePointer (1);
    for (int i = 0; i < n; ++i) inLoud.push (L[i], R[i]);
    // keep the dry signal (delayed to match the strip's latency)
    const int lat = strip.latency();
    auto& dl = dryL; auto& dr = dryR;
    if ((int) dl.size() < n) { dl.resize ((size_t) n); dr.resize ((size_t) n); }
    for (int i = 0; i < n; ++i)
    {
        dryDelay[0].push (L[i]); dryDelay[1].push (R[i]);
        dl[(size_t) i] = dryDelay[0].readInt (lat + 1); dr[(size_t) i] = dryDelay[1].readInt (lat + 1);
        dryLoud.push (dl[(size_t) i], dr[(size_t) i]);
    }

    double bpm = 120.0;
    bool playing = true; juce::int64 hostTime = -1;
    if (auto* ph = getPlayHead()) if (auto pos = ph->getPosition())
    {
        if (auto bp = pos->getBpm()) bpm = *bp;
        playing = pos->getIsPlaying();
        if (auto ts = pos->getTimeInSamples()) hostTime = *ts;
    }

    const auto params = effectiveParams();
    strip.process (work, n, sc, params, bpm, meters);
    for (int i = 0; i < n; ++i) outLoud.push (L[i], R[i]);

    runLearn (n);

    // compare: dry signal at the processed signal's loudness
    const bool cmp = apvts.getRawParameterValue ("compare")->load() > 0.5f;
    const double wet = outLoud.shortTerm(), dryS = dryLoud.shortTerm();
    const float target = (wet > -70 && dryS > -70) ? gm::dbToGain ((float) jlimit (-24.0, 24.0, wet - dryS)) : 1.0f;
    for (int i = 0; i < n; ++i)
    {
        matchGain += (target - matchGain) * 0.0002f;
        if (cmp) { L[i] = dl[(size_t) i] * matchGain; R[i] = dr[(size_t) i] * matchGain; }
    }

    // ASSIST: publish for linked ducking, capture for analysis, energy scan (all on the processed signal)
    if (linkSlot != nullptr)
    {
        linkSlot->publish (L, R, n);
        linkSlot->capture (L, R, n, playing, hostTime);
    }
    if (scanOn.load() && playing)
    {
        scanAccum += n;
        if (scanAccum >= (int) (currentSr * 0.5))
        {
            scanAccum = 0;
            const int c = scanCount.load();
            if (c < scanMax) { scanVals[c] = (float) outLoud.shortTerm(); scanCount.store (c + 1); }
            else scanOn.store (false);
        }
    }
    // translation check (master only, never saved)
    const int mon = isMasterRole() ? monitorMode.load() : 0;
    if (mon != monitor.mode) monitor.set (mon, currentSr);
    if (mon > 0)
    {
        monitor.process (L, R, n);
        const float left = monitorSecondsLeft.load() - (float) (n / currentSr);
        monitorSecondsLeft.store (left);
        if (left <= 0) monitorMode.store (0);
    }

    auto out = getBusBuffer (buffer, false, 0);
    if (out.getNumChannels() >= 2) { out.copyFrom (0, 0, work, 0, 0, n); out.copyFrom (1, 0, work, 1, 0, n); }
    else if (out.getNumChannels() == 1) { out.copyFrom (0, 0, work, 0, 0, n); out.addFrom (0, 0, work, 1, 0, n); out.applyGain (0, 0, n, 0.5f); }
    for (int c = out.getNumChannels(); c < buffer.getNumChannels(); ++c) buffer.clear (c, 0, n);
}

// ------------------------------------------------------------------ Auto Level
void GhostMixProcessor::runLearn (int n)
{
    if (learnCancel.exchange (false)) { learnPhase.store (0); learnProgress.store (0); inLoud.integrating = outLoud.integrating = false; }
    if (learnRequest.exchange (false))
    {
        learnWasMaster.store (isMasterRole());
        learnPhase.store (isMasterRole() ? 3 : 1);
        inLoud.startIntegrating(); outLoud.startIntegrating();
        phaseSeconds = 0; settle = 0;
    }
    const int ph = learnPhase.load();
    if (ph == 0) return;
    if (settle > 0) { settle -= n; if (settle <= 0) { inLoud.startIntegrating(); outLoud.startIntegrating(); } return; }
    double active = 0;
    const float target = getRoleTarget();
    if (ph == 1)
    {
        const double inL = inLoud.integrated (&active);
        learnProgress.store ((float) jmin (1.0, active / 5.0));
        if (active >= 5.0)
        {
            learnInLufs.store ((float) inL);
            const float trim = jlimit (-24.0f, 24.0f, (float) (-20.0 - inL));
            pendingTrim.store (trim); pendingWhat.fetch_or (1); triggerAsyncUpdate();
            learnTrimSet.store (trim);
            learnPhase.store (2); learnProgress.store (0); settle = (int) (0.4 * currentSr);
        }
    }
    else if (ph == 2 || ph == 3)
    {
        const double outL = outLoud.integrated (&active);
        learnProgress.store ((float) jmin (1.0, active / 4.0));
        if (active >= 4.0)
        {
            learnOutLufs.store ((float) outL);
            if (ph == 2)
            {
                const float o = jlimit (-24.0f, 24.0f, apvts.getRawParameterValue ("out")->load() + (float) (target - outL));
                pendingOut.store (o); pendingWhat.fetch_or (2); triggerAsyncUpdate();
                learnOutSet.store (o);
                learnPhase.store (0); learnProgress.store (1); learnDoneCount.fetch_add (1);
            }
            else
            {
                const float cur = apvts.getRawParameterValue ("lim_drive")->load();
                const float d = jlimit (0.0f, 24.0f, cur + (float) (target - outL));
                pendingDrive.store (d); pendingWhat.fetch_or (4); triggerAsyncUpdate();
                learnOutSet.store (d);
                // one refinement pass if we were far off (the limiter isn't linear)
                if (std::abs (target - outL) > 1.0 && phaseSeconds < 1.0) { phaseSeconds = 2.0; settle = (int) (0.4 * currentSr); learnProgress.store (0); }
                else { learnPhase.store (0); learnProgress.store (1); learnDoneCount.fetch_add (1); }
            }
        }
    }
}

void GhostMixProcessor::handleAsyncUpdate()
{
    const int what = pendingWhat.exchange (0);
    if (what & 1) setParam ("trim", pendingTrim.load());
    if (what & 2) setParam ("out", pendingOut.load());
    if (what & 4) setParam ("lim_drive", pendingDrive.load());
}

void GhostMixProcessor::getStateInformation (MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("role", role, nullptr);
    state.setProperty ("style", style, nullptr);
    state.setProperty ("artist", artist, nullptr);
    assistSession->saveState (state);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void GhostMixProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = ValueTree::fromXml (*xml);
            role = jlimit (0, getNumPrograms() - 1, (int) tree.getProperty ("role", 0));
            style = jlimit (0, 3, (int) tree.getProperty ("style", 0));
            artist = jlimit (0, (int) gmpresets::artists().size() - 1, (int) tree.getProperty ("artist", 0));
            assistSession->loadState (tree);   // also removes its child so apvts only sees parameters
            apvts.replaceState (tree);
        }
}

// ------------------------------------------------------------------ ASSIST helpers
float GhostMixProcessor::getParamValue (const String& id) const
{
    if (auto* v = apvts.getRawParameterValue (id)) return v->load();
    return 0;
}
String GhostMixProcessor::getRoleName() const { return gmpresets::roles()[(size_t) role].name; }
String GhostMixProcessor::getTrackName() const
{
    const SpinLock::ScopedLockType l (trackLock);
    return trackName.isNotEmpty() ? trackName : getRoleName();
}
Colour GhostMixProcessor::getTrackColour() const { const SpinLock::ScopedLockType l (trackLock); return trackColour; }
void GhostMixProcessor::updateTrackProperties (const TrackProperties& tp)
{
    const SpinLock::ScopedLockType l (trackLock);
    trackName = tp.name.value_or (String()).trim();
    trackColour = tp.colourARGB.has_value() ? Colour (*tp.colourARGB) : Colour();
    // FL calls generic mixer tracks "Insert 3" etc.: the instrument name says more
    if (trackName.startsWithIgnoreCase ("Insert ") || trackName.startsWithIgnoreCase ("Master")) trackName = {};
}

gm::assist::Track GhostMixProcessor::describeForAssist() const
{
    gm::assist::Track t;
    const auto& r = gmpresets::roles()[(size_t) role];
    t.slot = getLinkIndex();
    t.role = r.name; t.category = r.category;
    t.name = getTrackName();
    t.master = isMasterRole();
    t.allow = getParamValue ("a_allow") > 0.5f;
    t.sidechainActive = realSidechain.load();
    t.roleTarget = getRoleTarget();
    for (auto id : { "out", "duck_on", "duck_src", "duck_amt", "duck_rel", "ds_on", "ds_amt", "lim_target", "mono_bass", "width" })
        t.params[id] = getParamValue (id);
    for (auto& id : assistParamIds()) t.params[id] = getParamValue (id);
    return t;
}

void GhostMixProcessor::refreshLinks()
{
    int found = -1;
    if (getParamValue ("duck_src") > 0.5f)
        for (auto* o : gm::Link::get().instances())
            if (o != this && o->getRoleName() == "Kick") { found = o->getLinkIndex(); break; }
    duckSourceSlot.store (found);
}

void GhostMixProcessor::Monitor::set (int m, double sr)
{
    mode = m; mono = false; gain = 1;
    using T = gm::Biquad::Type;
    for (auto& b : f) { b.set (T::bell, sr, 1000, 1, 0); b.reset(); }
    switch (m)
    {
        case 1: // phone speaker: no bass, honky mids, mono
            f[0].set (T::highpass, sr, 450, 0.9, 0); f[1].set (T::lowpass, sr, 4000, 0.8, 0); f[2].set (T::bell, sr, 1500, 1.0, 5); mono = true; gain = 0.8f; break;
        case 2: // earbuds: light sub, forward upper mids
            f[0].set (T::highpass, sr, 45, 0.7, 0); f[1].set (T::lowShelf, sr, 120, 0.7, -3); f[2].set (T::bell, sr, 3500, 1.0, 3); break;
        case 3: // car: boomy low end, dull top
            f[0].set (T::lowShelf, sr, 80, 0.7, 6); f[1].set (T::bell, sr, 150, 0.9, 2); f[2].set (T::highShelf, sr, 7000, 0.7, -4); gain = 0.8f; break;
        case 4: // club: mono, huge sub, rolled-off top
            f[0].set (T::lowShelf, sr, 60, 0.7, 7); f[1].set (T::highShelf, sr, 10000, 0.7, -3); mono = true; gain = 0.75f; break;
        case 5: mono = true; break; // straight mono
        default: break;
    }
}
void GhostMixProcessor::Monitor::process (float* L, float* R, int n)
{
    for (int i = 0; i < n; ++i)
    {
        float l = L[i], r = R[i];
        if (mono) l = r = 0.5f * (l + r);
        if (mode != 5) for (auto& b : f) { l = b.process (l, 0); r = b.process (r, 1); }
        L[i] = l * gain; R[i] = r * gain;
    }
}

AudioProcessorEditor* GhostMixProcessor::createEditor() { return new GhostMixEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GhostMixProcessor(); }
