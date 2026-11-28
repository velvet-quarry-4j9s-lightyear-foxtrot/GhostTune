#include "PluginEditor.h"

using namespace gcui;
using juce::String;

juce::Font gcui::font (float size, bool bold) { return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain)); }

// ================================================================== look and feel
LookAndFeel::LookAndFeel()
{
    setColour (juce::ComboBox::backgroundColourId, panelHi);
    setColour (juce::ComboBox::textColourId, textCol);
    setColour (juce::ComboBox::arrowColourId, accent);
    setColour (juce::ComboBox::outlineColourId, line);
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, accent.withAlpha (0.35f));
    setColour (juce::PopupMenu::textColourId, textCol);
    setColour (juce::PopupMenu::headerTextColourId, accent2);
    setColour (juce::Label::textColourId, textCol);
    setColour (juce::TextButton::buttonColourId, panelHi);
    setColour (juce::TextButton::buttonOnColourId, accent);
    setColour (juce::TextButton::textColourOffId, textCol);
    setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    setColour (juce::ToggleButton::textColourId, textCol);
    setColour (juce::Slider::textBoxTextColourId, textCol);
    setColour (juce::Slider::textBoxOutlineColourId, line);
    setColour (juce::Slider::textBoxBackgroundColourId, panelHi);
    setColour (juce::TextEditor::backgroundColourId, panelHi);
    setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
}

void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& base, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    auto c = b.getToggleState() ? b.findColour (juce::TextButton::buttonOnColourId) : base;
    if (over) c = c.brighter (0.08f);
    if (down) c = c.darker (0.15f);
    const float rad = std::min (8.0f, r.getHeight() * 0.5f);
    g.setColour (c); g.fillRoundedRectangle (r, rad);
    if (! b.getToggleState()) { g.setColour (line); g.drawRoundedRectangle (r, rad, 1); }
}

void LookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setColour (b.getToggleState() ? juce::Colours::white : (b.isEnabled() ? textCol : dimText));
    g.setFont (font (std::min (13.0f, b.getHeight() * 0.48f), true));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (6, 2), juce::Justification::centred, 1, 0.8f);
}

void LookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    auto r = b.getLocalBounds().toFloat();
    const bool on = b.getToggleState();
    auto box = r.removeFromLeft (r.getHeight()).reduced (r.getHeight() * 0.2f);
    g.setColour (on ? accent : (over ? panelHi.brighter (0.15f) : panelHi.brighter (0.06f)));
    g.fillRoundedRectangle (box, 4);
    if (on)
    {
        juce::Path tick;
        tick.startNewSubPath (box.getX() + box.getWidth() * 0.24f, box.getCentreY());
        tick.lineTo (box.getX() + box.getWidth() * 0.43f, box.getBottom() - box.getHeight() * 0.27f);
        tick.lineTo (box.getRight() - box.getWidth() * 0.22f, box.getY() + box.getHeight() * 0.27f);
        g.setColour (juce::Colours::white); g.strokePath (tick, juce::PathStrokeType (2.0f));
    }
    else { g.setColour (line.brighter (0.2f)); g.drawRoundedRectangle (box, 4, 1); }
    g.setColour (on ? textCol : dimText);
    g.setFont (font (13.0f, true));
    g.drawFittedText (b.getButtonText(), r.toNearestInt().withTrimmedLeft (4), juce::Justification::centredLeft, 1, 0.8f);
}

void LookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (box.findColour (juce::ComboBox::backgroundColourId)); g.fillRoundedRectangle (r, 7);
    g.setColour (line); g.drawRoundedRectangle (r, 7, 1);
    juce::Path arrow;
    const float ax = (float) w - 15, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3);
    g.setColour (box.findColour (juce::ComboBox::arrowColourId)); g.fillPath (arrow);
}

void LookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (6, 1, box.getWidth() - 26, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

// ================================================================== chord card
void ChordCard::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const bool over = isMouseOver();
    auto fill = panelHi;
    if (over) fill = fill.brighter (0.08f);
    if (down) fill = colour.withAlpha (0.35f).overlaidWith (fill.withAlpha (0.0f));
    g.setColour (fill); g.fillRoundedRectangle (r, 8);
    g.setColour (dimmed ? line : colour.withAlpha (over ? 0.95f : 0.55f));
    g.drawRoundedRectangle (r, 8, over ? 1.6f : 1.0f);
    g.setColour (colour.withAlpha (dimmed ? 0.25f : 0.9f));
    g.fillRoundedRectangle (r.removeFromTop (3.0f).reduced (8, 0), 1.5f);

    auto a = getLocalBounds().reduced (6, 3);
    const bool hasReason = reason.isNotEmpty();
    const float nameSize = juce::jlimit (12.0f, hasReason ? 19.0f : 22.0f, (float) getHeight() * (hasReason ? 0.26f : 0.3f));
    if (! hasReason) // centre name + numeral vertically
    {
        const int block = (int) (nameSize * 1.35f) + 2 + 15;
        a = a.withSizeKeepingCentre (a.getWidth(), std::min (a.getHeight(), block)).translated (0, 1);
    }
    g.setColour (dimmed ? dimText : textCol);
    g.setFont (font (nameSize, true));
    auto nameRow = a.removeFromTop ((int) (nameSize * 1.35f) + 2);
    g.drawFittedText (name, nameRow, juce::Justification::centredBottom, 1, 0.7f);
    g.setColour (dimmed ? dimText.withAlpha (0.6f) : colour.brighter (0.25f));
    g.setFont (font (11.5f, true));
    g.drawFittedText (sub, a.removeFromTop (15), juce::Justification::centred, 1, 0.7f);
    if (hasReason)
    {
        g.setColour (kind >= 0 ? kindCol[kind].withAlpha (0.95f) : dimText);
        g.setFont (font (10.5f));
        g.drawFittedText (reason, a, juce::Justification::centredTop, 2, 0.8f);
    }
}

void ChordCard::mouseDown (const juce::MouseEvent& e)
{
    down = true; repaint();
    if (onAudition) onAudition (chord, true);
    juce::ignoreUnused (e);
}

void ChordCard::mouseUp (const juce::MouseEvent& e)
{
    down = false; repaint();
    if (onAudition) onAudition (chord, false);
    if (getLocalBounds().contains (e.getPosition()) && onPick) onPick (chord, e.mods.isPopupMenu());
}

