// Headless test of GhostMix's Auto Level, master limiter targeting and sidechain duck.
#include "../Source/PluginProcessor.h"
#include "../Source/Presets.h"
#include "../Source/AssistSession.h"
#include "../Source/PluginEditor.h"
#include <memory>
#include <thread>
#include <cstdio>
using namespace juce;

static int roleIndex (const char* name) { const auto& r = gmpresets::roles(); for (size_t i = 0; i < r.size(); ++i) if (String (r[i].name) == name) return (int) i; return -1; }

struct Rig
{
    GhostMixProcessor p; double sr = 48000; int bs = 512; Random rnd { 7 }; double t = 0;
    Rig()
    {
        auto layout = p.getBusesLayout();
        layout.inputBuses.getReference (1) = AudioChannelSet::stereo();
        p.setBusesLayout (layout);
        p.prepareToPlay (sr, bs);
    }
    void pump() { MessageManager::getInstance()->runDispatchLoopUntil (1); }
    /** gen(l, r, scL, scR) fills one sample. Returns output loudness measured over the run. */
    template <typename G> double run (double seconds, G gen, double* tpOut = nullptr, std::vector<float>* env = nullptr)
    {
        gm::Loudness meter; meter.prepare (sr); meter.startIntegrating();
        gm::TruePeak tp; float maxTp = 0;
        AudioBuffer<float> buf (4, bs); MidiBuffer midi;
        const int blocks = (int) (seconds * sr / bs);
        for (int b = 0; b < blocks; ++b)
        {
            for (int i = 0; i < bs; ++i) { float l, r, sl, sr2; gen (t, l, r, sl, sr2); buf.setSample (0, i, l); buf.setSample (1, i, r); buf.setSample (2, i, sl); buf.setSample (3, i, sr2); t += 1.0 / sr; }
            p.processBlock (buf, midi);
            for (int i = 0; i < bs; ++i) { meter.push (buf.getSample (0, i), buf.getSample (1, i)); maxTp = std::max (maxTp, tp.push (buf.getSample (0, i), buf.getSample (1, i))); }
            if (env) { float m = 0; for (int i = 0; i < bs; ++i) m = std::max (m, std::abs (buf.getSample (0, i))); env->push_back (m); }
            pump();
        }
        if (tpOut) *tpOut = gm::gainToDb (maxTp);
        return meter.integrated();
    }
};

