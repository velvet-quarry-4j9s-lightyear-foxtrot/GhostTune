#pragma once
// GhostMix ASSIST link: every GhostMix in the project registers here (same plugin binary = same process memory),
// so the GhostMix on the master can capture what every track plays, analyse the whole mix and set their knobs.
//
// Slots live in a fixed pool that is never freed, so the audio thread can hold a slot pointer without locks:
// a slot whose plugin was removed just goes quiet.
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>
#include <atomic>
#include <mutex>

class GhostMixProcessor;

namespace gm
{
struct LinkSlot
{
    std::atomic<bool> used { false };
    std::atomic<GhostMixProcessor*> owner { nullptr };   // message-thread use only
    int index = 0;

    // ---- linked sidechain: each instance publishes its output (mono) so others can duck to it without routing
    static constexpr int ringSize = 1 << 13; // longest host block we support for linked ducking
    float ring[ringSize] {};
    std::atomic<juce::int64> ringWritten { 0 };
    void publish (const float* L, const float* R, int n)
    {
        juce::int64 w = ringWritten.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i) ring[(size_t) ((w + i) & (ringSize - 1))] = 0.5f * (L[i] + R[i]);
        ringWritten.store (w + n, std::memory_order_release);
    }
    /** Copies the newest n samples (or silence if nothing is being published). */
    void readLatest (float* dst, int n) const
    {
        const juce::int64 w = ringWritten.load (std::memory_order_acquire);
        if (w < n || n > ringSize) { std::fill (dst, dst + n, 0.0f); return; }
        for (int i = 0; i < n; ++i) dst[i] = ring[(size_t) ((w - n + i) & (ringSize - 1))];
    }

    // ---- capture for ASSIST (armed from the message thread, filled by the audio thread)
    // state: 0 idle, 1 armed (starts on the first block where the song is playing), 2 recording, 3 done
    std::atomic<int> capState { 0 };
    std::atomic<juce::int64> capBegan { -1 };   // host sample position where recording started (-1 = no timeline)
    juce::AudioBuffer<float> capOut;            // stereo: what this track sends out
    std::atomic<int> capLen { 0 };
    double capSr = 48000;
    /** Audio thread: feed the processed block. */
    void capture (const float* L, const float* R, int n, bool playing, juce::int64 hostTime)
    {
        int st = capState.load (std::memory_order_acquire);
        if (st == 1 && playing) { capBegan.store (hostTime); capLen.store (0); capState.store (st = 2); }
        if (st != 2 || ! playing) return;
        int len = capLen.load (std::memory_order_relaxed);
        const int take = std::min (n, capOut.getNumSamples() - len);
        if (take > 0) { capOut.copyFrom (0, len, L, take); capOut.copyFrom (1, len, R, take); len += take; capLen.store (len, std::memory_order_release); }
        if (len >= capOut.getNumSamples()) capState.store (3, std::memory_order_release);
    }
};

class Link
{
public:
    static constexpr int poolSize = 128;
    static Link& get() { static Link l; return l; }

    LinkSlot* acquire (GhostMixProcessor* owner)
    {
        std::lock_guard<std::mutex> lk (m);
        for (int i = 0; i < poolSize; ++i)
            if (! slots[i].used.load())
            {
                auto& s = slots[i];
                s.index = i; s.owner.store (owner); s.capState.store (0); s.capLen.store (0);
                std::fill (std::begin (s.ring), std::end (s.ring), 0.0f);
                s.used.store (true);
                return &s;
            }
        return nullptr;
    }
    void release (LinkSlot* s)
    {
        if (s == nullptr) return;
        std::lock_guard<std::mutex> lk (m);
        s->owner.store (nullptr); s->capState.store (0);
        std::fill (std::begin (s->ring), std::end (s->ring), 0.0f);
        s->used.store (false);
    }
    /** All live instances (message thread). */
    std::vector<GhostMixProcessor*> instances()
    {
        std::lock_guard<std::mutex> lk (m);
        std::vector<GhostMixProcessor*> v;
        for (auto& s : slots) if (s.used.load()) if (auto* o = s.owner.load()) v.push_back (o);
        return v;
    }
    LinkSlot* slot (int i) { return juce::isPositiveAndBelow (i, poolSize) ? &slots[i] : nullptr; }

private:
    Link() = default;
    std::mutex m;
    LinkSlot slots[poolSize];
};
} // namespace gm