// ================================================================== play button
void PlayButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour ((playing ? accent : panelHi).brighter (over ? 0.1f : 0.0f).darker (down ? 0.15f : 0.0f));
    g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
    if (! playing) { g.setColour (accent); g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.5f); }
    auto icon = r.removeFromLeft (r.getHeight()).reduced (r.getHeight() * 0.3f).translated (6, 0);
    g.setColour (juce::Colours::white);
    if (playing) g.fillRoundedRectangle (icon.reduced (1.5f), 2);
    else
    {
        juce::Path p; p.addTriangle (icon.getX() + 1, icon.getY(), icon.getX() + 1, icon.getBottom(), icon.getRight() + 1, icon.getCentreY());
        g.fillPath (p);
    }
    g.setFont (font (14.0f, true));
    g.drawText (playing ? "STOP" : "PLAY", r.withTrimmedLeft (4), juce::Justification::centred);
}

// ================================================================== strip
juce::Rectangle<float> Strip::slotRect (int i) const
{
    const float gap = 8, w = ((float) getWidth() - gap * 7) / 8.0f;
    return { (float) i * (w + gap), 0, w, (float) getHeight() };
}

int Strip::slotAt (juce::Point<float> p) const
{
    for (int i = 0; i < 8; ++i) if (slotRect (i).contains (p)) return i;
    return -1;
}

void Strip::timerCallback()
{
    int playing = -1;
    const double ph = proc.playheadBeat();
    if (ph >= 0)
    {
        double t = 0;
        const auto& s = proc.model().slots;
        for (int i = 0; i < (int) s.size(); ++i) { if (ph < t + s[(size_t) i].beats) { playing = i; break; } t += s[(size_t) i].beats; }
    }
    if (playing != lastPlaying) { lastPlaying = playing; repaint(); }
}

void Strip::paint (juce::Graphics& g)
{
    const auto& m = proc.model();
    const int n = (int) m.slots.size();
    const juce::Colour mc = m.mood >= 0 ? juce::Colour (gc::moods()[(size_t) m.mood].colour) : accent;
    for (int i = 0; i < 8; ++i)
    {
        auto r = slotRect (i).reduced (1.0f);
        if (i >= n)
        {
            juce::Path p; p.addRoundedRectangle (r, 10);
            juce::Path dashed; const float dl[] = { 5, 4 };
            juce::PathStrokeType (1.0f).createDashedStroke (dashed, p, dl, 2);
            g.setColour (line.brighter (0.15f)); g.fillPath (dashed);
            if (i == n)
            {
                g.setColour (dimText); g.setFont (font (12.0f, true));
                g.drawFittedText (n == 0 ? "Click any chord\nto start" : "+ add next\nchord", r.toNearestInt().reduced (6), juce::Justification::centred, 2);
            }
            continue;
        }
        const auto& s = m.slots[(size_t) i];
        const bool sel = i == m.selected, play = i == lastPlaying, drop = i == dragTo && pressed >= 0 && dragTo != pressed;
        g.setColour (play ? mc.withAlpha (0.35f) : panelHi);
        g.fillRoundedRectangle (r, 10);
        g.setColour (drop ? accent2 : (sel ? mc : line));
        g.drawRoundedRectangle (r, 10, sel || drop ? 2.0f : 1.0f);

        auto a = r.toNearestInt().reduced (6, 4);
        auto top = a.removeFromTop (16);
        g.setColour (dimText); g.setFont (font (10.5f, true));
        g.drawText (String (i + 1), top, juce::Justification::left);
        // remove "x"
        auto xr = top.removeFromRight (16).toFloat().reduced (3.5f);
        g.setColour (dimText.withAlpha (0.8f));
        g.drawLine (xr.getX(), xr.getY(), xr.getRight(), xr.getBottom(), 1.5f);
        g.drawLine (xr.getX(), xr.getBottom(), xr.getRight(), xr.getY(), 1.5f);

        auto foot = a.removeFromBottom (18);
        g.setColour (textCol);
        g.setFont (font (juce::jlimit (14.0f, 22.0f, (float) getHeight() * 0.24f), true));
        g.drawFittedText (gc::chordName (s.c, m.opt.keyRoot, m.opt.scale), a.removeFromTop (a.getHeight() * 6 / 10), juce::Justification::centredBottom, 1, 0.6f);
        g.setColour (mc.brighter (0.3f)); g.setFont (font (12.0f, true));
        g.drawFittedText (gc::roman (s.c, m.opt.scale), a, juce::Justification::centredTop, 1, 0.7f);
        g.setColour (panel.brighter (0.05f)); g.fillRoundedRectangle (foot.toFloat(), 5);
        g.setColour (dimText); g.setFont (font (11.0f, true));
        g.drawText (String (s.beats) + (s.beats == 1 ? " beat" : " beats"), foot.withTrimmedRight (12), juce::Justification::centred);
        juce::Path arrow; const float ax = (float) foot.getRight() - 10, ay = (float) foot.getCentreY();
        arrow.addTriangle (ax - 3.5f, ay - 2, ax + 3.5f, ay - 2, ax, ay + 2.5f);
        g.setColour (accent); g.fillPath (arrow);
    }
}

void Strip::mouseDown (const juce::MouseEvent& e)
{
    const int i = slotAt (e.position);
    pressed = -1; dragTo = -1;
    const auto& m = proc.model();
    if (i < 0 || i >= (int) m.slots.size()) return;
    auto r = slotRect (i).reduced (1.0f).toNearestInt().reduced (6, 4);
    auto xr = r.removeFromTop (16).removeFromRight (18);
    if (xr.contains (e.getPosition())) { proc.removeSlot (i); return; }
    auto foot = r.removeFromBottom (18);
    if (foot.contains (e.getPosition()))
    {
        juce::PopupMenu menu;
        const int opts[] = { 1, 2, 3, 4, 6, 8, 16 };
        for (int b : opts) menu.addItem (b, String (b) + (b == 1 ? " beat" : " beats") + (b == 4 ? "  (1 bar)" : (b == 8 ? "  (2 bars)" : (b == 16 ? "  (4 bars)" : ""))), true, m.slots[(size_t) i].beats == b);
        menu.addSeparator();
        menu.addItem (100, "Set ALL chords to this length");
        auto* self = this;
        auto& pr = proc;
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (foot)),
                            [self, &pr, i] (int choice)
                            {
                                juce::ignoreUnused (self);
                                if (choice <= 0) return;
                                pr.update ([&] (GhostChordsProcessor::Model& x)
                                {
                                    if (i >= (int) x.slots.size()) return;
                                    if (choice == 100) { for (auto& s : x.slots) s.beats = x.slots[(size_t) i].beats; }
                                    else x.slots[(size_t) i].beats = choice;
                                });
                            });
        return;
    }
    pressed = i;
    proc.update ([i] (GhostChordsProcessor::Model& x) { x.selected = i; }, false);
    proc.auditionChord (m.slots[(size_t) i].c, true);
}

