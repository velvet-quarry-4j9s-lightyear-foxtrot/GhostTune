#pragma once
// GhostDrums: pattern data, genre styles, the generator, and note / MIDI export.
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <vector>
#include <string>
#include <functional>
#include <cmath>

namespace gd
{
constexpr int kLanes = 8, kStepsPerBar = 16, kMaxBars = 4, kMaxSteps = kStepsPerBar * kMaxBars;
enum Lane { Kick = 0, Bass808, Snare, Clap, Hat, OpenHat, Perc, Crash };

inline const juce::StringArray& laneNames()
{
    static const juce::StringArray n { "KICK", "808", "SNARE", "CLAP", "HI-HAT", "OPEN HAT", "PERC", "CRASH" };
    return n;
}
inline juce::Colour laneColour (int l)
{
    static const juce::uint32 c[] = { 0xffff5c7a, 0xffa46bff, 0xff5ce1e6, 0xff7ee0a1, 0xffffd166, 0xffffb547, 0xffff5cd6, 0xffb8a4ff };
    return juce::Colour (c[l]);
}
/** General MIDI drum notes (FPC / drum machines). The 808 is pitched and gets its own file. */
inline int gmNote (int lane) { static const int n[] = { 36, -1, 38, 39, 42, 46, 37, 49 }; return n[lane]; }

struct Step
{
    bool on = false;
    juce::uint8 vel = 100;
    juce::uint8 rat = 1;   // roll: 1 = single hit, 2 = 32nds, 3 = triplet roll, 4 = 64ths
    juce::int8 pitch = 0;  // 808: semitones above the chord root (12 = octave up)
    bool glide = false;    // 808: slide into this note
};

struct Pattern
{
    int bars = 2;
    std::array<std::array<Step, kMaxSteps>, kLanes> s {};
    int steps() const { return bars * kStepsPerBar; }
    void clearLane (int l) { for (auto& x : s[(size_t) l]) x = Step(); }
};

// ============================================================================================ styles
struct Style
{
    const char* name;
    juce::uint32 colour;
    const char* tempo;
    bool halfTime;                    // snare on beat 3 (trap) instead of 2 & 4
    std::vector<std::string> kicks;   // 16-step templates, 'x' = hit
    int hatRate;                      // 0 = 8ths, 1 = 16ths, 2 = drill triplet-feel
    float hatFill, rolls, openHat, perc, ghost, crash, glide;
    int clapMode;                     // 0 none, 1 layer with snare, 2 clap instead of snare
    int mode808;                      // 0 = follows kick, 1 = long notes on chord changes, 2 = sparse
    float swing;                      // 0..1
    const char* blurb;
};

inline const std::vector<Style>& styles()
{
    static const std::vector<Style> s = {
        { "Trap", 0xffa46bff, "130-160 BPM", true,
          { "x.........x.....", "x......x..x.....", "x.........x..x..", "x..x......x.....", "x.....x...x..x.." },
          0, 0.45f, 0.55f, 0.3f, 0.25f, 0.15f, 0.3f, 0.3f, 1, 0, 0.0f, "Half-time snare, rolling hats, 808 on the kick" },
        { "Dark Trap", 0xff6b5cff, "130-150 BPM", true,
          { "x.........x.....", "x..........x....", "x.......x.......", "x.....x.........", "x.........x...x." },
          0, 0.25f, 0.35f, 0.15f, 0.4f, 0.1f, 0.2f, 0.55f, 2, 0, 0.0f, "Sparse and menacing, long sliding 808s" },
        { "Drill", 0xff5ce1e6, "140-145 BPM", true,
          { "x.....x...x.....", "x..x......x..x..", "x.....x....x....", "x......x..x...x." },
          2, 0.5f, 0.45f, 0.1f, 0.3f, 0.35f, 0.15f, 0.75f, 1, 0, 0.0f, "Triplet hats, extra snares, gliding 808s" },
        { "Rage", 0xffff4d5e, "150-170 BPM", true,
          { "x.x...x.x.x...x.", "x...x.x...x.x...", "x.x.x...x.x.x...", "x.x...x...x.x.x." },
          0, 0.3f, 0.35f, 0.5f, 0.15f, 0.05f, 0.6f, 0.2f, 1, 0, 0.0f, "Pounding kicks + distorted 808s, open hats" },
        { "Plugg", 0xffff8fab, "150-160 BPM", true,
          { "x.....x...x..x..", "x..x....x.x.....", "x.....x...x.....", "x..x..x...x....." },
          0, 0.35f, 0.2f, 0.25f, 0.65f, 0.1f, 0.1f, 0.3f, 2, 0, 0.0f, "Bouncy claps, lots of perc, smooth 808" },
        { "Pluggnb", 0xffd96bff, "140-155 BPM", true,
          { "x......x..x.....", "x.........x..x..", "x..x......x.....", "x......x...x...." },
          0, 0.3f, 0.2f, 0.3f, 0.7f, 0.15f, 0.1f, 0.4f, 1, 0, 0.0f, "Soft R&B trap, rims and bells" },
        { "Emo Rap", 0xff6b8cff, "130-160 BPM", true,
          { "x.........x.....", "x......x...x....", "x.........x..x..", "x.....x...x....." },
          0, 0.3f, 0.25f, 0.35f, 0.15f, 0.1f, 0.35f, 0.25f, 1, 0, 0.0f, "Simple sad-trap groove, open hats, crash hits" },
        { "Hyperpop", 0xffff5cd6, "150-180 BPM", false,
          { "x...x...x...x...", "x..x..x...x..x..", "x...x...x.x.x...", "x.x...x.x...x..." },
          1, 0.6f, 0.5f, 0.3f, 0.3f, 0.1f, 0.7f, 0.15f, 1, 0, 0.0f, "Full-time, busy, glitchy rolls and crashes" },
        { "Jersey Club", 0xffffd166, "135-145 BPM", false,
          { "x...x...x.x.x...", "x...x...x.xx.x..", "x..x..x.x.x.x...", "x...x..xx.x.x..." },
          0, 0.2f, 0.15f, 0.2f, 0.8f, 0.05f, 0.2f, 0.1f, 2, 2, 0.0f, "Bouncy kick triplets, bed-squeak perc" },
        { "Boom Bap", 0xffe3b27a, "85-95 BPM", false,
          { "x.......x.x.....", "x......x.x......", "x.........xx....", "x.x.......x....." },
          0, 0.1f, 0.0f, 0.3f, 0.15f, 0.2f, 0.1f, 0.0f, 0, 2, 0.35f, "Swung 90s backbeat" },
        { "Lo-fi", 0xff7ee0a1, "70-90 BPM", false,
          { "x.......x.......", "x......x..x.....", "x.........x.....", "x.......x..x...." },
          0, 0.1f, 0.0f, 0.15f, 0.35f, 0.25f, 0.0f, 0.0f, 0, 1, 0.55f, "Lazy, heavy swing, soft hits" },
        { "R&B", 0xffff9f43, "65-100 BPM", false,
          { "x......x..x.....", "x.........x..x..", "x..x......x.....", "x......x.x......" },
          1, 0.4f, 0.15f, 0.2f, 0.35f, 0.25f, 0.1f, 0.2f, 1, 1, 0.2f, "Smooth 16th hats, rims, long bass" },
        { "Pop Punk", 0xff4dd0a0, "160-190 BPM", false,
          { "x.......x.x.....", "x.x.....x.......", "x.......x...x...", "x.x.....x.x....." },
          0, 0.0f, 0.0f, 0.1f, 0.0f, 0.05f, 0.9f, 0.0f, 0, 0, 0.0f, "Live-band feel, crash on the one" },
    };
    return s;
}

struct GenOptions
{
    int style = 0;
    float complexity = 0.5f; // 0..1
    float rolls = 0.5f;      // 0..1, scales the style's roll amount
    float glide = 0.5f;      // 0..1, scales the style's 808 slide amount
    juce::uint32 seed = 1;
};

// ============================================================================================ generator
inline void genLane (Pattern& p, int lane, const GenOptions& o)
{
    const auto& st = styles()[(size_t) o.style];
    juce::Random r ((juce::int64) o.seed * 977 + lane * 131 + o.style * 17);
    const int bars = p.bars, n = p.steps();
    const float cx = o.complexity;
    p.clearLane (lane);
    auto& L = p.s[(size_t) lane];
    auto hit = [&] (int i, int vel) { if (i >= 0 && i < n) { L[(size_t) i].on = true; L[(size_t) i].vel = (juce::uint8) juce::jlimit (1, 127, vel); } };
    auto snareSteps = [&] (int bar) -> std::vector<int>
    {
        std::vector<int> v;
        if (st.halfTime) v.push_back (bar * 16 + 8); else { v.push_back (bar * 16 + 4); v.push_back (bar * 16 + 12); }
        return v;
    };
    // the kick template is shared by kick + 808 (same seed so they line up)
    juce::Random kr ((juce::int64) o.seed * 311 + o.style * 7);
    std::vector<std::string> kickBars;
    {
        const auto& a = st.kicks[(size_t) kr.nextInt ((int) st.kicks.size())];
        const auto& b = st.kicks[(size_t) kr.nextInt ((int) st.kicks.size())];
        for (int bar = 0; bar < bars; ++bar)
        {
            std::string t = (bar % 2 == 0) ? a : b;
            // variations: move / add a kick depending on complexity
            for (int i = 1; i < 16; ++i)
            {
                const bool snareHere = st.halfTime ? i == 8 : (i == 4 || i == 12);
                if (t[(size_t) i] == '.' && ! snareHere && kr.nextFloat() < 0.06f * cx) t[(size_t) i] = 'x';
                else if (t[(size_t) i] == 'x' && i != 0 && kr.nextFloat() < 0.08f * cx) t[(size_t) i] = '.';
            }
            if (bar == bars - 1 && bars > 1 && kr.nextFloat() < 0.5f + 0.4f * cx) { t[14] = 'x'; t[15] = kr.nextBool() ? 'x' : '.'; } // end-of-loop push
            kickBars.push_back (t);
        }
    }

    switch (lane)
    {
        case Kick:
            for (int bar = 0; bar < bars; ++bar)
                for (int i = 0; i < 16; ++i) if (kickBars[(size_t) bar][(size_t) i] == 'x') hit (bar * 16 + i, i % 4 == 0 ? 120 : 108);
            break;

        case Bass808:
        {
            if (st.mode808 == 0)
            {
                for (int bar = 0; bar < bars; ++bar)
                {
                    int kicksInBar = 0;
                    for (char ch : kickBars[(size_t) bar]) kicksInBar += ch == 'x';
                    int dropped = 0; // leave out at most one kick per busy bar so the 808 breathes
                    for (int i = 0; i < 16; ++i)
                        if (kickBars[(size_t) bar][(size_t) i] == 'x')
                        {
                            if (i != 0 && kicksInBar >= 4 && dropped == 0 && r.nextFloat() < 0.12f) { ++dropped; continue; }
                            hit (bar * 16 + i, 110);
                        }
                }
                // extra 808 notes between kicks
                for (int i = 0; i < n; ++i) if (! L[(size_t) i].on && i % 2 == 0 && r.nextFloat() < 0.05f + 0.1f * cx) hit (i, 100);
            }
            else if (st.mode808 == 1)
                for (int bar = 0; bar < bars; ++bar) { hit (bar * 16, 110); if (r.nextFloat() < 0.3f + 0.4f * cx) hit (bar * 16 + (r.nextBool() ? 10 : 7), 100); }
            else
                for (int bar = 0; bar < bars; ++bar)
                    for (int i = 0; i < 16; ++i)
                        if (kickBars[(size_t) bar][(size_t) i] == 'x' && (i == 0 || r.nextFloat() < 0.45f)) hit (bar * 16 + i, 105);
            // pitch movement: octave jumps + 5ths on short notes, slides into them
            const float glide = st.glide * (0.4f + 1.2f * o.glide);
            int prev = 0;
            for (int i = 0; i < n; ++i)
            {
                auto& x = L[(size_t) i];
                if (! x.on) continue;
                int next = i + 1; while (next < n && ! L[(size_t) next].on) ++next;
                const bool shortNote = next - i <= 3;
                int p0 = 0;
                const float roll = r.nextFloat();
                if (i % 16 != 0)
                {
                    if (roll < 0.18f * (0.5f + cx)) p0 = 12;
                    else if (roll < 0.26f * (0.5f + cx)) p0 = 7;
                    else if (roll < 0.30f * (0.5f + cx)) p0 = -2;
                    if (shortNote && roll > 0.85f) p0 = 12;
                }
                x.pitch = (juce::int8) p0;
                x.glide = i > 0 && p0 != prev && r.nextFloat() < glide;
                prev = p0;
            }
            break;
        }

        case Snare:
        case Clap:
        {
            const bool isClap = lane == Clap;
            const bool main = (st.clapMode == 2) ? isClap : ! isClap;
            for (int bar = 0; bar < bars; ++bar)
            {
                if (main || (isClap && st.clapMode == 1))
                    for (int sIdx : snareSteps (bar)) hit (sIdx, isClap && ! main ? 100 : 118);
                if (! main) continue;
                // drill / ghost snares
                if (o.style == 2) // Drill: the extra off-beat snare
                {
                    if (bar % 2 == 1 || r.nextFloat() < cx * 0.5f) hit (bar * 16 + (r.nextBool() ? 14 : 3), 104);
                }
                for (int i = 0; i < 16; ++i)
                    if (! L[(size_t) (bar * 16 + i)].on && i % 2 == 1 && r.nextFloat() < st.ghost * cx * 0.6f) hit (bar * 16 + i, 52 + r.nextInt (20));
            }
            // fill on the last bar
            if (main && bars > 1 && r.nextFloat() < 0.25f + 0.5f * cx)
            {
                const int b = (bars - 1) * 16;
                const int start = cx > 0.6f ? 12 : 13;
                for (int i = start; i < 16; ++i) { hit (b + i, 70 + (i - start) * 12); if (st.rolls > 0.3f && r.nextFloat() < o.rolls) L[(size_t) (b + i)].rat = 2; }
            }
            break;
        }

        case Hat:
        {
            const float rollAmt = st.rolls * o.rolls * 2.0f;
            for (int i = 0; i < n; ++i)
            {
                const int b = i % 16;
                bool on = false; int vel = 90;
                if (st.hatRate == 0) { on = b % 2 == 0 || r.nextFloat() < st.hatFill * cx * 0.5f; vel = b % 4 == 0 ? 100 : (b % 2 == 0 ? 84 : 70); }
                else if (st.hatRate == 1) { on = b % 2 == 0 || r.nextFloat() < 0.55f + 0.4f * cx; vel = b % 4 == 0 ? 100 : (b % 2 == 0 ? 82 : 64); }
                else { static const char* tri = "x..x..x.x..x..x."; on = tri[b] == 'x' || r.nextFloat() < st.hatFill * cx * 0.35f; vel = tri[b] == 'x' ? 96 : 72; }
                if (on) hit (i, vel + r.nextInt (8));
            }
            // rolls: more likely right before the snare and at the end of a bar
            for (int i = 0; i < n; ++i)
            {
                const int b = i % 16;
                float pr = rollAmt * 0.06f;
                if (b == 6 || b == 7 || b == 14 || b == 15) pr *= 3.5f;
                if (st.hatRate == 2 && (b == 4 || b == 12)) pr *= 3.0f;
                if (r.nextFloat() < pr)
                {
                    const int len = 1 + r.nextInt (cx > 0.5f ? 3 : 2);
                    const int rat = st.hatRate == 2 ? 3 : (r.nextFloat() < 0.55f ? 2 : (r.nextFloat() < 0.6f ? 3 : 4));
                    for (int k = 0; k < len && i + k < n; ++k) { hit (i + k, 78 + k * 8); L[(size_t) (i + k)].rat = (juce::uint8) rat; }
                    i += len;
                }
            }
            // a few gaps for bounce
            for (int i = 0; i < n; ++i) if (L[(size_t) i].on && L[(size_t) i].rat == 1 && i % 4 != 0 && r.nextFloat() < 0.06f * (1 - cx)) L[(size_t) i].on = false;
            break;
        }

        case OpenHat:
            for (int bar = 0; bar < bars; ++bar)
                for (int b : { 6, 14, 10, 2 })
                    if (r.nextFloat() < st.openHat * (b == 6 || b == 14 ? 1.0f : 0.35f) * (0.6f + 0.6f * cx)) hit (bar * 16 + b, 88);
            break;

        case Perc:
        {
            static const std::vector<std::vector<int>> pats { { 3, 6, 11 }, { 2, 7, 10, 15 }, { 3, 10, 13 }, { 5, 11, 14 }, { 1, 3, 6, 9, 11, 14 } };
            const auto& pt = pats[(size_t) r.nextInt ((int) pats.size())];
            for (int bar = 0; bar < bars; ++bar)
                for (int b : pt)
                    if (r.nextFloat() < st.perc * (0.6f + 0.6f * cx)) hit (bar * 16 + b, 76 + r.nextInt (20));
            break;
        }

        case Crash:
            if (r.nextFloat() < st.crash) hit (0, 100);
            if (bars == 4 && r.nextFloat() < st.crash * 0.5f) hit (32, 90);
            break;
        default: break;
    }
}

inline void generate (Pattern& p, const GenOptions& o)
{
    for (int l = 0; l < kLanes; ++l) genLane (p, l, o);
}

// ============================================================================================ notes
struct DNote { int lane; int pitch; double start, len; int vel; bool glide; };

struct ExportOptions
{
    float swing = 0;              // 0..1 (delays every 2nd 16th by up to an 8th-triplet feel)
    int keyRoot = 0;              // 808 root when not following chords
    int octave808 = 48;           // lowest note of the 808 range (48 = FL C4, natural pitch for a sampler 808 tuned to C)
    std::vector<int> chordRoots;  // GhostChords chord roots (absolute pitch class) ...
    std::vector<int> chordBeats;  // ... and their lengths in beats
    std::array<bool, kLanes> mute {};
};

inline int rootAt (double beat, const ExportOptions& e)
{
    if (e.chordRoots.empty()) return e.keyRoot;
    double total = 0; for (int b : e.chordBeats) total += b;
    if (total <= 0) return e.keyRoot;
    double t = std::fmod (beat, total), a = 0;
    for (size_t i = 0; i < e.chordRoots.size(); ++i) { a += e.chordBeats[i]; if (t < a - 1e-9) return e.chordRoots[i]; }
    return e.chordRoots.back();
}

inline std::vector<DNote> toNotes (const Pattern& p, const ExportOptions& e)
{
    std::vector<DNote> out;
    const int n = p.steps();
    const double stepLen = 0.25;
    auto stepTime = [&] (int i) { return i * stepLen + ((i % 2 == 1) ? e.swing * stepLen * 0.5 : 0.0); };
    for (int l = 0; l < kLanes; ++l)
    {
        if (e.mute[(size_t) l]) continue;
        const auto& L = p.s[(size_t) l];
        for (int i = 0; i < n; ++i)
        {
            const auto& x = L[(size_t) i];
            if (! x.on) continue;
            const double t0 = stepTime (i);
            if (l == Bass808)
            {
                int next = i + 1; while (next < n && ! L[(size_t) next].on) ++next;
                double end = next < n ? stepTime (next) : n * stepLen;
                const bool nextGlides = next < n && L[(size_t) next].glide;
                if (nextGlides) end += 0.06; // overlap so mono/portamento synths slide
                const int pc = rootAt (t0, e);
                const int base = e.octave808 + ((pc - e.octave808 % 12) % 12 + 12) % 12;
                out.push_back ({ l, juce::jlimit (0, 127, base + x.pitch), t0, std::max (0.05, end - t0 - (nextGlides ? 0.0 : 0.01)), x.vel, x.glide });
                continue;
            }
            const int rat = std::max (1, (int) x.rat);
            const double sub = stepLen / rat;
            for (int k = 0; k < rat; ++k)
            {
                const int v = rat == 1 ? x.vel : juce::jlimit (1, 127, (int) x.vel - 10 + k * 20 / rat);
                out.push_back ({ l, 60, t0 + k * sub, sub * 0.85, v, false });
            }
        }
    }
    std::stable_sort (out.begin(), out.end(), [] (const DNote& a, const DNote& b) { return a.start < b.start; });
    return out;
}

/** laneMask: bit per lane. gm = true writes General MIDI drum notes (one file for FPC / drum machines);
    false writes C5 (MIDI 60) for drum lanes so FL samplers play the sample at its own pitch. */
inline juce::MidiFile toMidi (const std::vector<DNote>& notes, int laneMask, bool gm, double bpm, double lengthBeats, const juce::String& name)
{
    constexpr int ppq = 960;
    juce::MidiMessageSequence seq;
    seq.addEvent (juce::MidiMessage::textMetaEvent (3, name), 0);
    seq.addEvent (juce::MidiMessage::tempoMetaEvent ((int) std::round (60000000.0 / juce::jlimit (30.0, 300.0, bpm))), 0);
    seq.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0);
    for (auto& n : notes)
    {
        if (! (laneMask & (1 << n.lane))) continue;
        int pitch = n.pitch;
        if (gm && n.lane != Bass808) pitch = gmNote (n.lane);
        const double on = std::round (n.start * ppq), off = std::round ((n.start + n.len) * ppq);
        seq.addEvent (juce::MidiMessage::noteOn (gm && n.lane != Bass808 ? 10 : 1, pitch, (juce::uint8) n.vel), on);
        seq.addEvent (juce::MidiMessage::noteOff (gm && n.lane != Bass808 ? 10 : 1, pitch), std::max (on + 1, off - 1));
    }
    seq.addEvent (juce::MidiMessage::endOfTrack(), std::round (lengthBeats * ppq));
    seq.updateMatchedPairs();
    juce::MidiFile f;
    f.setTicksPerQuarterNote (ppq);
    f.addTrack (seq);
    return f;
}

inline bool writeMidi (const juce::File& file, const juce::MidiFile& mf)
{
    file.deleteFile();
    juce::FileOutputStream os (file);
    return os.openedOk() && mf.writeTo (os, 1);
}
} // namespace gd
