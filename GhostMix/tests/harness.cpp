// Headless test of GhostMix's Auto Level, master limiter targeting and sidechain duck.
#include "../Source/PluginProcessor.h"
#include "../Source/Presets.h"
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
    std::printf ("%s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