void Strip::mouseDrag (const juce::MouseEvent& e)
{
    if (pressed < 0) return;
    const int i = juce::jlimit (0, (int) proc.model().slots.size() - 1, slotAt (e.position) >= 0 ? slotAt (e.position) : pressed);
    if (i != dragTo) { dragTo = i; repaint(); }
}

void Strip::mouseUp (const juce::MouseEvent&)
{
    proc.auditionChord ({}, false);
    if (pressed >= 0 && dragTo >= 0 && dragTo != pressed)
    {
        const int from = pressed, to = dragTo;
        proc.update ([from, to] (GhostChordsProcessor::Model& x)
        {
            auto s = x.slots[(size_t) from];
            x.slots.erase (x.slots.begin() + from);
            x.slots.insert (x.slots.begin() + to, s);
            x.selected = to;
        });
    }
    pressed = -1; dragTo = -1;
    repaint();
}

// ================================================================== roll
void Roll::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (panel); g.fillRoundedRectangle (b, 10);
    g.setColour (line); g.drawRoundedRectangle (b.reduced (0.5f), 10, 1);
    const auto& m = proc.model();
    const auto notes = proc.notes();
    const double total = gc::totalBeats (m.slots);
    auto plot = b.reduced (10, 8);
    if (notes.empty() || total <= 0)
    {
        g.setColour (dimText); g.setFont (font (13.0f));
        g.drawText ("Your progression shows up here", plot, juce::Justification::centred);
        return;
    }
    int lo = 127, hi = 0;
    for (auto& n : notes) { lo = std::min (lo, n.pitch); hi = std::max (hi, n.pitch); }
    lo -= 2; hi += 2;
    const float rowH = plot.getHeight() / (float) (hi - lo + 1);
    auto xOf = [&] (double beat) { return plot.getX() + (float) (beat / total) * plot.getWidth(); };
    // beat / bar grid + chord boundaries
    for (int beat = 0; beat <= (int) total; ++beat)
    {
        g.setColour (beat % 4 == 0 ? line.brighter (0.15f) : line.withAlpha (0.5f));
        g.drawVerticalLine ((int) xOf (beat), plot.getY(), plot.getBottom());
    }
    double t = 0;
    for (auto& s : m.slots)
    {
        g.setColour (dimText.withAlpha (0.7f)); g.setFont (font (10.0f, true));
        g.drawText (gc::chordName (s.c, m.opt.keyRoot, m.opt.scale), juce::Rectangle<float> (xOf (t) + 3, plot.getY() - 6, 80, 12), juce::Justification::left);
        t += s.beats;
    }
    const juce::Colour cols[3] = { accent, accent2, warm };
    for (auto& n : notes)
    {
        const float x = xOf (n.start), w = std::max (2.0f, xOf (n.start + n.len) - x - 1);
        const float y = plot.getBottom() - (float) (n.pitch - lo + 1) * rowH;
        g.setColour (cols[n.part].withAlpha (0.45f + 0.5f * (float) n.vel / 127.0f));
        g.fillRoundedRectangle (x, y, w, std::max (2.0f, rowH - 1), 2);
    }
    const double ph = proc.playheadBeat();
    if (ph >= 0)
    {
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.fillRect (xOf (ph), plot.getY(), 2.0f, plot.getHeight());
    }
}

// ================================================================== drag chip
bool DragChip::enabled() const
{
    const auto& o = proc.model().opt;
    if (proc.model().slots.empty()) return false;
    if (mask == 2) return o.bassOn;
    if (mask == 4) return o.melodyOn;
    return true;
}

void DragChip::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    const bool on = enabled(), over = isMouseOver();
    g.setColour (on ? colour.withAlpha (over ? 0.32f : 0.2f) : panelHi);
    g.fillRoundedRectangle (r, 9);
    g.setColour (on ? colour.withAlpha (0.9f) : line);
    g.drawRoundedRectangle (r, 9, on ? 1.5f : 1.0f);
    // grip dots
    auto grip = r.removeFromLeft (22).reduced (6, r.getHeight() * 0.28f);
    g.setColour (on ? colour : dimText.withAlpha (0.5f));
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 2; ++col)
            g.fillEllipse (grip.getX() + (float) col * 5.0f, grip.getY() + (float) row * grip.getHeight() / 2.0f - 1.5f, 3, 3);
    g.setColour (on ? textCol : dimText);
    g.setFont (font (13.5f, true));
    g.drawFittedText (label, r.toNearestInt().withTrimmedRight (6), juce::Justification::centred, 1, 0.7f);
}

void DragChip::mouseDown (const juce::MouseEvent&) { dragging = false; }

void DragChip::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 5) return;
    if (! enabled()) { if (onHint) onHint ("Turn on the " + String (mask == 2 ? "BASS LINE" : "TOP LINE") + " add-on first."); return; }
    dragging = true;
    const auto f = proc.makeMidiFile (mask, label.substring (0, 1) + label.substring (1).toLowerCase());
    if (onHint) onHint ("Drop it on FL's piano roll (or the playlist): " + f.getFileName());
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
}

void DragChip::mouseUp (const juce::MouseEvent&)
{
    if (! dragging && onHint)
        onHint (enabled() ? "Click and DRAG this onto FL's piano roll (or the playlist) to drop the MIDI in."
                          : "Turn on the " + String (mask == 2 ? "BASS LINE" : "TOP LINE") + " add-on first.");
    dragging = false;
}

