#pragma once
// Shared look for the Ghost plugins (GhostDrums, GhostSynth): colours, fonts, knobs, buttons, drag-out chips.
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>

namespace ghostui2
{
const juce::Colour bg      { 0xff0e0c13 };
const juce::Colour panel   { 0xff17141f };
const juce::Colour panelHi { 0xff221e2d };
const juce::Colour line    { 0xff2c2639 };
const juce::Colour accent  { 0xffa46bff };
const juce::Colour accent2 { 0xff5ce1e6 };
const juce::Colour warm    { 0xffffb547 };
const juce::Colour pink    { 0xffff5cd6 };
const juce::Colour green   { 0xff7ee0a1 };
const juce::Colour textCol { 0xffece8f5 };
const juce::Colour dimText { 0xff8f88a3 };

inline juce::Font font (float size, bool bold = false) { return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain)); }

inline void panelBox (juce::Graphics& g, juce::Rectangle<int> r, float radius = 12.0f)
{
    g.setColour (panel); g.fillRoundedRectangle (r.toFloat(), radius);
    g.setColour (line); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), radius, 1);
}

class LookAndFeel : public juce::LookAndFeel_V4
{
public:
    LookAndFeel()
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
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::thumbColourId, accent);
        setColour (juce::TextEditor::backgroundColourId, panelHi);
        setColour (juce::TextEditor::outlineColourId, line);
        setColour (juce::TextEditor::textColourId, textCol);
        setColour (juce::AlertWindow::backgroundColourId, panel);
        setColour (juce::AlertWindow::textColourId, textCol);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        const auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
        const float r = juce::jmin (b.getWidth(), b.getHeight()) / 2.0f;
        if (r < 6) return;
        const auto c = b.getCentre();
        const float lw = juce::jmax (2.5f, r * 0.13f);
        const bool bipolar = s.getMinimum() < 0 && s.getMaximum() > 0;
        const float zeroPos = bipolar ? (float) s.valueToProportionOfLength (0.0) : 0.0f;
        const float aZero = a0 + zeroPos * (a1 - a0), ang = a0 + pos * (a1 - a0);
        const auto col = s.findColour (juce::Slider::thumbColourId);
        juce::Path track; track.addCentredArc (c.x, c.y, r - lw, r - lw, 0, a0, a1, true);
        g.setColour (panelHi.brighter (0.1f));
        g.strokePath (track, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        juce::Path val; val.addCentredArc (c.x, c.y, r - lw, r - lw, 0, juce::jmin (aZero, ang), juce::jmax (aZero, ang), true);
        g.setColour (col);
        g.strokePath (val, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const float kr = r - lw * 2.2f;
        g.setGradientFill (juce::ColourGradient (panelHi.brighter (0.2f), c.x, c.y - kr, panel, c.x, c.y + kr, false));
        g.fillEllipse (c.x - kr, c.y - kr, kr * 2, kr * 2);
        g.setColour (line); g.drawEllipse (c.x - kr, c.y - kr, kr * 2, kr * 2, 1.0f);
        juce::Path ptr; ptr.addRoundedRectangle (-1.4f, -kr + 3, 2.8f, kr * 0.45f, 1.4f);
        g.setColour (textCol); g.fillPath (ptr, juce::AffineTransform::rotation (ang).translated (c.x, c.y));
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        if (style != juce::Slider::LinearBar) { LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, 0, 0, style, s); return; }
        auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
        g.setColour (panelHi); g.fillRoundedRectangle (r, 6);
        auto f = r.withWidth (juce::jmax (0.0f, pos - (float) x));
        g.setColour (s.findColour (juce::Slider::thumbColourId).withAlpha (0.55f)); g.fillRoundedRectangle (f, 6);
        g.setColour (line); g.drawRoundedRectangle (r.reduced (0.5f), 6, 1);
    }

    juce::Label* createSliderTextBox (juce::Slider& s) override
    {
        auto* l = LookAndFeel_V4::createSliderTextBox (s);
        l->setFont (font (11.5f, true));
        l->setColour (juce::Label::textColourId, textCol);
        l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
        return l;
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& base, bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (0.5f);
        auto c = b.getToggleState() ? b.findColour (juce::TextButton::buttonOnColourId) : base;
        if (over) c = c.brighter (0.08f);
        if (down) c = c.darker (0.15f);
        const float rad = juce::jmin (8.0f, r.getHeight() * 0.5f);
        g.setColour (c); g.fillRoundedRectangle (r, rad);
        if (! b.getToggleState()) { g.setColour (line); g.drawRoundedRectangle (r, rad, 1); }
    }

    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        g.setColour (b.getToggleState() ? juce::Colours::white : (b.isEnabled() ? textCol : dimText));
        g.setFont (font (juce::jmin (13.0f, (float) b.getHeight() * 0.5f), true));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (4, 2), juce::Justification::centred, 1, 0.7f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int) override { return font (13.0f, true); }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool) override
    {
        auto r = b.getLocalBounds().toFloat();
        const bool on = b.getToggleState();
        auto box = r.removeFromLeft (juce::jmin (r.getHeight(), 26.0f)).withSizeKeepingCentre (16, 16);
        g.setColour (on ? accent : (over ? panelHi.brighter (0.15f) : panelHi.brighter (0.06f)));
        g.fillRoundedRectangle (box, 4);
        if (on)
        {
            juce::Path tick;
            tick.startNewSubPath (box.getX() + 4, box.getCentreY());
            tick.lineTo (box.getX() + 7, box.getBottom() - 4.5f);
            tick.lineTo (box.getRight() - 3.5f, box.getY() + 4.5f);
            g.setColour (juce::Colours::white); g.strokePath (tick, juce::PathStrokeType (2.0f));
        }
        else { g.setColour (line.brighter (0.2f)); g.drawRoundedRectangle (box, 4, 1); }
        g.setColour (on ? textCol : dimText);
        g.setFont (font (12.5f, true));
        g.drawFittedText (b.getButtonText(), r.toNearestInt().withTrimmedLeft (4), juce::Justification::centredLeft, 1, 0.75f);
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
        g.setColour (box.findColour (juce::ComboBox::backgroundColourId)); g.fillRoundedRectangle (r, 7);
        g.setColour (line); g.drawRoundedRectangle (r, 7, 1);
        juce::Path arrow;
        const float ax = (float) w - 13, ay = (float) h * 0.5f;
        arrow.addTriangle (ax - 4, ay - 2, ax + 4, ay - 2, ax, ay + 3);
        g.setColour (box.findColour (juce::ComboBox::arrowColourId)); g.fillPath (arrow);
    }
    void positionComboBoxText (juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds (6, 1, box.getWidth() - 24, box.getHeight() - 2);
        label.setFont (getComboBoxFont (box));
    }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return font (12.5f, true); }
    juce::Font getPopupMenuFont() override { return font (14.0f); }
    juce::Font getLabelFont (juce::Label& l) override { return l.getFont(); }
};