// ------------------------------------------------------------------ ASSIST: a little project of linked GhostMixes
struct Project
{
    struct Tr { std::unique_ptr<GhostMixProcessor> p; String role; std::vector<float> env; };
    std::vector<Tr> tracks;          // last one is the master
    double sr = 48000, t = 0; int bs = 512; Random rnd { 3 };
    float hpPrev = 0;
    bool recordEnv = false;
    GhostMixProcessor& master() { return *tracks.back().p; }
    GhostMixProcessor& get (const String& role) { for (auto& x : tracks) if (x.role == role) return *x.p; return master(); }
    Tr& tr (const String& role) { for (auto& x : tracks) if (x.role == role) return x; return tracks.back(); }
    Project (std::vector<const char*> roles)
    {
        for (auto* r : roles)
        {
            Tr x; x.p = std::make_unique<GhostMixProcessor>(); x.role = r;
            x.p->loadRole (roleIndex (r), 0, true);
            x.p->prepareToPlay (sr, bs);
            tracks.push_back (std::move (x));
        }
        Tr m; m.p = std::make_unique<GhostMixProcessor>(); m.role = "Master";
        m.p->loadRole (roleIndex ("Master"), 0, true); m.p->prepareToPlay (sr, bs);
        tracks.push_back (std::move (m));
        pump();
        for (auto& x : tracks) x.p->refreshLinks();
    }
    static void pump() { MessageManager::getInstance()->runDispatchLoopUntil (1); }
    void gen (const String& role, double tt, float& l, float& r)
    {
        const double pi2 = 2 * MathConstants<double>::pi;
        const double beat = std::fmod (tt, 0.5);
        l = r = 0;
        if (role == "Kick") { l = r = 0.8f * (float) (std::sin (pi2 * 58 * beat) * std::exp (-beat * 7)); }
        else if (role == "808") { l = 0.45f * (float) std::sin (pi2 * 49 * tt); r = 0.45f * (float) std::sin (pi2 * 49 * tt + 1.3); }
        else if (role == "Lead Vocal")
        {
            if (std::fmod (tt, 2.0) < 1.5)
            {
                double v = 0;
                for (int k = 1; k <= 22; ++k) { const double f = 180.0 * k; v += (f > 1500 ? 0.04 : 1.0) / k * std::sin (pi2 * f * tt + k); }
                float sib = 0;   // "S": noise around 7 kHz
                if (std::fmod (tt, 0.75) < 0.1) sib = 0.9f * (rnd.nextFloat() * 2 - 1) * (float) std::sin (pi2 * 7000 * tt);
                l = r = 0.25f * (float) v + sib;
            }
        }
        else if (role == "Piano / Keys" || role == "Synth Lead")
        {
            double v = 0;
            for (int k = 1; k <= 12; ++k) v += 1.0 / std::sqrt ((double) k) * std::sin (pi2 * 440.0 * k * tt + 0.3 * k);
            l = 0.09f * (float) v; r = 0.09f * (float) v * 0.9f;
        }
        else if (role == "Hi-Hats") { if (std::fmod (tt, 0.125) < 0.03) { const float nz = rnd.nextFloat() * 2 - 1; l = r = 0.2f * (nz - hpPrev); hpPrev = nz; } }
    }
    void run (double seconds)
    {
        const int blocks = (int) (seconds * sr / bs);
        AudioBuffer<float> buf (4, bs), mix (4, bs); MidiBuffer midi;
        for (int b = 0; b < blocks; ++b)
        {
            mix.clear();
            for (size_t k = 0; k + 1 < tracks.size(); ++k)
            {
                buf.clear();
                for (int i = 0; i < bs; ++i) { float l, r; gen (tracks[k].role, t + i / sr, l, r); buf.setSample (0, i, l); buf.setSample (1, i, r); }
                tracks[k].p->processBlock (buf, midi);
                if (recordEnv) { float m = 0; for (int i = 0; i < bs; ++i) m = std::max (m, std::abs (buf.getSample (0, i))); tracks[k].env.push_back (m); }
                mix.addFrom (0, 0, buf, 0, 0, bs); mix.addFrom (1, 0, buf, 1, 0, bs);
            }
            master().processBlock (mix, midi);
            t += bs / sr;
            if ((b & 31) == 0) pump();
        }
    }
    /** ANALYZE on the master while the song plays; returns false on timeout. */
    bool analyze (double seconds = 8)
    {
        auto& s = master().assist();
        s.startAnalyze (seconds);
        run (seconds + 0.5);
        for (int i = 0; i < 1000 && s.phase.load() != gm::AssistSession::done && s.phase.load() != gm::AssistSession::failed; ++i) { Thread::sleep (20); pump(); }
        return s.phase.load() == gm::AssistSession::done;
    }
};

static void printReport (const gm::assist::Report& r)
{
    for (auto& sc : r.scores) std::printf ("    score %-14s %3d  (%s)\n", sc.name.toRawUTF8(), sc.value, sc.text.toRawUTF8());
    for (auto& p : r.proposals)
    {
        String ch; for (auto& c : p.changes) ch << c.id << (c.relative ? "+=" : "=") << String (c.value, 2) << " ";
        std::printf ("    [%s] %-8s %-14s %s   {%s}\n", p.selected ? "x" : " ", p.area.toRawUTF8(), p.track.toRawUTF8(), p.title.toRawUTF8(), ch.trim().toRawUTF8());
    }
    for (auto& n : r.notes) std::printf ("    note: %s\n", n.toRawUTF8());
}
static const gm::assist::Proposal* findProp (const gm::assist::Report& r, const String& track, const String& area, const String& titleHas = {})
{
    for (auto& p : r.proposals) if (p.track == track && p.area == area && (titleHas.isEmpty() || p.title.contains (titleHas))) return &p;
    return nullptr;
}

