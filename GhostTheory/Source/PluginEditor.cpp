#include "PluginEditor.h"

using namespace juce;
namespace ui = ghostui2;

GhostTheoryEditor::GhostTheoryEditor (GhostTheoryProcessor& p) : AudioProcessorEditor (p), proc (p), ctx (p)
{
    setLookAndFeel (&lnf);
    ctx.progressChanged = [this] { repaint (getLocalBounds().removeFromTop (60)); };
    ctx.toast = [this] (const String& t) { toastText = t; toastUntil = Time::getMillisecondCounterHiRes() + 3500; repaint(); };
    ctx.showTab = [this] (int i) { showTab (i); };
    pages.push_back (gth::makeCourseTab (ctx, proc.theory, false));
    pages.push_back (gth::makePracticeTab (ctx));
    pages.push_back (gth::makeToolsTab (ctx));
    pages.push_back (gth::makeCourseTab (ctx, proc.plugins, true));
    pages.push_back (gth::makeProgressTab (ctx));
    const char* names[] = { "LEARN", "PRACTICE", "TOOLS", "GHOST PLUGINS", "PROGRESS" };
    for (int i = 0; i < 5; ++i)
    {
        auto* b = tabs.add (new TextButton (names[i]));
        b->setClickingTogglesState (true); b->setRadioGroupId (1);
        b->onClick = [this, i] { showTab (i); };
        addAndMakeVisible (b);
        addChildComponent (*pages[(size_t) i]);
    }
    keyboardBar = gth::makeKeyboardBar (ctx);
    addAndMakeVisible (*keyboardBar);
    setWantsKeyboardFocus (true);
    setResizable (true, true);
    setResizeLimits (1100, 720, 1800, 1200);
    setSize (1240, 820);
    showTab (jlimit (0, 4, proc.lastTab));
    startTimerHz (30);
}

GhostTheoryEditor::~GhostTheoryEditor()
{
    proc.labActive.store (false);
    pages.clear();
    setLookAndFeel (nullptr);
}

void GhostTheoryEditor::showTab (int i)
{
    current = i; proc.lastTab = i;
    for (int k = 0; k < (int) pages.size(); ++k) pages[(size_t) k]->setVisible (k == i);
    tabs[i]->setToggleState (true, dontSendNotification);
    if (i != 0 && i != 3) proc.labActive.store (false);
    repaint();
}

void GhostTheoryEditor::paint (Graphics& g)
{
    g.fillAll (ui::bg);
    auto head = getLocalBounds().removeFromTop (60).reduced (20, 0);
    g.setFont (ui::font (26.0f, true));
    const float gw = GlyphArrangement::getStringWidth (ui::font (26.0f, true), "GHOST");
    g.setColour (Colours::white); g.drawText ("GHOST", head, Justification::centredLeft);
    g.setColour (ui::accent); g.drawText ("THEORY", head.withTrimmedLeft ((int) gw + 2), Justification::centredLeft);
    g.setColour (ui::dimText); g.setFont (ui::font (11.0f));
    g.drawText ("by ptwn.ghst.", head.withTrimmedLeft ((int) gw * 2 + 22).withTrimmedTop (8), Justification::centredLeft);
    // rank chip: rank, XP bar, streak
    auto& pr = proc.progress;
    auto chip = head.removeFromRight (380).reduced (0, 12);
    ui::panelBox (g, chip, 10);
    auto in = chip.reduced (14, 4);
    const int streak = pr.streakNow (ctx.day());
    g.setColour (streak > 0 ? ui::warm : ui::dimText); g.setFont (ui::font (12.5f, true));
    g.drawText (String (streak) + (streak == 1 ? " DAY STREAK" : " DAY STREAK"), in.removeFromRight (104), Justification::centredRight);
    g.setColour (Colours::white); g.setFont (ui::font (14.0f, true));
    g.drawText (pr.rankName(), in.removeFromLeft (110), Justification::centredLeft);
    g.setColour (ui::dimText); g.setFont (ui::font (11.0f, true));
    g.drawText (String (pr.xp) + " XP", in.removeFromRight (62), Justification::centredRight);
    auto bar = in.reduced (4, 0).withSizeKeepingCentre (in.getWidth() - 8, 8).toFloat();
    g.setColour (ui::panelHi); g.fillRoundedRectangle (bar, 4);
    g.setColour (ui::accent); g.fillRoundedRectangle (bar.withWidth (jmax (4.0f, bar.getWidth() * pr.rankProgress())), 4);
    if (toastText.isNotEmpty() && Time::getMillisecondCounterHiRes() < toastUntil)
    {
        auto t = getLocalBounds().withSizeKeepingCentre (560, 40).withY (getHeight() - 160);
        g.setColour (ui::accent.withAlpha (0.95f)); g.fillRoundedRectangle (t.toFloat(), 10);
        g.setColour (Colours::white); g.setFont (ui::font (14.0f, true));
        g.drawFittedText (toastText, t.reduced (12, 0), Justification::centred, 2);
    }
}

void GhostTheoryEditor::resized()
{
    auto r = getLocalBounds();
    r.removeFromTop (60);
    auto tabRow = r.removeFromTop (40).reduced (20, 4);
    const int tw = 150;
    for (auto* b : tabs) { b->setBounds (tabRow.removeFromLeft (tw).reduced (3, 0)); }
    keyboardBar->setBounds (r.removeFromBottom (112));
    for (auto& p : pages) p->setBounds (r);
}

bool GhostTheoryEditor::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::spaceKey && ctx.tapTarget) { ctx.tapTarget (Time::getMillisecondCounterHiRes() * 0.001); return true; }
    return false;
}

void GhostTheoryEditor::timerCallback()
{
    for (auto& e : proc.popNoteEvents())
        if (ctx.keysTarget) ctx.keysTarget (e.note, e.on, e.time);
    if (toastText.isNotEmpty() && Time::getMillisecondCounterHiRes() > toastUntil) { toastText.clear(); repaint(); }
}
