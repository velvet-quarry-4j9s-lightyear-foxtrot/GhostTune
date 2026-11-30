#pragma once
// Your progress: XP, rank, daily streak, finished lessons, and spaced-repetition review cards (Leitner boxes).
// Saved once per computer (not per FL project), so it follows you between beats.
#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>
#include <map>

namespace gth
{
inline int today() { return (int) (juce::Time::getCurrentTime().toMilliseconds() / 86400000LL - (juce::Time::getCurrentTime().getUTCOffsetSeconds() < 0 ? 0 : 0)); }
inline int localDay (juce::Time t) { return (int) ((t.toMilliseconds() + (juce::int64) t.getUTCOffsetSeconds() * 1000) / 86400000LL); }

struct Rank { int xp; const char* name; };
inline const std::vector<Rank>& ranks()
{
    static const std::vector<Rank> r { { 0, "Rookie" }, { 300, "Beatmaker" }, { 900, "Producer" }, { 2000, "Songwriter" }, { 3600, "Composer" },
                                       { 5600, "Arranger" }, { 8000, "Theorist" }, { 11000, "Maestro" }, { 15000, "Ghost Legend" } };
    return r;
}

struct Progress
{
    int xp = 0, streak = 0, bestStreak = 0, lastDay = -1;
    int answered = 0, correct = 0;
    struct LessonState { bool done = false; int score = 0; int page = 0; };
    std::map<juce::String, LessonState> lessons;
    struct Card { int box = 0; int due = 0; int seen = 0, right = 0; };
    std::map<juce::String, Card> cards;          // "lessonId#n"
    std::map<juce::String, std::pair<int, int>> skills;   // skill -> right, total
    std::map<juce::String, int> unitTests;        // unit id -> best %
    bool flNames = false;                         // show FL Studio octave numbers (middle C = C5)
    float volume = 0.8f;
    juce::String lastLesson, lastPluginLesson;

    static int boxDays (int box) { static const int d[6] = { 0, 1, 3, 7, 16, 35 }; return d[juce::jlimit (0, 5, box)]; }

    juce::String rankName() const { const char* n = ranks()[0].name; for (auto& r : ranks()) if (xp >= r.xp) n = r.name; return n; }
    int rankIndex() const { int i = 0; for (int k = 0; k < (int) ranks().size(); ++k) if (xp >= ranks()[(size_t) k].xp) i = k; return i; }
    /** 0..1 progress to the next rank. */
    float rankProgress() const
    {
        const int i = rankIndex();
        if (i + 1 >= (int) ranks().size()) return 1.0f;
        return (float) (xp - ranks()[(size_t) i].xp) / (float) (ranks()[(size_t) i + 1].xp - ranks()[(size_t) i].xp);
    }
    int nextRankXp() const { const int i = rankIndex(); return i + 1 < (int) ranks().size() ? ranks()[(size_t) i + 1].xp : xp; }

    /** Call when you do anything: keeps the daily streak. */
    void touch (int day)
    {
        if (lastDay == day) return;
        streak = (lastDay == day - 1) ? streak + 1 : 1;
        bestStreak = std::max (bestStreak, streak);
        lastDay = day;
    }
    int streakNow (int day) const { return (lastDay == day || lastDay == day - 1) ? streak : 0; }

    /** A lesson question answered. Leitner: right moves the card up a box (due later), wrong sends it back to box 1. */
    void answer (const juce::String& cardKey, const juce::String& skill, bool right, bool firstTry, int day)
    {
        touch (day);
        ++answered; if (right) ++correct;
        if (right) xp += firstTry ? 10 : 4;
        if (skill.isNotEmpty()) { auto& s = skills[skill]; s.second++; if (right && firstTry) s.first++; }
        if (cardKey.isNotEmpty())
        {
            auto& c = cards[cardKey];
            ++c.seen;
            if (right && firstTry) { ++c.right; c.box = std::min (5, c.box + 1); }
            else c.box = 1;
            c.due = day + boxDays (c.box);
        }
    }
    void finishLesson (const juce::String& id, int scorePercent, int day)
    {
        touch (day);
        auto& l = lessons[id];
        if (! l.done) xp += 50;
        l.done = true; l.score = std::max (l.score, scorePercent);
    }
    std::vector<juce::String> due (int day, int maxCards = 30) const
    {
        std::vector<std::pair<int, juce::String>> v;
        for (auto& [k, c] : cards) if (c.due <= day) v.push_back ({ c.due * 10 + c.box, k });
        std::sort (v.begin(), v.end());
        std::vector<juce::String> r;
        for (auto& p : v) { if ((int) r.size() >= maxCards) break; r.push_back (p.second); }
        return r;
    }
    int lessonsDone() const { int n = 0; for (auto& [k, l] : lessons) if (l.done) ++n; return n; }

