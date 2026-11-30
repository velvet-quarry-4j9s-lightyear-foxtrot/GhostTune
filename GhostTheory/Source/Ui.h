#pragma once
// GhostTheory UI building blocks. The classes live in Ui.cpp; the editor only needs these factories.
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"
#include "Quiz.h"

namespace gth
{
/** Shared services for every view. */
struct Ctx
{
    explicit Ctx (GhostTheoryProcessor& p);
    GhostTheoryProcessor& proc;
    juce::Typeface::Ptr bravura;
    juce::Random rnd;

    // where keyboard / tap input goes (the visible question that's waiting for it)
    void* keysOwner = nullptr;
    std::function<void (int note, bool on, double time)> keysTarget;
    void* tapOwner = nullptr;
    std::function<void (double time)> tapTarget;
    void claimKeys (void* owner, std::function<void (int, bool, double)> f) { keysOwner = owner; keysTarget = std::move (f); }
    void releaseKeys (void* owner) { if (keysOwner == owner) { keysOwner = nullptr; keysTarget = nullptr; } }
    void claimTaps (void* owner, std::function<void (double)> f) { tapOwner = owner; tapTarget = std::move (f); }
    void releaseTaps (void* owner) { if (tapOwner == owner) { tapOwner = nullptr; tapTarget = nullptr; } }

    std::function<void()> progressChanged;
    std::function<void (const juce::String&)> toast;
    std::function<void (int tab)> showTab;

    int day() const { return localDay (juce::Time::getCurrentTime()); }
    juce::String noteName (const Note& n, bool withOct = true) const { return withOct ? (proc.progress.flNames ? n.name (false, true) + juce::String (n.oct + 1) : n.name (true, true)) : n.name (false, true); }
    juce::String midiName (int m) const { return noteName (Note::fromMidi (m)); }
    int play (std::shared_ptr<Clip> c) { c->id = ++clipCounter; proc.play (c); return c->id; }
    int playSteps (const std::vector<std::vector<int>>& steps, const std::vector<double>& beats, double bpm, int inst = keys) { return play (ClipMaker::steps (steps, beats, bpm, inst)); }
    void answered (const juce::String& cardKey, const juce::String& skill, bool right, bool firstTry);
    int clipCounter = 0;
};

std::unique_ptr<juce::Component> makeCourseTab (Ctx&, const Course&, bool pluginCourse);
std::unique_ptr<juce::Component> makePracticeTab (Ctx&);
std::unique_ptr<juce::Component> makeToolsTab (Ctx&);
std::unique_ptr<juce::Component> makeProgressTab (Ctx&);
std::unique_ptr<juce::Component> makeKeyboardBar (Ctx&);
/** Draws a rich text line: **bold**, `knob names`. Returns height used. */
int drawRich (juce::Graphics&, const juce::String& text, juce::Rectangle<int> area, float size, juce::Colour col, bool measureOnly = false);
} // namespace gth