// ================================================================== editor
GhostChordsEditor::GhostChordsEditor (GhostChordsProcessor& p)
    : AudioProcessorEditor (&p), proc (p), strip (p), roll (p)
{
    setLookAndFeel (&lnf);
    juce::LookAndFeel::setDefaultLookAndFeel (&lnf);

    // ---- header
    for (int i = 0; i < 12; ++i) keyBox.addItem (gc::keyName (i), i + 1);
    for (int i = 0; i < (int) gc::scales().size(); ++i) scaleBox.addItem (gc::scales()[(size_t) i].name, i + 1);
    soundBox.addItemList (gc::soundNames(), 1);
    keyBox.onChange = [this] { proc.setKey (keyBox.getSelectedId() - 1, proc.model().opt.scale); };
    scaleBox.onChange = [this] { proc.setKey (proc.model().opt.keyRoot, scaleBox.getSelectedId() - 1); };
    soundBox.onChange = [this] { const int s = soundBox.getSelectedId() - 1; proc.update ([s] (auto& x) { x.sound = s; }, false); };
    keyBox.setTooltip ("Key - every chord moves with it");
    for (auto* c : { &keyBox, &scaleBox, &soundBox }) addAndMakeVisible (*c);
    play.onClick = [this] { proc.setPlaying (! proc.isPlaying()); play.playing = proc.isPlaying(); play.repaint(); };
    addAndMakeVisible (play);
    follow.onClick = [this] { const bool f = follow.getToggleState(); proc.update ([f] (auto& x) { x.followHost = f; }, false); };
    follow.setTooltip ("When FL's transport plays, the progression plays along in sync (loops)");
    addAndMakeVisible (follow);
    linkBtn.setTooltip ("Shares your key, scale and chord changes with GhostTune (Follow GhostChords) and GhostDrums (808 follows chords)");
    linkBtn.onClick = [this] { const bool v = linkBtn.getToggleState(); proc.update ([v] (auto& x) { x.sendLink = v; }, false); };
    addAndMakeVisible (linkBtn);
    bpm.setSliderStyle (juce::Slider::IncDecButtons);
    bpm.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 52, 26);
    bpm.setRange (40, 240, 1);
    bpm.onValueChange = [this] { const double v = bpm.getValue(); proc.update ([v] (auto& x) { x.standaloneBpm = v; }, false); };
    if (proc.isStandalone()) addAndMakeVisible (bpm);
    follow.setVisible (! proc.isStandalone());

    // ---- moods
    for (int i = 0; i <= (int) gc::moods().size(); ++i)
    {
        const bool all = i == (int) gc::moods().size();
        auto* b = moodButtons.add (new juce::TextButton (all ? "ALL CHORDS" : String (gc::moods()[(size_t) i].name).toUpperCase()));
        b->setColour (juce::TextButton::buttonOnColourId, all ? accent : juce::Colour (gc::moods()[(size_t) i].colour).darker (0.35f));
        b->onClick = [this, i, all] { if (all) proc.update ([] (auto& x) { x.mood = -1; }, false); else { lastMood = i; proc.setMood (i, true); } };
        addAndMakeVisible (b);
    }

    // ---- palette / builder
    for (int i = 0; i < 12; ++i)
    {
        auto* b = rootButtons.add (new juce::TextButton());
        b->onClick = [this, i] { proc.update ([i] (auto& x) { x.allRoot = i; }, false); };
        addChildComponent (b);
    }
    progBox.setTextWhenNothingSelected ("Load a signature progression...");
    progBox.onChange = [this]
    {
        const int id = progBox.getSelectedId();
        const int md = proc.model().mood >= 0 ? proc.model().mood : lastMood;
        if (id <= 0) return;
        const auto& pr = gc::moods()[(size_t) md].progs[(size_t) id - 1];
        proc.loadProgression (gc::slotsFromProgression (pr));
        hint ("Loaded \"" + String (pr.name) + "\". Click a slot to change it, or pick from GOES WELL AFTER.");
    };
    addAndMakeVisible (progBox);
    generate.setColour (juce::TextButton::buttonColourId, accent.darker (0.35f));
    generate.onClick = [this]
    {
        const int md = proc.model().mood >= 0 ? proc.model().mood : lastMood;
        juce::Random r (juce::Time::currentTimeMillis());
        const int count = proc.model().slots.size() > 4 ? 8 : 4;
        auto s = gc::randomProgression (md, proc.model().opt.scale, r, count);
        proc.update ([&] (auto& x) { x.slots = s; x.selected = (int) s.size() - 1; x.opt.melSeed = (juce::uint32) r.nextInt (1 << 30); });
        progBox.setSelectedId (0, juce::dontSendNotification);
        hint ("New " + String (gc::moods()[(size_t) md].name) + " progression. Hit GENERATE again for another.");
    };
    addAndMakeVisible (generate);

    // ---- progression controls
    clear.onClick = [this] { proc.update ([] (auto& x) { x.slots.clear(); x.selected = -1; }); };
    addAndMakeVisible (clear);
    rhythm.box.addItemList (gc::rhythmNames(), 1);
    voicing.box.addItemList (gc::voicingNames(), 1);
    octave.box.addItemList ({ "Low", "Mid", "High" }, 1);
    rhythm.box.onChange  = [this] { const int v = rhythm.box.getSelectedId() - 1;  if (v >= 0) proc.update ([v] (auto& x) { x.opt.rhythm = v; }); };
    voicing.box.onChange = [this] { const int v = voicing.box.getSelectedId() - 1; if (v >= 0) proc.update ([v] (auto& x) { x.opt.voicing = v; }); };
    octave.box.onChange  = [this] { const int v = octave.box.getSelectedId() - 2;  if (v >= -1) proc.update ([v] (auto& x) { x.opt.octave = v; }); };
    for (auto* c : { &rhythm, &voicing, &octave }) addAndMakeVisible (*c);
    humanize.onClick  = [this] { const bool v = humanize.getToggleState(); proc.update ([v] (auto& x) { x.opt.humanize = v; }); };
    chordBass.onClick = [this] { const bool v = chordBass.getToggleState(); proc.update ([v] (auto& x) { x.opt.chordBassNote = v; }); };
    addAndMakeVisible (humanize); addAndMakeVisible (chordBass);
    addAndMakeVisible (strip);
    addAndMakeVisible (roll);
    hearC.onClick = [this] { const bool v = ! hearC.getToggleState(); proc.update ([v] (auto& x) { x.muteChords = v; }, false); };
    hearB.onClick = [this] { const bool v = ! hearB.getToggleState(); proc.update ([v] (auto& x) { x.muteBass = v; }, false); };
    hearM.onClick = [this] { const bool v = ! hearM.getToggleState(); proc.update ([v] (auto& x) { x.muteMelody = v; }, false); };
    for (auto* t : { &hearC, &hearB, &hearM }) { t->setTooltip ("Hear this part in the preview"); addAndMakeVisible (*t); }

    // ---- add-ons
    melStyle.box.addItemList (gc::melStyleNames(), 1);
    melDensity.box.addItemList (gc::densityNames(), 1);
    melOct.box.addItemList ({ "Low", "Mid", "High" }, 1);
    bassStyle.box.addItemList (gc::bassNames(), 1);
    bassOct.box.addItemList ({ "Low (808)", "Mid", "High" }, 1);
    melOn.onClick  = [this] { const bool v = melOn.getToggleState();  proc.update ([v] (auto& x) { x.opt.melodyOn = v; }); };
    bassOn.onClick = [this] { const bool v = bassOn.getToggleState(); proc.update ([v] (auto& x) { x.opt.bassOn = v; }); };
    melStyle.box.onChange   = [this] { const int v = melStyle.box.getSelectedId() - 1;   if (v >= 0) proc.update ([v] (auto& x) { x.opt.melStyle = v; x.opt.melodyOn = true; }); };
    melDensity.box.onChange = [this] { const int v = melDensity.box.getSelectedId() - 1; if (v >= 0) proc.update ([v] (auto& x) { x.opt.melDensity = v; x.opt.melodyOn = true; }); };
    melOct.box.onChange     = [this] { const int v = melOct.box.getSelectedId() - 2;     if (v >= -1) proc.update ([v] (auto& x) { x.opt.melOctave = v; }); };
    bassStyle.box.onChange  = [this] { const int v = bassStyle.box.getSelectedId() - 1;  if (v >= 0) proc.update ([v] (auto& x) { x.opt.bassStyle = v; x.opt.bassOn = true; }); };
    bassOct.box.onChange    = [this] { const int v = bassOct.box.getSelectedId() - 2;    if (v >= -1) proc.update ([v] (auto& x) { x.opt.bassOctave = v; }); };
    newMelody.onClick = [this] { proc.update ([] (auto& x) { x.opt.melSeed += 1; x.opt.melodyOn = true; }); hint ("New top line. Keep clicking until one sticks."); };
    for (juce::Component* c : { (juce::Component*) &melOn, (juce::Component*) &bassOn, (juce::Component*) &melStyle, (juce::Component*) &melDensity,
                                (juce::Component*) &melOct, (juce::Component*) &bassStyle, (juce::Component*) &bassOct, (juce::Component*) &newMelody })
        addAndMakeVisible (c);

    dragChords = std::make_unique<DragChip> (proc, 1, "CHORDS", accent);
    dragBass   = std::make_unique<DragChip> (proc, 2, "BASS", accent2);
    dragMel    = std::make_unique<DragChip> (proc, 4, "TOP LINE", warm);
    dragAll    = std::make_unique<DragChip> (proc, 7, "ALL", juce::Colour (0xff7ee0a1));
    for (auto* d : { dragChords.get(), dragBass.get(), dragMel.get(), dragAll.get() })
    {
        d->onHint = [this] (const String& s) { hint (s); };
        addAndMakeVisible (d);
    }
    saveMidi.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Pick a folder for the .mid files", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& fc)
        {
            const auto dir = fc.getResult();
            if (! dir.isDirectory()) return;
            const auto& o = proc.model().opt;
            const std::pair<int, String> parts[] = { { 1, "Chords" }, { 2, "Bass" }, { 4, "Top line" }, { 7, "All" } };
            int written = 0;
            for (auto& pt : parts)
            {
                if ((pt.first == 2 && ! o.bassOn) || (pt.first == 4 && ! o.melodyOn)) continue;
                const auto f = dir.getChildFile (juce::File::createLegalFileName (proc.fileBaseName() + " - " + pt.second + ".mid"));
                if (gc::writeMidi (f, proc.notes(), pt.first, proc.currentBpm(), proc.fileBaseName() + " " + pt.second)) ++written;
            }
            hint ("Saved " + String (written) + " .mid file" + (written == 1 ? "" : "s") + " to " + dir.getFullPathName());
        });
    };
    addAndMakeVisible (saveMidi);

    hintText = "Press a chord to hear it, release to add it. Right-click replaces the selected slot.";
    proc.addChangeListener (this);
    lastMood = std::max (0, proc.model().mood);
    setResizable (true, true);
    setResizeLimits (1100, 780, 1800, 1200);
    setSize (1240, 860);
    refreshAll();
    startTimerHz (10);
}