class PlayButton : public juce::Button
{
public:
    PlayButton() : juce::Button ("play") {}
    bool playing = false;
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        g.setColour ((playing ? accent : panelHi).brighter (over ? 0.1f : 0.0f).darker (down ? 0.15f : 0.0f));
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        if (! playing) { g.setColour (accent); g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.5f); }
        auto icon = r.removeFromLeft (r.getHeight()).reduced (r.getHeight() * 0.3f).translated (6, 0);
        g.setColour (juce::Colours::white);
        if (playing) g.fillRoundedRectangle (icon.reduced (1.5f), 2);
        else { juce::Path p; p.addTriangle (icon.getX() + 1, icon.getY(), icon.getX() + 1, icon.getBottom(), icon.getRight() + 1, icon.getCentreY()); g.fillPath (p); }
        g.setFont (font (14.0f, true));
        g.drawText (playing ? "STOP" : "PLAY", r.withTrimmedLeft (4), juce::Justification::centred);
    }
};

/** Small caption above a control. */
class Captioned : public juce::Component
{
public:
    Captioned (juce::String cap, juce::Component& c) : caption (std::move (cap)), child (c) { addAndMakeVisible (child); }
    void resized() override { child.setBounds (getLocalBounds().withTrimmedTop (15)); }
    void paint (juce::Graphics& g) override { g.setColour (dimText); g.setFont (font (10.5f, true)); g.drawText (caption, getLocalBounds().removeFromTop (14), juce::Justification::left); }
    juce::String caption;
    juce::Component& child;
};

/** A chip you drag out of the plugin; `makeFile` writes the file at drag time. */
class DragOut : public juce::Component
{
public:
    DragOut (juce::String text, juce::Colour c) : label (std::move (text)), colour (c) {}
    std::function<juce::File()> makeFile;
    std::function<juce::StringArray()> makeFiles;   // optional: drag several files at once
    std::function<bool()> isEnabled = [] { return true; };
    std::function<void (const juce::String&)> onHint;
    juce::String label, sub;
    juce::Colour colour;

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);
        const bool on = isEnabled(), over = isMouseOver();
        g.setColour (on ? colour.withAlpha (over ? 0.32f : 0.2f) : panelHi);
        g.fillRoundedRectangle (r, 9);
        g.setColour (on ? colour.withAlpha (0.9f) : line);
        g.drawRoundedRectangle (r, 9, on ? 1.5f : 1.0f);
        auto grip = r.removeFromLeft (22).reduced (6, r.getHeight() * 0.28f);
        g.setColour (on ? colour : dimText.withAlpha (0.5f));
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 2; ++col)
                g.fillEllipse (grip.getX() + (float) col * 5.0f, grip.getY() + (float) row * grip.getHeight() / 2.0f - 1.5f, 3, 3);
        g.setColour (on ? textCol : dimText);
        g.setFont (font (13.0f, true));
        if (sub.isEmpty()) g.drawFittedText (label, r.toNearestInt().withTrimmedRight (4), juce::Justification::centred, 1, 0.7f);
        else
        {
            auto t = r.toNearestInt().withTrimmedRight (4);
            g.drawFittedText (label, t.removeFromTop (t.getHeight() / 2 + 2), juce::Justification::centredBottom, 1, 0.7f);
            g.setColour (dimText); g.setFont (font (10.5f));
            g.drawFittedText (sub, t, juce::Justification::centredTop, 1, 0.7f);
        }
    }
    void mouseEnter (const juce::MouseEvent&) override { setMouseCursor (juce::MouseCursor::DraggingHandCursor); repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override { dragging = false; }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragging || e.getDistanceFromDragStart() < 5 || ! (makeFile || makeFiles)) return;
        if (! isEnabled()) return;
        dragging = true;
        if (makeFiles)
        {
            const auto files = makeFiles();
            if (files.isEmpty()) return;
            if (onHint) onHint ("Drop them on FL's Playlist: " + juce::String (files.size()) + " files, one per track.");
            juce::DragAndDropContainer::performExternalDragDropOfFiles (files, false, this);
            return;
        }
        const auto f = makeFile();
        if (onHint) onHint ("Drop it on FL's piano roll, Channel Rack or Playlist: " + f.getFileName());
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (! dragging && onHint) onHint ("Click and DRAG this into FL (piano roll, Channel Rack or Playlist).");
        dragging = false;
    }
private:
    bool dragging = false;
};
} // namespace ghostui2
