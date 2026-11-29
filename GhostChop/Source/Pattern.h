#pragma once
// GhostChop chop patterns: rearrange the slices into a new groove, play it, drag it into FL as MIDI or audio.
#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>
#include <algorithm>

namespace gch
{
struct PEvent { int slice; double start, len; int vel; };

inline const juce::StringArray& patternNames()
{
    static const juce::StringArray n { "In order", "Flip", "Boom bap", "Bounce", "Stutter", "Reverse order", "Half-time", "Random" };
    return n;
}

/** sliceBeats = each slice's length in beats at the project tempo. */
inline std::vector<PEvent> makePattern (int style, const std::vector<double>& sliceBeats, int bars, juce::uint32 seed, float swing)
{
    std::vector<PEvent> ev;
    const int n = (int) sliceBeats.size();
    if (n == 0) return ev;
    const double total = bars * 4.0;
    juce::Random r ((juce::int64) seed * 7907 + style * 31);
    auto add = [&] (int s, double st, double len, int vel)
    {
        if (st >= total - 1e-9) return;
        ev.push_back ({ s, st, std::max (0.05, std::min (len, total - st)), vel });
    };
    auto pick = [&] (int favour) // favour the first few slices (usually the strongest part of a sample)
    {
        const int span = std::min (n, favour);
        return r.nextFloat() < 0.75f ? r.nextInt (span) : r.nextInt (n);
    };

    switch (style)
    {
        case 0: // in order
        case 5: // reverse order
        case 6: // half-time
        {
            double t = 0; int k = 0;
            const double mul = style == 6 ? 2.0 : 1.0;
            while (t < total - 1e-9 && k < 512)
            {
                const int s = style == 5 ? n - 1 - (k % n) : k % n;
                add (s, t, sliceBeats[(size_t) s], 100);
                t += std::max (0.125, sliceBeats[(size_t) s]) * mul;
                ++k;
            }
            break;
        }
        case 1: case 2: case 3:
        {
            static const std::vector<std::vector<int>> flips { { 0, 3, 6, 8, 10, 12, 14 }, { 0, 4, 6, 10, 12 }, { 0, 2, 4, 7, 8, 11, 12, 14 }, { 0, 6, 8, 11, 14 }, { 0, 3, 8, 10, 13 } };
            static const std::vector<std::vector<int>> boom { { 0, 6, 8, 11, 14 }, { 0, 5, 8, 10, 13 }, { 0, 7, 8, 12, 15 } };
            static const std::vector<std::vector<int>> bounce { { 0, 3, 6, 10, 12, 14 }, { 0, 3, 6, 8, 11, 14 } };
            const auto& set = style == 1 ? flips : (style == 2 ? boom : bounce);
            const auto& rh = set[(size_t) r.nextInt ((int) set.size())];
            std::vector<int> bar1;
            for (size_t i = 0; i < rh.size(); ++i) bar1.push_back (style == 3 ? (int) (i % 2 == 0 ? 0 : 1 + (i / 2) % std::max (1, n - 1)) % n : pick (8));
            bar1[0] = 0;
            for (int b = 0; b < bars; ++b)
            {
                auto sl = bar1;
                if (b % 2 == 1) for (auto& s : sl) if (r.nextFloat() < 0.25f) s = pick (12); // answer bar: a couple of changes
                for (size_t i = 0; i < rh.size(); ++i)
                {
                    const double st = b * 4.0 + rh[i] * 0.25;
                    const double next = i + 1 < rh.size() ? b * 4.0 + rh[i + 1] * 0.25 : (b + 1) * 4.0;
                    add (sl[i], st, std::min (next - st, sliceBeats[(size_t) sl[i]]), i == 0 ? 112 : 96);
                }
            }
            break;
        }
        case 4: // stutter
            for (double t = 0; t < total - 1e-9; t += 0.5)
            {
                const int s = pick (8);
                const float roll = r.nextFloat();
                if (roll < 0.25f) for (int k = 0; k < 4; ++k) add (s, t + k * 0.125, 0.12, 80 + k * 8);
                else if (roll < 0.5f) { add (s, t, 0.24, 100); add (s, t + 0.25, 0.24, 90); }
                else add (s, t, std::min (0.5, sliceBeats[(size_t) s]), 105);
            }
            break;
        default: // random
            for (double t = 0; t < total - 1e-9; t += 0.5)
                if (t == 0 || r.nextFloat() < 0.75f) { const int s = r.nextInt (n); add (s, t, std::min (0.5, sliceBeats[(size_t) s]), 90 + r.nextInt (20)); }
            break;
    }
    // swing the off-16ths
    if (swing > 0.001f)
        for (auto& e : ev)
        {
            const double six = e.start / 0.25;
            if (std::abs (six - std::round (six)) < 1e-6 && ((long) std::round (six)) % 2 == 1) e.start += swing * 0.125;
        }
    std::sort (ev.begin(), ev.end(), [] (const PEvent& a, const PEvent& b) { return a.start < b.start; });
    return ev;
}

inline juce::MidiFile patternMidi (const std::vector<PEvent>& ev, int root, double bpm, double lengthBeats, const juce::String& name)
{
    constexpr int ppq = 960;
    juce::MidiMessageSequence seq;
    seq.addEvent (juce::MidiMessage::textMetaEvent (3, name), 0);
    seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::round (60000000.0 / juce::jlimit (30.0, 300.0, bpm))), 0);
    seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0);
    for (auto& e : ev)
    {
        const double on = std::round (e.start * ppq), off = std::round ((e.start + e.len) * ppq);
        const int note = juce::jlimit (0, 127, root + e.slice);
        seq.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) e.vel), on);
        seq.addEvent (juce::MidiMessage::noteOff (1, note), std::max (on + 1, off - 1));
    }
    seq.addEvent (juce::MidiMessage::endOfTrack(), std::round (lengthBeats * ppq));
    seq.updateMatchedPairs();
    juce::MidiFile f;
    f.setTicksPerQuarterNote (ppq);
    f.addTrack (seq);
    return f;
}
} // namespace gch