GhostChordsEditor::~GhostChordsEditor()
{
    proc.removeChangeListener (this);
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void GhostChordsEditor::timerCallback()
{
    if (play.playing != proc.isPlaying()) { play.playing = proc.isPlaying(); play.repaint(); }
    repaint (bpmArea);
}

juce::Colour GhostChordsEditor::moodColour() const
{
    const int md = proc.model().mood;
    return md >= 0 ? juce::Colour (gc::moods()[(size_t) md].colour) : accent;
}

void GhostChordsEditor::refreshAll()
{
    const auto& m = proc.model();
    const auto& o = m.opt;
    keyBox.setSelectedId (o.keyRoot + 1, juce::dontSendNotification);
    scaleBox.setSelectedId (o.scale + 1, juce::dontSendNotification);
    soundBox.setSelectedId (m.sound + 1, juce::dontSendNotification);
    follow.setToggleState (m.followHost, juce::dontSendNotification);
    linkBtn.setToggleState (m.sendLink, juce::dontSendNotification);
    bpm.setValue (m.standaloneBpm, juce::dontSendNotification);
    for (int i = 0; i < moodButtons.size(); ++i)
        moodButtons[i]->setToggleState (i == (m.mood >= 0 ? m.mood : moodButtons.size() - 1), juce::dontSendNotification);
    rhythm.box.setSelectedId (o.rhythm + 1, juce::dontSendNotification);
    voicing.box.setSelectedId (o.voicing + 1, juce::dontSendNotification);
    octave.box.setSelectedId (o.octave + 2, juce::dontSendNotification);
    humanize.setToggleState (o.humanize, juce::dontSendNotification);
    chordBass.setToggleState (o.chordBassNote, juce::dontSendNotification);
    melOn.setToggleState (o.melodyOn, juce::dontSendNotification);
    bassOn.setToggleState (o.bassOn, juce::dontSendNotification);
    melStyle.box.setSelectedId (o.melStyle + 1, juce::dontSendNotification);
    melDensity.box.setSelectedId (o.melDensity + 1, juce::dontSendNotification);
    melOct.box.setSelectedId (o.melOctave + 2, juce::dontSendNotification);
    bassStyle.box.setSelectedId (o.bassStyle + 1, juce::dontSendNotification);
    bassOct.box.setSelectedId (o.bassOctave + 2, juce::dontSendNotification);
    hearC.setToggleState (! m.muteChords, juce::dontSendNotification);
    hearB.setToggleState (! m.muteBass, juce::dontSendNotification);
    hearM.setToggleState (! m.muteMelody, juce::dontSendNotification);
    for (auto* c : { &melStyle, &melDensity, &melOct }) c->box.setAlpha (o.melodyOn ? 1.0f : 0.5f);
    for (auto* c : { &bassStyle, &bassOct }) c->box.setAlpha (o.bassOn ? 1.0f : 0.5f);
    newMelody.setAlpha (o.melodyOn ? 1.0f : 0.5f);

    rebuildPalette();
    rebuildBuilder();
    strip.repaint(); roll.repaint();
    for (auto* d : { dragChords.get(), dragBass.get(), dragMel.get(), dragAll.get() }) d->repaint();
    repaint();
}

ChordCard* GhostChordsEditor::makeCard (const gc::Chord& c, juce::Colour col)
{
    const auto& o = proc.model().opt;
    auto* card = new ChordCard();
    card->chord = c;
    card->name = gc::chordName (c, o.keyRoot, o.scale);
    card->sub = gc::roman (c, o.scale);
    card->colour = col;
    card->onAudition = [this] (const gc::Chord& ch, bool on) { proc.auditionChord (ch, on); };
    card->onPick = [this] (const gc::Chord& ch, bool replace)
    {
        const bool canReplace = replace && proc.model().selected >= 0;
        proc.addChord (ch, canReplace);
        hint (canReplace ? "Replaced the selected chord." : "Added. Now pick what comes next on the right.");
    };
    addAndMakeVisible (card);
    return card;
}

void GhostChordsEditor::rebuildPalette()
{
    const auto& m = proc.model();
    const auto& o = m.opt;
    const String key = String (m.mood) + "/" + String (m.allRoot) + "/" + String (o.keyRoot) + "/" + String (o.scale);
    const bool all = m.mood < 0;
    for (int i = 0; i < 12; ++i)
    {
        auto* b = rootButtons[i];
        b->setVisible (all);
        b->setButtonText (gc::spell (o.keyRoot, o.scale, i));
        b->setToggleState (i == m.allRoot, juce::dontSendNotification);
        b->setColour (juce::TextButton::buttonColourId, gc::inScale (i, o.scale) ? panelHi.brighter (0.07f) : panel);
    }
    progBox.setVisible (true);
    if (key == paletteKeyCache) return;
    const bool moodChanged = paletteKeyCache.upToFirstOccurrenceOf ("/", false, false) != String (m.mood);
    paletteKeyCache = key;
    paletteCards.clear();

    const int md = all ? lastMood : m.mood;
    if (moodChanged || progBox.getNumItems() == 0)
    {
        progBox.clear (juce::dontSendNotification);
        int id = 1;
        for (auto& pr : gc::moods()[(size_t) md].progs)
        {
            String seq;
            for (auto& c : pr.chords) seq << (seq.isEmpty() ? "" : " - ") << gc::roman (gc::parseRoman (c), gc::moods()[(size_t) md].scale);
            progBox.addItem (String (pr.name) + "    " + seq, id++);
        }
    }

    if (all)
    {
        for (int q = 0; q < (int) gc::qualities().size(); ++q)
        {
            const gc::Chord c { m.allRoot, q };
            const bool fits = gc::outOfScale (c, o.scale) == 0;
            auto* card = makeCard (c, fits ? accent2 : accent);
            card->dimmed = ! fits;
            paletteCards.emplace_back (card);
        }
    }
    else
        for (auto& s : gc::moods()[(size_t) m.mood].palette)
            paletteCards.emplace_back (makeCard (gc::parseRoman (s), moodColour()));
    resized();
}

void GhostChordsEditor::rebuildBuilder()
{
    const auto& m = proc.model();
    const auto& o = m.opt;
    const bool has = m.selected >= 0 && m.selected < (int) m.slots.size();
    const gc::Chord cur = has ? m.slots[(size_t) m.selected].c : gc::Chord {};
    const String key = String ((int) has) + "/" + String (cur.root) + "/" + String (cur.q) + "/" + String (o.keyRoot) + "/" + String (o.scale) + "/" + String (m.mood);
    if (key == builderKeyCache) return;
    builderKeyCache = key;
    builderCards.clear();
    if (has)
        for (auto& s : gc::suggest (cur, o.scale, m.mood >= 0 ? m.mood : lastMood, 16))
        {
            auto* card = makeCard (s.c, kindCol[s.kind]);
            card->reason = s.reason;
            card->kind = s.kind;
            builderCards.emplace_back (card);
        }
    resized();
    repaint (builderHeader);
}

void GhostChordsEditor::layoutCards (std::vector<std::unique_ptr<ChordCard>>& cards, juce::Rectangle<int> area, int cols, int gap)
{
    if (cards.empty()) return;
    const int rows = ((int) cards.size() + cols - 1) / cols;
    const int w = (area.getWidth() - gap * (cols - 1)) / cols;
    const int h = (area.getHeight() - gap * (rows - 1)) / rows;
    for (int i = 0; i < (int) cards.size(); ++i)
        cards[(size_t) i]->setBounds (area.getX() + (i % cols) * (w + gap), area.getY() + (i / cols) * (h + gap), w, h);
}

void GhostChordsEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    const auto& m = proc.model();
    const auto& o = m.opt;

    // logo
    g.setFont (font (24.0f, true));
    g.setColour (textCol);
    auto la = logoArea;
    const float gw = juce::GlyphArrangement::getStringWidth (font (24.0f, true), "GHOST");
    g.drawText ("GHOST", la, juce::Justification::centredLeft);
    g.setColour (accent);
    g.drawText ("CHORDS", la.withTrimmedLeft ((int) gw + 2), juce::Justification::centredLeft);
    g.setColour (dimText); g.setFont (font (10.5f, true));
    g.drawText ("by ptwn.ghst.", la.translated (0, 19), juce::Justification::centredLeft);

    g.setColour (dimText); g.setFont (font (10.5f, true));
    g.drawText ("KEY", keyBox.getBounds().translated (0, -15).withHeight (14), juce::Justification::left);
    g.drawText ("SCALE", scaleBox.getBounds().translated (0, -15).withHeight (14), juce::Justification::left);
    g.drawText ("PREVIEW SOUND", soundBox.getBounds().translated (0, -15).withHeight (14), juce::Justification::left);
    g.setColour (textCol); g.setFont (font (13.0f, true));
    if (proc.isStandalone()) { g.setColour (dimText); g.setFont (font (10.5f, true)); g.drawText ("BPM", bpm.getBounds().translated (0, -15).withHeight (14), juce::Justification::left); }
    else g.drawText (String (proc.currentBpm(), 0) + " BPM  (from FL)", bpmArea, juce::Justification::centredLeft);

    auto panelBox = [&] (juce::Rectangle<int> r)
    {
        g.setColour (panel); g.fillRoundedRectangle (r.toFloat(), 12);
        g.setColour (line); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 12, 1);
    };
    panelBox (paletteArea); panelBox (builderArea); panelBox (progArea); panelBox (addonArea); panelBox (dragArea);

    // palette header
    {
        auto h = paletteHeader;
        if (m.mood >= 0)
        {
            const auto& md = gc::moods()[(size_t) m.mood];
            g.setColour (moodColour()); g.setFont (font (17.0f, true));
            const String t = String (md.name).toUpperCase() + " CHORDS";
            g.drawText (t, h, juce::Justification::centredLeft);
            const int tw = (int) juce::GlyphArrangement::getStringWidth (font (17.0f, true), t) + 12;
            g.setColour (dimText); g.setFont (font (12.5f));
            g.drawFittedText (String (md.blurb) + "   |   " + gc::keyName (o.keyRoot) + " " + gc::scales()[(size_t) o.scale].name, h.withTrimmedLeft (tw), juce::Justification::centredLeft, 1, 0.8f);
        }
        else
        {
            g.setColour (accent); g.setFont (font (17.0f, true));
            g.drawText ("ALL CHORDS", h, juce::Justification::centredLeft);
            g.setColour (dimText); g.setFont (font (12.5f));
            g.drawFittedText ("Pick a root, then any chord type. Bright = fits " + gc::keyName (o.keyRoot) + " " + gc::scales()[(size_t) o.scale].name + ", dim = outside the key (still usable!)",
                              h.withTrimmedLeft (120), juce::Justification::centredLeft, 1, 0.8f);
        }
    }
    // builder header
    {
        auto h = builderHeader;
        const bool has = m.selected >= 0 && m.selected < (int) m.slots.size();
        g.setColour (textCol); g.setFont (font (17.0f, true));
        String t = "GOES WELL AFTER";
        g.drawText (t, h, juce::Justification::centredLeft);
        if (has)
        {
            const int tw = (int) juce::GlyphArrangement::getStringWidth (font (17.0f, true), t) + 10;
            g.setColour (moodColour());
            g.drawText (gc::chordName (m.slots[(size_t) m.selected].c, o.keyRoot, o.scale), h.withTrimmedLeft (tw), juce::Justification::centredLeft);
        }
        // legend
        auto lg = h.removeFromRight (210);
        const char* names[3] = { "SAFE", "COLOR", "SURPRISE" };
        for (int k = 0; k < 3; ++k)
        {
            auto cell = lg.removeFromLeft (70);
            g.setColour (kindCol[k]); g.fillEllipse ((float) cell.getX(), (float) cell.getCentreY() - 4, 8, 8);
            g.setColour (dimText); g.setFont (font (10.5f, true));
            g.drawText (names[k], cell.withTrimmedLeft (12), juce::Justification::centredLeft);
        }
        if (! has)
        {
            g.setColour (dimText); g.setFont (font (15.0f));
            g.drawFittedText ("Pick a chord on the left (or click a slot below)\nand the chords that sound good next show up here.", builderGrid, juce::Justification::centred, 3);
        }
    }
    // progression header
    {
        g.setColour (textCol); g.setFont (font (17.0f, true));
        g.drawText ("PROGRESSION", progArea.reduced (14, 0).withHeight (40).withY (progArea.getY() + 6), juce::Justification::centredLeft);
        g.setColour (dimText); g.setFont (font (11.0f));
        g.drawText ("drag slots to reorder  |  click beats to change length", progArea.reduced (14, 0).withHeight (14).withY (progArea.getY() + 36), juce::Justification::left);
        g.setColour (dimText); g.setFont (font (10.5f, true));
        g.drawText ("PREVIEW:", hearC.getBounds().translated (-62, 0).withWidth (60), juce::Justification::centredRight);
    }
    // add-ons
    {
        g.setColour (textCol); g.setFont (font (15.0f, true));
        g.drawText ("ADD-ONS", addonArea.reduced (14, 6).removeFromTop (18), juce::Justification::left);
        g.setColour (textCol); g.setFont (font (15.0f, true));
        g.drawText ("DRAG INTO FL", dragArea.reduced (14, 6).removeFromTop (18), juce::Justification::left);
        g.setColour (accent2.withAlpha (0.9f)); g.setFont (font (12.0f));
        g.drawFittedText (hintText, hintArea, juce::Justification::centredLeft, 2, 0.85f);
    }
}