    juce::ValueTree toTree() const
    {
        juce::ValueTree t ("GhostTheoryProgress");
        t.setProperty ("xp", xp, nullptr); t.setProperty ("streak", streak, nullptr); t.setProperty ("best", bestStreak, nullptr);
        t.setProperty ("lastDay", lastDay, nullptr); t.setProperty ("answered", answered, nullptr); t.setProperty ("correct", correct, nullptr);
        t.setProperty ("flNames", flNames, nullptr); t.setProperty ("volume", volume, nullptr);
        t.setProperty ("lastLesson", lastLesson, nullptr); t.setProperty ("lastPluginLesson", lastPluginLesson, nullptr);
        for (auto& [k, l] : lessons) { juce::ValueTree c ("L"); c.setProperty ("id", k, nullptr); c.setProperty ("done", l.done, nullptr); c.setProperty ("score", l.score, nullptr); c.setProperty ("page", l.page, nullptr); t.appendChild (c, nullptr); }
        for (auto& [k, cd] : cards) { juce::ValueTree c ("C"); c.setProperty ("k", k, nullptr); c.setProperty ("b", cd.box, nullptr); c.setProperty ("d", cd.due, nullptr); c.setProperty ("s", cd.seen, nullptr); c.setProperty ("r", cd.right, nullptr); t.appendChild (c, nullptr); }
        for (auto& [k, s] : skills) { juce::ValueTree c ("S"); c.setProperty ("k", k, nullptr); c.setProperty ("r", s.first, nullptr); c.setProperty ("t", s.second, nullptr); t.appendChild (c, nullptr); }
        for (auto& [k, v] : unitTests) { juce::ValueTree c ("U"); c.setProperty ("k", k, nullptr); c.setProperty ("v", v, nullptr); t.appendChild (c, nullptr); }
        return t;
    }
    void fromTree (const juce::ValueTree& t)
    {
        if (! t.hasType ("GhostTheoryProgress")) return;
        *this = {};
        xp = t["xp"]; streak = t["streak"]; bestStreak = t["best"]; lastDay = t.getProperty ("lastDay", -1);
        answered = t["answered"]; correct = t["correct"]; flNames = t["flNames"]; volume = (float) t.getProperty ("volume", 0.8);
        lastLesson = t["lastLesson"].toString(); lastPluginLesson = t["lastPluginLesson"].toString();
        for (auto c : t)
        {
            if (c.hasType ("L")) lessons[c["id"].toString()] = { (bool) c["done"], (int) c["score"], (int) c["page"] };
            else if (c.hasType ("C")) cards[c["k"].toString()] = { (int) c["b"], (int) c["d"], (int) c["s"], (int) c["r"] };
            else if (c.hasType ("S")) skills[c["k"].toString()] = { (int) c["r"], (int) c["t"] };
            else if (c.hasType ("U")) unitTests[c["k"].toString()] = (int) c["v"];
        }
    }
    static juce::File file()
    {
        if (auto* e = std::getenv ("GHOSTTHEORY_PROGRESS")) return juce::File (e);
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory).getChildFile ("ptwn.ghst").getChildFile ("GhostTheory").getChildFile ("progress.xml");
    }
    bool save() const
    {
        auto f = file(); f.getParentDirectory().createDirectory();
        if (auto x = toTree().createXml()) return x->writeTo (f);
        return false;
    }
    void load()
    {
        if (auto x = juce::XmlDocument::parse (file())) fromTree (juce::ValueTree::fromXml (*x));
    }
};
} // namespace gth
