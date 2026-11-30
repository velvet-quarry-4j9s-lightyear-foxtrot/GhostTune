#pragma once
// GhostTheory's own sounds: a soft electric piano for examples and ear training, a click, and a small trap kit
// for rhythm lessons. Plus a tiny sequencer that plays "clips" (examples) sample-accurately on the audio thread.
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>
#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace gth
{
enum Inst { keys = 0, click = 1, kick = 2, snare = 3, hat = 4, openhat = 5, clap = 6, sub808 = 7, lab = 8 };

struct ClipEvent { double time = 0, length = 0.5; int note = 60; float vel = 0.8f; int inst = keys; };
struct Clip
{
    std::vector<ClipEvent> events;     // seconds
    double length = 0;
    int id = 0;
    bool loop = false;
};

class Keys
{
public:
    void prepare (double sr) { rate = sr; for (auto& v : voices) v = {}; }
    void noteOn (int note, float vel)
    {
        Voice* best = &voices[0];
        for (auto& v : voices) { if (! v.active) { best = &v; break; } if (v.age > best->age) best = &v; }
        // retrigger the same key
        for (auto& v : voices) if (v.active && v.note == note) best = &v;
        *best = {};
        best->active = true; best->note = note; best->vel = vel;
        best->f = 440.0 * std::pow (2.0, (note - 69) / 12.0);
        best->decay = 1.6 * std::pow (0.5, (note - 60) / 24.0);   // low notes ring longer
    }
    void noteOff (int note) { for (auto& v : voices) if (v.active && v.note == note && ! v.released) v.released = true; }
    void allOff() { for (auto& v : voices) v.released = true; }
    void render (float* L, float* R, int n, float gain)
    {
        const double dt = 1.0 / rate, tp = juce::MathConstants<double>::twoPi;
        for (auto& v : voices)
        {
            if (! v.active) continue;
            ++v.age;
            for (int i = 0; i < n; ++i)
            {
                const double t = v.t;
                double env = std::min (1.0, t / 0.002) * std::exp (-t / v.decay);
                if (v.released) { v.rel *= std::exp (-dt / 0.12); env *= v.rel; }
                const double idx = (1.6 + 1.4 * v.vel) * std::exp (-t / 0.35) + 0.25;
                const double mod = std::sin (tp * v.f * t) * idx;
                const double tine = std::sin (tp * v.f * 14.0 * t) * 0.6 * std::exp (-t / 0.012) * v.vel;
                const double s = (std::sin (tp * v.f * t + mod + tine) * 0.85 + std::sin (tp * v.f * 2.0 * t) * 0.08) * env * (0.35 + 0.65 * v.vel);
                const double pan = 0.5 + juce::jlimit (-0.3, 0.3, (v.note - 64) / 60.0);
                L[i] += (float) (s * (1.0 - pan) * 1.2 * gain); R[i] += (float) (s * pan * 1.2 * gain);
                v.t += dt;
                if ((v.released && v.rel < 0.0005) || t > 12.0) { v.active = false; break; }
            }
        }
    }
private:
    struct Voice { bool active = false, released = false; int note = 60; float vel = 0.8f; double f = 440, t = 0, decay = 1.5, rel = 1; juce::uint64 age = 0; };
    std::array<Voice, 24> voices;
    double rate = 48000;
};

class Drums
{
public:
    void prepare (double sr) { rate = sr; for (auto& h : hits) h = {}; }
    void trigger (int inst, float vel, int note = 36)
    {
        Hit* best = &hits[0];
        for (auto& h : hits) if (! h.active) { best = &h; break; }
        if (inst == hat) for (auto& h : hits) if (h.active && h.inst == openhat) h.choke = true;   // closed hat chokes the open one
        *best = {}; best->active = true; best->inst = inst; best->vel = vel; best->note = note;
    }
    void render (float* L, float* R, int n, float gain)
    {
        const double dt = 1.0 / rate, tp = juce::MathConstants<double>::twoPi;
        for (auto& h : hits)
        {
            if (! h.active) continue;
            for (int i = 0; i < n; ++i)
            {
                const double t = h.t;
                double s = 0;
                rnd = rnd * 1664525u + 1013904223u;
                const double w = (double) (rnd >> 8) / 8388608.0 - 1.0;
                switch (h.inst)
                {
                    case click: s = std::sin (tp * (h.note >= 76 ? 1500.0 : 1000.0) * t) * std::exp (-t / 0.012) * 0.7; break;
                    case kick: { const double f = 48 + 140 * std::exp (-t / 0.03); h.ph += f * dt; s = std::tanh (std::sin (tp * h.ph) * 2.0 * std::exp (-t / 0.28)) * 0.9; break; }
                    case snare: { h.lp += 0.55 * (w - h.lp); s = (std::sin (tp * 190 * t) * std::exp (-t / 0.05) * 0.6 + (w - h.lp) * std::exp (-t / 0.14)) * 0.65; break; }
                    case clap: { h.lp += 0.4 * (w - h.lp); const double burst = (t < 0.03 ? (std::fmod (t, 0.01) < 0.004 ? 1.0 : 0.3) : 1.0) * std::exp (-std::max (0.0, t - 0.02) / 0.12); s = (w - h.lp) * burst * 0.8; break; }
                    case hat: { s = (w - h.lp) * std::exp (-t / 0.035) * 0.35; h.lp += 0.9 * (w - h.lp); break; }
                    case openhat: { s = (w - h.lp) * std::exp (-t / 0.3) * 0.3 * (h.choke ? std::exp (-(t - h.chokeT) / 0.01) : 1.0); if (h.choke && h.chokeT == 0) h.chokeT = t; h.lp += 0.9 * (w - h.lp); break; }
                    case sub808: { const double f0 = 440.0 * std::pow (2.0, (h.note - 69) / 12.0); h.ph += f0 * (1.0 + 0.8 * std::exp (-t / 0.01)) * dt; s = std::tanh (std::sin (tp * h.ph) * 1.6) * std::min (1.0, t / 0.003) * std::exp (-t / 0.9) * 0.8; break; }
                    default: break;
                }
                s *= h.vel * gain;
                L[i] += (float) s; R[i] += (float) s;
                h.t += dt;
                if (t > (h.inst == sub808 ? 3.0 : h.inst == openhat ? 1.2 : 0.8)) { h.active = false; break; }
            }
        }
    }
private:
    struct Hit { bool active = false, choke = false; int inst = 0, note = 36; float vel = 1; double t = 0, ph = 0, lp = 0, chokeT = 0; };
    std::array<Hit, 32> hits;
    double rate = 48000;
    juce::uint32 rnd = 12345;
};

/** Plays one clip at a time. The UI hands clips over with play(); the audio thread pulls events in order. */
class ClipPlayer
{
public:
    void play (std::shared_ptr<Clip> c) { const juce::SpinLock::ScopedLockType l (lock); pending = std::move (c); hasPending.store (true); }
    void stop() { play (std::make_shared<Clip>()); }
    int playingId() const { return currentId.load(); }
    double position() const { return pos.load(); }

    template <typename On, typename Off>
    void advance (int numSamples, double sr, On&& noteOnAt, Off&& noteOffAt)
    {
        if (hasPending.exchange (false))
        {
            const juce::SpinLock::ScopedLockType l (lock);
            // release everything still held from the old clip
            for (auto& h : held) noteOffAt (0, h.note, h.inst);
            held.clear();
            current = std::move (pending); next = 0; t = 0;
            currentId.store (current != nullptr && ! current->events.empty() ? current->id : 0);
        }
        if (current == nullptr || current->events.empty()) { pos.store (0); return; }
        const double t1 = t + numSamples / sr;
        while (next < current->events.size() && current->events[next].time < t1)
        {
            const auto& e = current->events[next];
            const int off = juce::jlimit (0, numSamples - 1, (int) ((e.time - t) * sr));
            noteOnAt (off, e.note, e.vel, e.inst);
            held.push_back ({ e.time + e.length, e.note, e.inst });
            ++next;
        }
        for (size_t i = 0; i < held.size();)
        {
            if (held[i].end < t1) { noteOffAt (juce::jlimit (0, numSamples - 1, (int) ((held[i].end - t) * sr)), held[i].note, held[i].inst); held.erase (held.begin() + (long) i); }
            else ++i;
        }
        t = t1;
        pos.store (t);
        if (next >= current->events.size() && t > current->length)
        {
            if (current->loop) { next = 0; t = 0; }
            else { current.reset(); currentId.store (0); }
        }
    }
private:
    struct Held { double end; int note, inst; };
    juce::SpinLock lock;
    std::shared_ptr<Clip> pending, current;
    std::atomic<bool> hasPending { false };
    std::atomic<int> currentId { 0 };
    std::atomic<double> pos { 0 };
    size_t next = 0;
    double t = 0;
    std::vector<Held> held;
};

/** Builds clips from what the lessons describe. */
struct ClipMaker
{
    static std::shared_ptr<Clip> steps (const std::vector<std::vector<int>>& steps, const std::vector<double>& beats, double bpm, int inst = keys, int id = 1, bool arpeggiateNone = true)
    {
        auto c = std::make_shared<Clip>(); c->id = id;
        const double spb = 60.0 / bpm;
        double t = 0.05;
        for (size_t i = 0; i < steps.size(); ++i)
        {
            const double len = (i < beats.size() ? beats[i] : 1.0) * spb;
            for (int m : steps[i]) c->events.push_back ({ t, len * 0.95, m, 0.75f, inst });
            t += len;
        }
        c->length = t + 1.2;
        (void) arpeggiateNone;
        return c;
    }
    /** Count-in clicks + the rhythm as clicks (accent on hits) with a quiet metronome underneath. */
    static std::shared_ptr<Clip> rhythm (const std::vector<double>& onsets, double totalBeats, double bpm, int countIn = 4, int id = 1, int inst = click)
    {
        auto c = std::make_shared<Clip>(); c->id = id;
        const double spb = 60.0 / bpm, t0 = 0.05;
        for (int b = 0; b < countIn; ++b) c->events.push_back ({ t0 + b * spb, 0.05, b == 0 ? 76 : 72, 0.6f, click });
        const double start = t0 + countIn * spb;
        for (int b = 0; b < (int) std::ceil (totalBeats); ++b) c->events.push_back ({ start + b * spb, 0.05, 72, 0.18f, click });
        for (double o : onsets) c->events.push_back ({ start + o * spb, 0.1, inst == click ? 76 : 36, 0.9f, inst });
        std::sort (c->events.begin(), c->events.end(), [] (auto& a, auto& b) { return a.time < b.time; });
        c->length = start + totalBeats * spb + 0.5;
        return c;
    }
};
} // namespace gth