int main()
{
    ScopedJuceInitialiser_GUI init;
    bool ok = true;
    // ---------------------------------------------------------------- 1) Auto Level on a hot vocal
    {
        Rig rig; rig.p.loadRole (roleIndex ("Lead Vocal"), 0, true); rig.pump();
        auto vocal = [&rig] (double t, float& l, float& r, float& sl, float& sr) {
            const float env = 0.5f + 0.5f * (float) std::sin (2 * MathConstants<double>::pi * 0.7 * t);
            const float v = 0.5f * env * ((float) std::sin (2 * MathConstants<double>::pi * 220 * t) + 0.3f * (float) std::sin (2 * MathConstants<double>::pi * 2200 * t) + 0.05f * (rig.rnd.nextFloat() * 2 - 1));
            l = r = v; sl = sr = 0; };
        const double before = rig.run (4, vocal);
        rig.p.startAutoLevel();
        rig.run (14, vocal);   // listening
        const double after = rig.run (6, vocal);
        const float target = rig.p.getRoleTarget();
        std::printf ("Auto Level (Lead Vocal): before %.1f LUFS, input measured %.1f, trim %.1f dB, out %.1f dB -> after %.1f LUFS (target %.1f), phase %d\n",
                     before, rig.p.learnInLufs.load(), rig.p.learnTrimSet.load(), rig.p.learnOutSet.load(), after, target, rig.p.learnPhase.load());
        ok &= std::abs (after - target) < 1.0 && rig.p.learnPhase.load() == 0;
    }
    // ---------------------------------------------------------------- 2) Master: Auto Level drives the limiter to the target
    {
        Rig rig; rig.p.loadRole (roleIndex ("Master"), 0, true); rig.pump();
        auto mix = [&rig] (double t, float& l, float& r, float& sl, float& sr) {
            const double beat = std::fmod (t, 0.43);
            const float kick = (float) (std::sin (2 * MathConstants<double>::pi * 55 * t) * std::exp (-beat * 9));
            const float mus = 0.15f * (float) (std::sin (2 * MathConstants<double>::pi * 330 * t) + std::sin (2 * MathConstants<double>::pi * 495 * t + 1.0));
            const float hat = 0.05f * (rig.rnd.nextFloat() * 2 - 1);
            l = 0.25f * (kick + mus + hat); r = 0.25f * (kick + mus * 0.8f + hat); sl = sr = 0; };
        rig.p.startAutoLevel();
        rig.run (16, mix);
        double tp = 0;
        const double after = rig.run (6, mix, &tp);
        std::printf ("Auto Level (Master): drive %.1f dB -> %.1f LUFS (target %.1f), true peak %.2f dBTP (ceiling -1.0)\n",
                     rig.p.learnOutSet.load(), after, rig.p.getRoleTarget(), tp);
        ok &= std::abs (after - rig.p.getRoleTarget()) < 1.0 && tp <= -0.85;
    }
    // ---------------------------------------------------------------- 3) Sidechain duck: 808 dips when the kick hits
    {
        Rig rig; rig.p.loadRole (roleIndex ("808"), 0, true); rig.pump();
        std::vector<float> env;
        auto sig = [] (double t, float& l, float& r, float& sl, float& sr) {
            l = r = 0.3f * (float) std::sin (2 * MathConstants<double>::pi * 45 * t);
            const double ph = std::fmod (t, 0.5);
            sl = sr = ph < 0.08 ? 0.8f * (float) std::sin (2 * MathConstants<double>::pi * 60 * ph) : 0.0f; };
        rig.run (6, sig, nullptr, &env);
        // compare block peaks right after kick hits vs between hits (last 4 s)
        const int per = (int) (0.5 * 48000 / 512);
        float hit = 0, gap = 0; int nh = 0, ng = 0;
        for (size_t b = env.size() - (size_t) per * 8; b < env.size(); ++b)
        {
            const int phase = (int) ((b * 512) % 24000) / 512;
            if (phase >= 1 && phase <= 4) { hit += env[b]; ++nh; } else if (phase >= 30 && phase <= 40) { gap += env[b]; ++ng; }
        }
        const double dip = gm::gainToDb ((gap / ng) / (hit / nh + 1e-9f));
        std::printf ("Sidechain duck (808, depth 4 dB): level during kick hits is %.1f dB below the gaps; sidechain seen: %s\n", dip, rig.p.meters.sidechainActive.load() ? "yes" : "no");
        ok &= dip > 2.0 && rig.p.meters.sidechainActive.load();
    }
    // ---------------------------------------------------------------- 4) every artist sound on a vocal and a kick
    {
        const auto& arts = gmpresets::artists();
        int bad = 0;
        for (const char* roleName : { "Lead Vocal", "Kick", "Piano / Keys" })
            for (size_t a = 0; a < arts.size(); ++a)
            {
                Rig rig; rig.p.loadRole (roleIndex (roleName), 0, true); rig.p.setArtist ((int) a); rig.pump();
                double tp = 0;
                const double l = rig.run (3, [&rig] (double t, float& l, float& r, float& sl, float& sr) {
                    const float v = 0.2f * (float) std::sin (2 * MathConstants<double>::pi * 220 * t) * (0.6f + 0.4f * (float) std::sin (6.0 * t)) + 0.02f * (rig.rnd.nextFloat() * 2 - 1);
                    l = r = v; sl = sr = 0; }, &tp);
                const bool fine = std::isfinite (l) && l > -45 && l < -3 && tp < 6;
                if (! fine) { ++bad; std::printf ("  BAD: %s + %s -> %.1f LUFS, %.1f dBTP\n", roleName, arts[a].name, l, tp); }
            }
        std::printf ("Artist sounds: %d artists x 3 instruments rendered, %d problems\n", (int) arts.size(), bad);
        ok &= bad == 0;
    }
    // ---------------------------------------------------------------- 5) ASSIST: analyse a small linked project
    {
        Project pr ({ "Kick", "808", "Lead Vocal", "Piano / Keys", "Hi-Hats" });
        pr.master().setParamValue ("mono_bass", 0);   // so the stereo-bass check has something to find
        pr.get ("808").setParamValue ("mono", 0); pr.get ("808").setParamValue ("mono_bass", 0);
        std::printf ("ASSIST: %d GhostMix linked, master slot %d\n", (int) gm::Link::get().instances().size(), pr.master().getLinkIndex());
        ok &= (int) gm::Link::get().instances().size() == 6;
        const bool analysed = pr.analyze (8);
        auto rep = pr.master().assist().getReport();
        std::printf ("  analysis %s: %d proposals\n", analysed ? "done" : "TIMED OUT", (int) rep.proposals.size());
        printReport (rep);
        const auto* duck = findProp (rep, "808", "LOW END", "Duck");
        const auto* voc = findProp (rep, "Lead Vocal", "VOCAL", "forward");
        const auto* room = findProp (rep, "Piano / Keys", "VOCAL", "room");
        const auto* sib = findProp (rep, "Lead Vocal", "VOCAL", "S's");
        const auto* mono = findProp (rep, "Master", "LOW END", "mono");
        std::printf ("  found: duck %s, vocal forward %s, keys make room %s, de-ess %s, mono bass %s\n", duck ? "yes" : "NO", voc ? "yes" : "NO", room ? "yes" : "NO", sib ? "yes" : "NO", mono ? "yes" : "NO");
        ok &= analysed && duck != nullptr && voc != nullptr && room != nullptr && sib != nullptr && mono != nullptr;

        // apply only the ticked ones, then check the knobs moved on the other GhostMixes
        auto& eight = pr.get ("808"); auto& vocal = pr.get ("Lead Vocal"); auto& keys = pr.get ("Piano / Keys");
        const float vocalOutBefore = vocal.getParamValue ("out");
        const int changes = pr.master().assist().applySelected();
        pr.pump();
        for (auto& x : pr.tracks) x.p->refreshLinks();
        float keysCut = 0; for (int k = 1; k <= 3; ++k) keysCut = std::min (keysCut, keys.getParamValue ("a" + String (k) + "_g"));
        float vocalBoost = 0; for (int k = 1; k <= 3; ++k) vocalBoost = std::max (vocalBoost, vocal.getParamValue ("a" + String (k) + "_g"));
        std::printf ("  APPLY: %d knob changes. 808 duck_on %.0f duck_src %.0f depth %.1f dB, linked to slot %d (kick is %d); vocal fix +%.1f dB, keys fix %.1f dB, master mono_bass %.0f, de-ess %.0f%%\n",
                     changes, eight.getParamValue ("duck_on"), eight.getParamValue ("duck_src"), eight.getParamValue ("duck_amt"), eight.duckSourceSlot.load(), pr.get ("Kick").getLinkIndex(),
                     vocalBoost, keysCut, pr.master().getParamValue ("mono_bass"), vocal.getParamValue ("ds_amt"));
        ok &= changes > 0 && eight.getParamValue ("duck_on") > 0.5f && eight.getParamValue ("duck_src") > 0.5f && eight.duckSourceSlot.load() == pr.get ("Kick").getLinkIndex()
              && vocalBoost > 0.5f && keysCut < -0.5f && pr.master().getParamValue ("mono_bass") > 1.5f;

        // the linked duck really ducks: 808 level right after each kick vs between kicks
        pr.recordEnv = true; pr.tr ("808").env.clear();
        pr.run (4);
        {
            auto& env = pr.tr ("808").env;
            const int per = (int) (0.5 * 48000 / 512);
            float hit = 0, gap = 0; int nh = 0, ng = 0;
            const double t0 = pr.t - env.size() * 512 / 48000.0;
            for (size_t b = 0; b < env.size(); ++b)
            {
                const double ph = std::fmod (t0 + b * 512 / 48000.0, 0.5);
                if (ph > 0.02 && ph < 0.09) { hit += env[b]; ++nh; } else if (ph > 0.33 && ph < 0.45) { gap += env[b]; ++ng; }
            }
            const double dip = gm::gainToDb ((gap / ng) / (hit / nh + 1e-9f));
            std::printf ("  linked duck: 808 sits %.1f dB lower while the kick hits (no sidechain routing)%s\n", dip, per > 0 ? "" : "");
            ok &= dip > 2.0;
        }
        pr.recordEnv = false;

        // before / after and undo
        pr.master().assist().toggleBeforeAfter();
        const bool beforeOk = eight.getParamValue ("duck_src") < 0.5f;
        pr.master().assist().toggleBeforeAfter();
        const bool afterOk = eight.getParamValue ("duck_src") > 0.5f;
        pr.master().assist().undo();
        float anyFix = 0; for (auto& x : pr.tracks) for (int k = 1; k <= 3; ++k) anyFix = std::max (anyFix, std::abs (x.p->getParamValue ("a" + String (k) + "_g")));
        std::printf ("  before/after toggle %s; UNDO -> 808 duck source %.0f (sidechain input), vocal out %.1f (was %.1f), largest fix left %.1f dB, master mono bass %.0f\n", beforeOk && afterOk ? "ok" : "BROKEN",
                     eight.getParamValue ("duck_src"), vocal.getParamValue ("out"), vocalOutBefore, anyFix, pr.master().getParamValue ("mono_bass"));
        ok &= beforeOk && afterOk && eight.getParamValue ("duck_src") < 0.5f && pr.master().getParamValue ("mono_bass") < 0.5f && std::abs (vocal.getParamValue ("out") - vocalOutBefore) < 0.01f && anyFix == 0;

        // apply again and re-analyse: the clash should be handled and the vocal clearer
        int clarityBefore = -1, clarityAfter = -1;
        for (auto& sc : rep.scores) if (sc.name == "Vocal clarity") clarityBefore = sc.value;
        pr.master().assist().applySelected(); pr.pump(); for (auto& x : pr.tracks) x.p->refreshLinks();
        pr.analyze (8);
        auto rep2 = pr.master().assist().getReport();
        for (auto& sc : rep2.scores) if (sc.name == "Vocal clarity") clarityAfter = sc.value;
        std::printf ("  re-analyse after APPLY: vocal clarity %d -> %d, %d proposals left, 808 duck-first proposal %s\n", clarityBefore, clarityAfter, (int) rep2.proposals.size(),
                     findProp (rep2, "808", "LOW END", "every time") ? "STILL THERE" : "gone");
        printReport (rep2);
        int lowBefore = -1, lowAfter = -1;
        for (auto& sc : rep.scores) if (sc.name == "Low end") lowBefore = sc.value;
        for (auto& sc : rep2.scores) if (sc.name == "Low end") lowAfter = sc.value;
        std::printf ("  low end score %d -> %d\n", lowBefore, lowAfter);
        ok &= clarityAfter > clarityBefore && lowAfter > lowBefore && findProp (rep2, "808", "LOW END", "every time") == nullptr;

        // lock: a locked track is never changed
        keys.setParamValue ("a_allow", 0);
        pr.analyze (8);
        auto rep3 = pr.master().assist().getReport();
        bool keysTouched = false; for (auto& p : rep3.proposals) if (p.track == "Piano / Keys") keysTouched = true;
        std::printf ("  lock on Piano / Keys: %s\n", keysTouched ? "STILL GOT PROPOSALS" : "left alone");
        ok &= ! keysTouched;

        // translation check: phone mode removes the low end on the master's output
        {
            auto measureLow = [&pr] () { AudioBuffer<float> b (4, 512); MidiBuffer m; double e = 0;
                for (int k = 0; k < 200; ++k) { for (int i = 0; i < 512; ++i) { const float v = 0.3f * (float) std::sin (2 * MathConstants<double>::pi * 60 * (k * 512 + i) / 48000.0); b.setSample (0, i, v); b.setSample (1, i, v); b.setSample (2, i, 0); b.setSample (3, i, 0); }
                    pr.master().processBlock (b, m); if (k > 100) for (int i = 0; i < 512; ++i) e += b.getSample (0, i) * b.getSample (0, i); }
                return 10 * std::log10 (e + 1e-12); };
            const double normal = measureLow();
            pr.master().setMonitor (1);
            const double phone = measureLow();
            pr.master().setMonitor (0);
            std::printf ("  translation check PHONE: 60 Hz is %.1f dB quieter\n", normal - phone);
            ok &= normal - phone > 15;
        }

        // state: references and fixes survive save/load; an old project (no ASSIST params saved) still loads
        {
            File ref = File::getSpecialLocation (File::tempDirectory).getChildFile ("gm_ref_test.wav");
            {
                WavAudioFormat wav; ref.deleteFile();
                std::unique_ptr<OutputStream> os (ref.createOutputStream().release());
                std::unique_ptr<AudioFormatWriter> w (wav.createWriterFor (os.get(), 44100, 2, 24, {}, 0));
                if (w) os.release();
                AudioBuffer<float> b (2, 44100 * 12); Random rr (9); float lp = 0;
                for (int i = 0; i < b.getNumSamples(); ++i) { const float nz = rr.nextFloat() * 2 - 1; lp = 0.97f * lp + 0.03f * nz; const float v = 0.5f * lp + 0.12f * nz; b.setSample (0, i, v); b.setSample (1, i, v); }
                w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            }
            auto& s = pr.master().assist();
            const int v0 = s.refsVersion.load();
            s.loadReference (0, ref);
            for (int i = 0; i < 500 && s.refsVersion.load() == v0; ++i) Thread::sleep (10);
            auto refs = s.getReferences();
            std::printf ("  reference loaded: %s, %.1f LUFS\n", refs[0].ok ? refs[0].name.toRawUTF8() : "FAILED", refs[0].f.lufs);
            ok &= refs[0].ok;
            pr.analyze (8);
            auto rep4 = s.getReport();
            std::printf ("  with reference: target = %s\n", rep4.targetName.toRawUTF8());
            printReport (rep4);
            ok &= rep4.targetName.contains ("gm_ref_test");

            MemoryBlock mb; pr.master().getStateInformation (mb);
            pr.master().setParamValue ("a1_g", 2.5f);
            MemoryBlock mb2; pr.master().getStateInformation (mb2);
            GhostMixProcessor fresh; fresh.setStateInformation (mb2.getData(), (int) mb2.getSize());
            auto fr = fresh.assist().getReferences();
            std::printf ("  state reload: reference %s, master fix 1 = %.1f dB, role %s\n", fr[0].ok ? "kept" : "LOST", fresh.getParamValue ("a1_g"), fresh.getRoleName().toRawUTF8());
            ok &= fr[0].ok && std::abs (fresh.getParamValue ("a1_g") - 2.5f) < 0.01f && fresh.getRoleName() == "Master";
            // old project: strip every ASSIST param from the saved XML
            auto xml = AudioProcessor::getXmlFromBinary (mb2.getData(), (int) mb2.getSize());
            for (auto* c = xml->getFirstChildElement(); c != nullptr;)
            {
                auto* next = c->getNextElement();
                if (GhostMixProcessor::assistParamIds().contains (c->getStringAttribute ("id")) || c->hasTagName ("ASSIST")) xml->removeChildElement (c, true);
                c = next;
            }
            MemoryBlock old; AudioProcessor::copyXmlToBinary (*xml, old);
            GhostMixProcessor legacy; legacy.setStateInformation (old.getData(), (int) old.getSize());
            std::printf ("  old project (no ASSIST data): loads as %s, fixes flat %s, ASSIST on %s, lim_target %.1f\n", legacy.getRoleName().toRawUTF8(),
                         legacy.getParamValue ("a1_g") == 0 ? "yes" : "NO", legacy.getParamValue ("a_on") > 0.5f ? "yes" : "no", legacy.getParamValue ("lim_target"));
            ok &= legacy.getRoleName() == "Master" && legacy.getParamValue ("a1_g") == 0;
            ref.deleteFile();
        }

        // screenshots of the ASSIST tab (master + a track)
        if (auto* shotDir = std::getenv ("GM_SHOTS"))
        {
            for (auto* who : { &pr.master(), &pr.get ("808") })
            {
                std::unique_ptr<AudioProcessorEditor> ed (who->createEditor());
                ed->setSize (1120, 780);
                if (auto* tc = ed->findChildWithID ("tabs")) (void) tc;
                for (auto* c : ed->getChildren()) if (auto* tabs = dynamic_cast<TabbedComponent*> (c)) tabs->setCurrentTabIndex (tabs->getNumTabs() - 1);
                for (int i = 0; i < 30; ++i) pr.pump();
                auto img = ed->createComponentSnapshot (ed->getLocalBounds());
                File out = File (shotDir).getChildFile (who->isMasterRole() ? "ghostmix_assist_master.png" : "ghostmix_assist_track.png");
                out.deleteFile(); FileOutputStream fo (out); PNGImageFormat().writeImageToStream (img, fo);
            }
        }
    }
    std::printf ("%s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
