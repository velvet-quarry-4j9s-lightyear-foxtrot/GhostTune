#pragma once
// GhostLink: lets the Ghost plugins share what you set in GhostChords (key, scale, chord changes).
// GhostChords writes a tiny file in your user app-data folder; GhostTune and GhostDrums check it twice a second.
// Works across separate plugin files (and even separate processes), with nothing to set up.
#include <juce_core/juce_core.h>
#include <vector>

namespace ghostlink
{
// GhostChords scale order: Major, Minor, Dorian, Phrygian, Lydian, Mixolydian, Harmonic Minor
inline const juce::StringArray& scaleNames()
{
    static const juce::StringArray s { "Major", "Minor", "Dorian", "Phrygian", "Lydian", "Mixolydian", "Harmonic Minor" };
    return s;
}

struct State
{
    int key = 0;                 // tonic pitch class 0..11 (C = 0)
    int scale = 1;               // index into scaleNames()
    double bpm = 0;
    std::vector<int> chordRoots; // absolute pitch class of each chord's root
    std::vector<int> chordBeats; // length of each chord in beats
    std::vector<juce::String> chordNames;
    juce::int64 stamp = 0;       // ms since epoch when written
    bool valid = false;
};

inline juce::File linkFile()
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("ptwn.ghst").getChildFile ("GhostLink.xml");
}

inline bool publish (const State& s)
{
    juce::XmlElement x ("GhostLink");
    x.setAttribute ("key", s.key);
    x.setAttribute ("scale", s.scale);
    x.setAttribute ("bpm", s.bpm);
    x.setAttribute ("stamp", juce::String (juce::Time::currentTimeMillis()));
    for (size_t i = 0; i < s.chordRoots.size(); ++i)
    {
        auto* c = x.createNewChildElement ("Chord");
        c->setAttribute ("root", s.chordRoots[i]);
        c->setAttribute ("beats", i < s.chordBeats.size() ? s.chordBeats[i] : 4);
        c->setAttribute ("name", i < s.chordNames.size() ? s.chordNames[i] : juce::String());
    }
    auto f = linkFile();
    f.getParentDirectory().createDirectory();
    juce::TemporaryFile tmp (f);
    if (! x.writeTo (tmp.getFile())) return false;
    return tmp.overwriteTargetFileWithTemporary();
}

/** Reads the link file if it changed since `lastStamp`. Returns true when `out` was updated. */
inline bool readIfNew (State& out, juce::int64& lastStamp)
{
    auto f = linkFile();
    if (! f.existsAsFile()) return false;
    auto x = juce::XmlDocument::parse (f); // tiny file, cheap to parse twice a second
    if (x == nullptr || ! x->hasTagName ("GhostLink")) return false;
    const auto stamp = x->getStringAttribute ("stamp").getLargeIntValue();
    if (stamp == lastStamp) return false;
    lastStamp = stamp;
    State s;
    s.key = juce::jlimit (0, 11, x->getIntAttribute ("key", 0));
    s.scale = juce::jlimit (0, scaleNames().size() - 1, x->getIntAttribute ("scale", 1));
    s.bpm = x->getDoubleAttribute ("bpm", 0);
    s.stamp = x->getStringAttribute ("stamp").getLargeIntValue();
    for (auto* c : x->getChildWithTagNameIterator ("Chord"))
    {
        s.chordRoots.push_back (juce::jlimit (0, 11, c->getIntAttribute ("root", 0)));
        s.chordBeats.push_back (juce::jlimit (1, 16, c->getIntAttribute ("beats", 4)));
        s.chordNames.push_back (c->getStringAttribute ("name"));
    }
    s.valid = true;
    out = s;
    return true;
}
} // namespace ghostlink
