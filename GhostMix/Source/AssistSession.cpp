#include "AssistSession.h"
#include "PluginProcessor.h"
#include "Link.h"

using namespace juce;

namespace gm
{
AssistSession::AssistSession (GhostMixProcessor& o) : Thread ("GhostMix ASSIST"), owner (o)
{
    refs.resize ((size_t) maxRefs);
}

AssistSession::~AssistSession()
{
    stopThread (4000);
    refPool.removeAllJobs (true, 4000);
}

// ------------------------------------------------------------------ references
void AssistSession::loadReference (int slot, const File& file)
{
    if (! isPositiveAndBelow (slot, maxRefs)) return;
    refLoading.store (slot);
    refPool.addJob ([this, slot, file]
    {
        auto r = assist::loadReference (file);
        {
            const ScopedLock l (lock);
            refs[(size_t) slot] = r;
        }
        refLoading.store (-1);
        refsVersion.fetch_add (1);
    });
}

void AssistSession::clearReference (int slot)
{
    if (! isPositiveAndBelow (slot, maxRefs)) return;
    const ScopedLock l (lock);
    refs[(size_t) slot] = {};
    refsVersion.fetch_add (1);
}

std::vector<assist::Reference> AssistSession::getReferences() const { const ScopedLock l (lock); return refs; }
String AssistSession::getStatus() const { const ScopedLock l (lock); return status; }
assist::Report AssistSession::getReport() const { const ScopedLock l (lock); return report; }
void AssistSession::setSelected (int i, bool sel)
{
    const ScopedLock l (lock);
    if (isPositiveAndBelow (i, (int) report.proposals.size())) report.proposals[(size_t) i].selected = sel;
}

GhostMixProcessor* AssistSession::findOwner (int slot) const
{
    for (auto* o : Link::get().instances()) if (o->getLinkIndex() == slot) return o;
    return nullptr;
}

// ------------------------------------------------------------------ analysis
void AssistSession::startAnalyze (double seconds)
{
    cancelAnalyze();
    captureSeconds = jlimit (4.0, 30.0, seconds);
    // snapshot every linked GhostMix (message thread, so the instances can't disappear under us here)
    snapshot.clear();
    std::map<String, int> seen;
    auto instances = Link::get().instances();
    for (auto* o : instances)
    {
        auto t = o->describeForAssist();
        if (t.slot < 0) continue;
        const int c = ++seen[t.name];
        if (c > 1) t.name << " " << c;
        snapshot.push_back (t);
    }
    linkedCount.store ((int) snapshot.size());
    // arm the captures: stop any old capture, give the audio threads a moment to leave it, then size and arm
    for (auto& t : snapshot) if (auto* s = Link::get().slot (t.slot)) s->capState.store (0);
    Thread::sleep (30);
    for (auto& t : snapshot)
        if (auto* s = Link::get().slot (t.slot))
        {
            auto* o = findOwner (t.slot);
            s->capSr = o != nullptr ? o->getSampleRateSafe() : 48000.0;
            s->capOut.setSize (2, (int) (captureSeconds * s->capSr), false, true, false);
            s->capOut.clear();
            s->capLen.store (0); s->capBegan.store (-1);
            s->capState.store (1, std::memory_order_release);
        }
    progress.store (0);
    phase.store (waiting);
    setStatus ("Press play in FL Studio. Play the busiest part of the song (the hook) for " + String (roundToInt (captureSeconds)) + " seconds.");
    startThread();
}

void AssistSession::cancelAnalyze()
{
    if (isThreadRunning()) stopThread (4000);
    if (phase.load() == waiting || phase.load() == recording || phase.load() == analysing)
    {
        for (auto& t : snapshot) if (auto* s = Link::get().slot (t.slot)) s->capState.store (0);
        phase.store (idle);
        setStatus ("Cancelled.");
    }
}

void AssistSession::run()
{
    auto* mine = owner.getLinkSlot();
    double extraWait = 0;
    while (! threadShouldExit())
    {
        // progress follows this (master) instance, which sees the whole mix
        int st = mine != nullptr ? mine->capState.load() : 0;
        int len = 0, total = 1;
        if (mine != nullptr) { len = mine->capLen.load(); total = jmax (1, mine->capOut.getNumSamples()); }
        else for (auto& t : snapshot) if (auto* s = Link::get().slot (t.slot)) { if (s->capLen.load() > len) { len = s->capLen.load(); total = jmax (1, s->capOut.getNumSamples()); st = s->capState.load(); } }
        progress.store ((float) len / (float) total);
        if (st == 2 && phase.load() == waiting) { phase.store (recording); setStatus ("Listening to every linked GhostMix... keep the song playing."); }
        if (st == 3)
        {
            bool all = true;
            for (auto& t : snapshot) if (auto* s = Link::get().slot (t.slot)) if (s->capState.load() == 2) all = false;
            if (all || extraWait > 1.5) break;
            extraWait += 0.05;
        }
        wait (50);
    }
    if (threadShouldExit()) return;
    phase.store (analysing);
    setStatus ("Analysing " + String ((int) snapshot.size()) + " tracks...");
    analyseCaptured();
}

void AssistSession::analyseCaptured()
{
    // collect what was recorded and line every track up on the song timeline
    struct Cap { size_t t; LinkSlot* s; int len; juce::int64 began; };
    std::vector<Cap> caps;
    std::vector<String> silentNames;
    for (size_t i = 0; i < snapshot.size(); ++i)
    {
        auto* s = Link::get().slot (snapshot[i].slot);
        if (s == nullptr) continue;
        const int st = s->capState.load();
        if (st != 3 && st != 2) { silentNames.push_back (snapshot[i].name); continue; }
        if (st == 2) s->capState.store (3);   // stop it (we take what it has)
        const int len = s->capLen.load();
        if (len < (int) (s->capSr * 3)) { silentNames.push_back (snapshot[i].name); continue; }
        caps.push_back ({ i, s, len, s->capBegan.load() });
    }
    bool timeline = ! caps.empty();
    for (auto& c : caps) if (c.began < 0) timeline = false;
    juce::int64 start = 0, end = std::numeric_limits<juce::int64>::max();
    if (timeline) for (auto& c : caps) { start = std::max (start, c.began); end = std::min (end, c.began + c.len); }

    std::vector<assist::Track> tracks;
    for (auto& c : caps)
    {
        auto t = snapshot[c.t];
        int off = 0, len = c.len;
        if (timeline) { off = (int) (start - c.began); len = (int) std::max<juce::int64> (0, end - start); }
        if (len < 8192) { silentNames.push_back (t.name); continue; }
        juce::AudioBuffer<float> b (2, len);
        b.copyFrom (0, 0, c.s->capOut, 0, off, len);
        b.copyFrom (1, 0, c.s->capOut, 1, off, len);
        t.f = assist::analyse (b, c.s->capSr);
        if (t.master) t.in = t.f;
        tracks.push_back (std::move (t));
    }
    // free the capture memory (audio threads stopped writing at state 3)
    for (auto& t : snapshot) if (auto* s = Link::get().slot (t.slot)) { s->capState.store (0); }
    Thread::sleep (20);
    for (auto& t : snapshot) if (auto* s = Link::get().slot (t.slot)) s->capOut.setSize (0, 0);

    auto refsNow = getReferences();
    const auto target = assist::combine (refsNow);
    int nRef = 0; String refName;
    for (auto& r : refsNow) if (r.ok) { ++nRef; refName = r.name; }
    const String targetName = nRef == 1 ? "\"" + refName + "\"" : String (nRef) + " references";

    auto rep = assist::diagnose (tracks, target, targetName);
    for (auto& nm : silentNames) rep.notes.add (nm + " didn't send any audio during the capture (muted, empty, or FL's Smart Disable), so it was skipped.");
    if (tracks.empty())
    {
        phase.store (failed);
        setStatus ("Nothing was captured. Make sure the song is playing and every track's GhostMix is on.");
        return;
    }
    {
        const ScopedLock l (lock);
        report = std::move (rep);
        before.clear(); applied.clear(); showingBefore = false; appliedOnce = false;
        status = "Done: " + String ((int) report.proposals.size()) + " suggestions for " + String ((int) tracks.size()) + " tracks.";
    }
    progress.store (1);
    phase.store (done);
    reportVersion.fetch_add (1);
}

// ------------------------------------------------------------------ apply / undo
int AssistSession::applySelected()
{
    if (showingBefore) toggleBeforeAfter();
    int changes = 0; bool autoLevel = false;
    std::vector<assist::Proposal> todo;
    {
        const ScopedLock l (lock);
        for (auto& p : report.proposals) if (p.selected && ! p.applied) todo.push_back (p);
    }
    std::vector<String> done;
    for (auto& p : todo)
    {
        auto* o = findOwner (p.slot);
        if (o == nullptr) continue;
        for (auto& c : p.changes)
        {
            const float cur = o->getParamValue (c.id);
            if (! before[p.slot].count (c.id)) before[p.slot][c.id] = cur;
            o->setParamValue (c.id.toRawUTF8(), c.relative ? cur + c.value : c.value);
            applied[p.slot][c.id] = o->getParamValue (c.id);
            ++changes;
        }
        if (p.runMasterAutoLevel) autoLevel = true;
        done.push_back (p.track + "|" + p.title);
    }
    {
        const ScopedLock l (lock);
        for (auto& p : report.proposals) if (std::find (done.begin(), done.end(), p.track + "|" + p.title) != done.end()) p.applied = true;
    }
    for (auto* o : Link::get().instances()) o->refreshLinks();
    if (autoLevel) owner.startAutoLevel();
    if (changes > 0) { appliedOnce = true; reportVersion.fetch_add (1); }
    return changes;
}

void AssistSession::undo()
{
    for (auto& [slot, vals] : before)
        if (auto* o = findOwner (slot))
            for (auto& [id, v] : vals) o->setParamValue (id.toRawUTF8(), v);
    before.clear(); applied.clear(); showingBefore = false; appliedOnce = false;
    {
        const ScopedLock l (lock);
        for (auto& p : report.proposals) p.applied = false;
    }
    for (auto* o : Link::get().instances()) o->refreshLinks();
    reportVersion.fetch_add (1);
}

void AssistSession::toggleBeforeAfter()
{
    if (before.empty()) return;
    auto& src = showingBefore ? applied : before;
    for (auto& [slot, vals] : src)
        if (auto* o = findOwner (slot))
            for (auto& [id, v] : vals) o->setParamValue (id.toRawUTF8(), v);
    showingBefore = ! showingBefore;
    for (auto* o : Link::get().instances()) o->refreshLinks();
    reportVersion.fetch_add (1);
}

// ------------------------------------------------------------------ state
void AssistSession::saveState (ValueTree& state) const
{
    ValueTree a ("ASSIST");
    const ScopedLock l (lock);
    for (int i = 0; i < maxRefs; ++i)
    {
        const auto& r = refs[(size_t) i];
        if (! r.ok) continue;
        ValueTree t ("REF");
        t.setProperty ("slot", i, nullptr);
        t.setProperty ("name", r.name, nullptr); t.setProperty ("path", r.path, nullptr);
        t.setProperty ("lufs", r.f.lufs, nullptr); t.setProperty ("width", r.f.widthDb, nullptr);
        t.setProperty ("lowSide", r.f.lowSideDb, nullptr); t.setProperty ("plr", r.f.plr, nullptr);
        StringArray sh; for (float v : r.f.shape) sh.add (String (v, 2));
        t.setProperty ("shape", sh.joinIntoString (","), nullptr);
        a.appendChild (t, nullptr);
    }
    state.appendChild (a, nullptr);
}

void AssistSession::loadState (ValueTree& state)
{
    auto a = state.getChildWithName ("ASSIST");
    if (! a.isValid()) return;
    {
        const ScopedLock l (lock);
        refs.assign ((size_t) maxRefs, {});
        for (auto t : a)
        {
            const int i = t.getProperty ("slot", -1);
            if (! isPositiveAndBelow (i, maxRefs)) continue;
            assist::Reference r;
            r.name = t["name"].toString(); r.path = t["path"].toString();
            r.f.lufs = t["lufs"]; r.f.widthDb = t["width"]; r.f.lowSideDb = t["lowSide"]; r.f.plr = t["plr"];
            auto sh = StringArray::fromTokens (t["shape"].toString(), ",", "");
            if (sh.size() != assist::kBands) continue;
            for (int b = 0; b < assist::kBands; ++b) r.f.shape[(size_t) b] = sh[b].getFloatValue();
            r.f.activeFrames = 1; r.ok = true;
            refs[(size_t) i] = r;
        }
    }
    state.removeChild (a, nullptr);
    refsVersion.fetch_add (1);
}
} // namespace gm