void GhostChordsEditor::resized()
{
    auto r = getLocalBounds().reduced (14, 10);
    const int W = r.getWidth();

    // header
    auto h = r.removeFromTop (54);
    logoArea = h.removeFromLeft (200).withTrimmedBottom (12);
    h.removeFromTop (16);
    keyBox.setBounds (h.removeFromLeft (80).withHeight (32)); h.removeFromLeft (10);
    scaleBox.setBounds (h.removeFromLeft (150).withHeight (32)); h.removeFromLeft (16);
    play.setBounds (h.removeFromLeft (120).withHeight (34).translated (0, -1)); h.removeFromLeft (16);
    follow.setBounds (h.removeFromLeft (130).withHeight (32));
    if (proc.isStandalone()) { bpm.setBounds (h.removeFromLeft (110).withHeight (30)); bpmArea = {}; }
    else bpmArea = h.removeFromLeft (150).withHeight (32);
    soundBox.setBounds (h.removeFromRight (130).withHeight (32));
    h.removeFromRight (14);
    linkBtn.setBounds (h.removeFromRight (190).withHeight (32));

    r.removeFromTop (8);
    // moods: 2 rows of 7
    auto moodsArea = r.removeFromTop (64);
    {
        const int per = 7, gap = 6;
        const int bw = (W - gap * (per - 1)) / per;
        for (int i = 0; i < moodButtons.size(); ++i)
            moodButtons[i]->setBounds (moodsArea.getX() + (i % per) * (bw + gap), moodsArea.getY() + (i / per) * 33, bw, 29);
    }
    r.removeFromTop (8);

    // bottom rows first (fixed heights), the chord panels get the rest
    auto bottom = r.removeFromBottom (124);
    r.removeFromBottom (8);
    auto progA = r.removeFromBottom (292);
    r.removeFromBottom (8);
    auto mid = r;

    // palette + builder
    paletteArea = mid.removeFromLeft ((int) (W * 0.56f));
    mid.removeFromLeft (10);
    builderArea = mid;
    {
        auto a = paletteArea.reduced (12, 8);
        paletteHeader = a.removeFromTop (26);
        auto foot = a.removeFromBottom (32);
        a.removeFromBottom (8);
        generate.setBounds (foot.removeFromRight (130));
        foot.removeFromRight (8);
        progBox.setBounds (foot);
        if (proc.model().mood < 0)
        {
            auto rootsRow = a.removeFromTop (28);
            a.removeFromTop (6);
            const int rw = (rootsRow.getWidth() - 11 * 4) / 12;
            for (int i = 0; i < 12; ++i) rootButtons[i]->setBounds (rootsRow.getX() + i * (rw + 4), rootsRow.getY(), rw, 28);
            paletteGrid = a;
            layoutCards (paletteCards, a, 7, 6);
        }
        else
        {
            paletteGrid = a;
            layoutCards (paletteCards, a, 7, 8);
        }
    }
    {
        auto a = builderArea.reduced (12, 8);
        builderHeader = a.removeFromTop (26);
        a.removeFromTop (4);
        builderGrid = a;
        layoutCards (builderCards, a, 4, 6);
    }

    // progression panel
    progArea = progA;
    {
        auto a = progA.reduced (14, 8);
        auto ctl = a.removeFromTop (44);
        ctl.removeFromLeft (300);
        clear.setBounds (ctl.removeFromRight (80).withTrimmedTop (14));
        ctl.removeFromRight (12);
        chordBass.setBounds (ctl.removeFromRight (170).withTrimmedTop (14));
        humanize.setBounds (ctl.removeFromRight (104).withTrimmedTop (14));
        ctl.removeFromRight (8);
        octave.setBounds (ctl.removeFromRight (104)); ctl.removeFromRight (8);
        voicing.setBounds (ctl.removeFromRight (150)); ctl.removeFromRight (8);
        rhythm.setBounds (ctl.removeFromRight (150));
        a.removeFromTop (8);
        strip.setBounds (a.removeFromTop (96));
        a.removeFromTop (8);
        auto hear = a.removeFromTop (22);
        hearM.setBounds (hear.removeFromRight (96));
        hearB.setBounds (hear.removeFromRight (72));
        hearC.setBounds (hear.removeFromRight (86));
        a.removeFromTop (4);
        rollArea = a;
        roll.setBounds (a);
    }

    // add-ons + drag
    addonArea = bottom.removeFromLeft ((int) (W * 0.56f));
    bottom.removeFromLeft (10);
    dragArea = bottom;
    {
        auto a = addonArea.reduced (14, 6);
        a.removeFromTop (20);
        auto row1 = a.removeFromTop (40);
        a.removeFromTop (6);
        auto row2 = a.removeFromTop (40);
        melOn.setBounds (row1.removeFromLeft (112).withTrimmedTop (14)); row1.removeFromLeft (6);
        melStyle.setBounds (row1.removeFromLeft (150)); row1.removeFromLeft (8);
        melDensity.setBounds (row1.removeFromLeft (100)); row1.removeFromLeft (8);
        melOct.setBounds (row1.removeFromLeft (84)); row1.removeFromLeft (10);
        newMelody.setBounds (row1.removeFromLeft (124).withTrimmedTop (14));
        bassOn.setBounds (row2.removeFromLeft (112).withTrimmedTop (14)); row2.removeFromLeft (6);
        bassStyle.setBounds (row2.removeFromLeft (150)); row2.removeFromLeft (8);
        bassOct.setBounds (row2.removeFromLeft (100));
    }
    {
        auto a = dragArea.reduced (14, 6);
        a.removeFromTop (22);
        auto chips = a.removeFromTop (40);
        const int cw = (chips.getWidth() - 3 * 8) / 4;
        dragChords->setBounds (chips.removeFromLeft (cw)); chips.removeFromLeft (8);
        dragBass->setBounds (chips.removeFromLeft (cw)); chips.removeFromLeft (8);
        dragMel->setBounds (chips.removeFromLeft (cw)); chips.removeFromLeft (8);
        dragAll->setBounds (chips);
        a.removeFromTop (6);
        saveMidi.setBounds (a.removeFromRight (140).withHeight (30));
        a.removeFromRight (8);
        hintArea = a.withHeight (32);
    }
}
