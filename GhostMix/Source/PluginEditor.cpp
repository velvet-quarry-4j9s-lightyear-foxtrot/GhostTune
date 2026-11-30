#include "PluginEditor.h"
#include "AssistTab.h"
#include "Presets.h"

using namespace gmui;
using juce::String;

juce::Font gmui::font (float size, bool bold) { return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain)); }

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
    setColour (juce::Slider::textBoxTextColourId, textCol);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::TextButton::buttonColourId, panelHi);
    setColour (juce::TextButton::buttonOnColourId, accent);
    setColour (juce::TextButton::textColourOffId, textCol);
    setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    setColour (juce::TabbedComponent::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::TabbedComponent::backgroundColourId, bg);
    setColour (juce::ToggleButton::textColourId, textCol);
}

void LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    const auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float r = juce::jmin (b.getWidth(), b.getHeight()) / 2.0f;
    if (r < 8) return;
    const auto c = b.getCentre();
    const float lw = juce::jmax (3.0f, r * 0.12f);
    const bool bipolar = s.getMinimum() < 0 && s.getMaximum() > 0;
    const float zeroPos = bipolar ? (float) s.valueToProportionOfLength (0.0) : 0.0f;
    const float aZero = a0 + zeroPos * (a1 - a0), ang = a0 + pos * (a1 - a0);
    juce::Path track; track.addCentredArc (c.x, c.y, r - lw, r - lw, 0, a0, a1, true);
    g.setColour (panelHi.brighter (0.08f));
    g.strokePath (track, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    juce::Path val; val.addCentredArc (c.x, c.y, r - lw, r - lw, 0, juce::jmin (aZero, ang), juce::jmax (aZero, ang), true);
    g.setGradientFill (juce::ColourGradient (accent2, c.x - r, c.y, accent, c.x + r, c.y, false));
    g.strokePath (val, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    const float kr = r - lw * 2.3f;
    g.setGradientFill (juce::ColourGradient (panelHi.brighter (0.18f), c.x, c.y - kr, panel, c.x, c.y + kr, false));
    g.fillEllipse (c.x - kr, c.y - kr, kr * 2, kr * 2);
    g.setColour (line); g.drawEllipse (c.x - kr, c.y - kr, kr * 2, kr * 2, 1.0f);
    juce::Path ptr; ptr.addRoundedRectangle (-1.6f, -kr + 4, 3.2f, kr * 0.42f, 1.6f);
    g.setColour (textCol); g.fillPath (ptr, juce::AffineTransform::rotation (ang).translated (c.x, c.y));
}

void LookAndFeel::drawTabButton (juce::TabBarButton& b, juce::Graphics& g, bool over, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (3, 5);
    const bool front = b.isFrontTab();
    if (b.getButtonText() == "ASSIST")   // its own colour, so it reads as separate from the settings tabs
    {
        const juce::Colour teal (0xff5ce1e6);
        g.setColour (front ? teal : (over ? juce::Colour (0xff163c3e) : juce::Colour (0xff0f2a2c)));
        g.fillRoundedRectangle (r, 8);
        if (! front) { g.setColour (teal.withAlpha (0.7f)); g.drawRoundedRectangle (r.reduced (0.5f), 8, 1.2f); }
        g.setColour (front ? juce::Colour (0xff06191a) : teal);
        g.setFont (font (13.0f, true));
        g.drawText ("ASSIST", r, juce::Justification::centred);
        return;
    }
    g.setColour (front ? accent : (over ? panelHi.brighter (0.1f) : panelHi));
    g.fillRoundedRectangle (r, 8);
    g.setColour (front ? juce::Colours::white : textCol.withAlpha (0.8f));
    g.setFont (font (13.0f, true));
    g.drawText (b.getButtonText(), r, juce::Justification::centred);
}
int LookAndFeel::getTabButtonBestWidth (juce::TabBarButton& b, int) { return juce::jmax (110, juce::GlyphArrangement::getStringWidthInt (font (13.0f, true), b.getButtonText()) + 40); }

void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& base, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1);
    auto c = b.getToggleState() ? accent : base;
    if (over) c = c.brighter (0.1f);
    if (down) c = c.darker (0.1f);
    g.setColour (c); g.fillRoundedRectangle (r, 8);
    if (! b.getToggleState()) { g.setColour (line); g.drawRoundedRectangle (r, 8, 1); }
}

void LookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    auto r = b.getLocalBounds().toFloat();
    const bool on = b.getToggleState();
    const float h = juce::jmin (22.0f, r.getHeight() - 4), w = h * 1.8f;
    auto sw = juce::Rectangle<float> (r.getX() + 2, r.getCentreY() - h / 2, w, h);
    g.setColour (on ? accent : (over ? panelHi.brighter (0.15f) : panelHi.brighter (0.06f)));
    g.fillRoundedRectangle (sw, h / 2);
    g.setColour (on ? juce::Colours::white : dimText);
    const float d = h - 6;
    g.fillEllipse (on ? sw.getRight() - d - 3 : sw.getX() + 3, sw.getY() + 3, d, d);
    g.setColour (on ? textCol : dimText);
    g.setFont (font (12.5f, true));
    g.drawFittedText (b.getButtonText(), r.withTrimmedLeft (w + 6).toNearestInt(), juce::Justification::centredLeft, 1, 0.65f);
}

void LookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    g.setColour (box.findColour (juce::ComboBox::backgroundColourId)); g.fillRoundedRectangle (r, 8);
    g.setColour (line); g.drawRoundedRectangle (r, 8, 1);
    juce::Path arrow; const float ax = (float) w - 18, ay = (float) h / 2;
    arrow.addTriangle (ax - 5, ay - 3, ax + 5, ay - 3, ax, ay + 4);
    g.setColour (accent); g.fillPath (arrow);
}

// ================================================================== param control
ParamControl::ParamControl (GhostMixProcessor& p, const String& id, const String& lbl, bool isBig) : big (isBig)
{
    auto* prm = p.apvts.getParameter (id);
    jassert (prm != nullptr);
    const String name = lbl.isNotEmpty() ? lbl : prm->getName (40);
    label.setText (name.toUpperCase(), juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    label.setFont (font (big ? 13.0f : 10.5f, true));
    label.setColour (juce::Label::textColourId, big ? textCol : dimText);
    label.setMinimumHorizontalScale (0.7f);
    if (dynamic_cast<juce::AudioParameterBool*> (prm))
    {
        kind = Kind::toggle; toggle.setButtonText (name); addAndMakeVisible (toggle);
        bA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, id, toggle);
    }
    else if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (prm))
    {
        kind = Kind::combo; combo.addItemList (c->choices, 1); addAndMakeVisible (combo); addAndMakeVisible (label);
        cA = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, id, combo);
    }
    else
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 84, big ? 20 : 17);
        slider.setColour (juce::Slider::textBoxBackgroundColourId, panelHi.withAlpha (0.7f));
        slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (slider); addAndMakeVisible (label);
        sA = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, id, slider);
        slider.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
    }
}

void ParamControl::resized()
{
    auto b = getLocalBounds();
    if (kind == Kind::knob)
    {
        const int h = juce::jmin (b.getHeight(), juce::jmax (84, b.getWidth() + (big ? 26 : 18)));
        b = b.withSizeKeepingCentre (b.getWidth(), h);
        label.setBounds (b.removeFromTop (big ? 18 : 14));
        slider.setBounds (b);
    }
    else if (kind == Kind::combo)
    {
        b = b.withSizeKeepingCentre (b.getWidth(), 46);
        label.setBounds (b.removeFromTop (14));
        combo.setBounds (b.withSizeKeepingCentre (b.getWidth() - 6, 28));
    }
    else toggle.setBounds (b.withSizeKeepingCentre (b.getWidth() - 4, 28));
}

// ======================================================================= section
Section::Section (GhostMixProcessor& p, const String& t, const String& pid, const std::vector<String>& ids, const String& h)
    : proc (p), title (t), powerId (pid), hint (h)
{
    if (powerId.isNotEmpty())
    {
        addAndMakeVisible (power);
        pA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, powerId, power);
        power.onClick = [this] { refresh(); };
    }
    for (auto& id : ids) { controls.push_back (std::make_unique<ParamControl> (p, id)); addAndMakeVisible (*controls.back()); }
    refresh();
}
void Section::refresh()
{
    const bool on = powerId.isEmpty() || proc.apvts.getRawParameterValue (powerId)->load() > 0.5f;
    for (auto& c : controls) c->setAlpha (on ? 1.0f : 0.38f);
    repaint();
}
void Section::paint (juce::Graphics& g)
{
    g.setColour (panel); g.fillRoundedRectangle (getLocalBounds().toFloat(), 10);
    g.setColour (line); g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 10, 1);
    auto top = getLocalBounds().reduced (12, 6).removeFromTop (22);
    g.setColour (textCol); g.setFont (font (13.0f, true));
    g.drawText (title, top, juce::Justification::centredLeft);
    const auto tw = juce::GlyphArrangement::getStringWidthInt (font (13.0f, true), title);
    const String txt = extraText.isNotEmpty() ? extraText : hint;
    if (txt.isNotEmpty())
    {
        g.setColour (extraText.isNotEmpty() ? accent2 : dimText); g.setFont (font (11.0f));
        g.drawText (txt, top.withTrimmedLeft (tw + 12).withTrimmedRight (powerId.isNotEmpty() ? 64 : 0), juce::Justification::centredLeft, true);
    }
}
void Section::resized()
{
    auto b = getLocalBounds().reduced (10, 6);
    auto top = b.removeFromTop (22);
    if (powerId.isNotEmpty()) power.setBounds (top.removeFromRight (60));
    b.removeFromTop (2);
    const int n = (int) controls.size();
    if (! n) return;
    int perRow = juce::jmax (1, juce::jmin (n, b.getWidth() / 78));
    const int rows = (n + perRow - 1) / perRow;
    perRow = (n + rows - 1) / rows;
    const int cw = juce::jmin (118, b.getWidth() / perRow), rh = b.getHeight() / rows;
    const int x0 = b.getX() + (b.getWidth() - cw * perRow) / 2;
    for (int i = 0; i < n; ++i)
        controls[(size_t) i]->setBounds (x0 + (i % perRow) * cw, b.getY() + (i / perRow) * rh, cw, rh);
}

// ====================================================================== EQ curve
void EqCurve::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (panel); g.fillRoundedRectangle (b, 10);
    g.setColour (line); g.drawRoundedRectangle (b.reduced (0.5f), 10, 1);
    auto plot = b.reduced (40, 14).withTrimmedRight (-28).withTrimmedBottom (8);
    const auto p = proc.effectiveParams();
    const double sr = proc.getSampleRateSafe();
    gm::ButterFilter hp, lp; gm::Biquad ls, b1, b2, hs;
    hp.set (true, sr, p.hpFreq, p.hpOrder); lp.set (false, sr, std::min ((double) p.lpFreq, sr * 0.45), 2);
    ls.set (gm::Biquad::Type::lowShelf, sr, p.lsF, 0.7, p.lsG); b1.set (gm::Biquad::Type::bell, sr, p.b1F, p.b1Q, p.b1G);
    b2.set (gm::Biquad::Type::bell, sr, p.b2F, p.b2Q, p.b2G); hs.set (gm::Biquad::Type::highShelf, sr, std::min ((double) p.hsF, sr * 0.45), 0.7, p.hsG);
    auto xOf = [&] (double f) { return plot.getX() + (float) (std::log (f / 20.0) / std::log (1000.0)) * plot.getWidth(); };
    auto yOf = [&] (double db) { return plot.getCentreY() - (float) (db / 18.0) * plot.getHeight() / 2; };
    g.setFont (font (10.5f));
    for (double f : { 30.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
    {
        const float x = xOf (f);
        g.setColour (line); g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
        g.setColour (dimText);
        g.drawText (f >= 1000 ? String ((int) (f / 1000)) + "k" : String ((int) f), juce::Rectangle<float> (x - 18, plot.getBottom() + 1, 36, 12), juce::Justification::centred);
    }
    for (int db : { -12, -6, 0, 6, 12 })
    {
        const float y = yOf (db);
        g.setColour (db == 0 ? line.brighter (0.3f) : line); g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
        g.setColour (dimText); g.drawText ((db > 0 ? "+" : "") + String (db), juce::Rectangle<float> (b.getX() + 6, y - 7, 28, 14), juce::Justification::centredRight);
    }
    juce::Path curve, fill;
    const int N = (int) plot.getWidth();
    for (int i = 0; i <= N; ++i)
    {
        const double f = 20.0 * std::pow (1000.0, (double) i / N);
        double mag = 1;
        if (p.hpOn) mag *= hp.magnitude (f, sr);
        if (p.lpOn) mag *= lp.magnitude (f, sr);
        if (p.eqOn) { mag *= ls.magnitude (f, sr) * b1.magnitude (f, sr) * b2.magnitude (f, sr) * hs.magnitude (f, sr); }
        const float y = juce::jlimit (plot.getY(), plot.getBottom(), yOf (20 * std::log10 (std::max (mag, 1e-6))));
        const float x = plot.getX() + (float) i;
        if (i == 0) { curve.startNewSubPath (x, y); fill.startNewSubPath (x, yOf (0)); }
        else curve.lineTo (x, y);
        fill.lineTo (x, y);
    }
    fill.lineTo (plot.getRight(), yOf (0)); fill.closeSubPath();
    g.setGradientFill (juce::ColourGradient (accent.withAlpha (0.35f), 0, plot.getY(), accent2.withAlpha (0.05f), 0, plot.getBottom(), false));
    g.fillPath (fill);
    g.setColour (accent); g.strokePath (curve, juce::PathStrokeType (2.4f));
    // band handles
    auto dot = [&] (double f, double gdb, bool on) { if (! on) return; const float x = xOf (f), y = yOf (gdb); g.setColour (accent2); g.fillEllipse (x - 5, y - 5, 10, 10); };
    if (p.eqOn) { dot (p.lsF, p.lsG, p.lsG != 0); dot (p.b1F, p.b1G, p.b1G != 0); dot (p.b2F, p.b2G, p.b2G != 0); dot (p.hsF, p.hsG, p.hsG != 0); }
    g.setColour (textCol); g.setFont (font (12.0f, true));
    g.drawText ("EQ + FILTERS (macros included)", b.reduced (14, 8).removeFromTop (16), juce::Justification::topRight);
}

// ======================================================================== meters
void Meters::timerCallback()
{
    auto& m = proc.meters;
    auto fall = [] (float cur, float v) { return v > cur ? v : juce::jmax (v, cur - 1.2f); };
    in = fall (in, m.inPeak.load()); out = fall (out, m.outPeak.load());
    inHold = juce::jmax (in, inHold - 0.15f); outHold = juce::jmax (out, outHold - 0.15f);
    const float g = juce::jmax (m.compGr.load(), m.limGr.load());
    gr = g > gr ? g : gr * 0.9f;
    st = m.outShort.load();
    repaint();
}
void Meters::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (panel); g.fillRoundedRectangle (b, 10);
    g.setColour (line); g.drawRoundedRectangle (b.reduced (0.5f), 10, 1);
    auto r = b.reduced (12, 10);
    g.setColour (textCol); g.setFont (font (13.0f, true));
    g.drawText ("METERS", r.removeFromTop (18), juce::Justification::centredLeft);
    auto lufsArea = r.removeFromBottom (58);
    r.removeFromTop (6);
    const float barW = juce::jmin (26.0f, r.getWidth() / 4.5f);
    auto bar = [&] (juce::Rectangle<float> a, float db, float hold, const String& name, bool isGr)
    {
        auto lab = a.removeFromBottom (16);
        g.setColour (dimText); g.setFont (font (10.5f, true)); g.drawText (name, lab, juce::Justification::centred);
        g.setColour (panelHi); g.fillRoundedRectangle (a, 4);
        if (isGr)
        {
            const float h = juce::jlimit (0.0f, 1.0f, db / 20.0f) * a.getHeight();
            g.setColour (warm); g.fillRoundedRectangle (a.withHeight (h), 4);
            return;
        }
        const float norm = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        auto fillR = a.withTrimmedTop (a.getHeight() * (1 - norm));
        g.setGradientFill (juce::ColourGradient (accent2, 0, a.getBottom(), db > -1 ? juce::Colours::red : accent, 0, a.getY(), false));
        g.fillRoundedRectangle (fillR, 4);
        const float hy = a.getY() + a.getHeight() * (1 - juce::jlimit (0.0f, 1.0f, (hold + 60.0f) / 60.0f));
        g.setColour (textCol); g.fillRect (a.getX(), hy, a.getWidth(), 2.0f);
    };
    const float gap = (r.getWidth() - barW * 3) / 4;
    bar ({ r.getX() + gap, r.getY(), barW, r.getHeight() }, in, inHold, "IN", false);
    bar ({ r.getX() + gap * 2 + barW, r.getY(), barW, r.getHeight() }, out, outHold, "OUT", false);
    bar ({ r.getX() + gap * 3 + barW * 2, r.getY(), barW, r.getHeight() }, gr, 0, "GR", true);
    g.setColour (dimText); g.setFont (font (10.5f));
    g.drawText ("LOUDNESS (3 s)", lufsArea.removeFromTop (16), juce::Justification::centred);
    const float target = proc.getRoleTarget();
    const bool ok = st > -70 && std::abs (st - target) < 1.5f;
    g.setColour (st > -70 ? (ok ? accent2 : textCol) : dimText); g.setFont (font (22.0f, true));
    g.drawText (st > -70 ? String (st, 1) + " LUFS" : "-- LUFS", lufsArea.removeFromTop (26), juce::Justification::centred);
    g.setColour (dimText); g.setFont (font (10.5f));
    g.drawText ("target " + String (target, 1), lufsArea, juce::Justification::centred);
}

// ==================================================================== auto level
AutoLevel::AutoLevel (GhostMixProcessor& p) : proc (p)
{
    button.setButtonText ("AUTO LEVEL");
    button.onClick = [this] { if (proc.learnPhase.load() == 0) proc.startAutoLevel(); else proc.cancelAutoLevel(); };
    addAndMakeVisible (button);
    trim = std::make_unique<ParamControl> (p, "trim", "Input");
    out = std::make_unique<ParamControl> (p, "out", "Output");
    addAndMakeVisible (*trim); addAndMakeVisible (*out);
    status = "Play the loudest part of this track, then press Auto Level. It listens for about 9 seconds.";
    startTimerHz (10);
}
void AutoLevel::timerCallback()
{
    const int ph = proc.learnPhase.load();
    const int done = proc.learnDoneCount.load();
    if (lastDone < 0) lastDone = done;
    if (ph == 1) { button.setButtonText ("LISTENING... (cancel)"); status = "Step 1 of 2: measuring your input. Keep playing."; }
    else if (ph == 2) { button.setButtonText ("LISTENING... (cancel)"); status = "Step 2 of 2: setting the output level."; }
    else if (ph == 3) { button.setButtonText ("LISTENING... (cancel)"); status = "Pushing the limiter to hit your master target. Keep playing the loudest part."; }
    else
    {
        button.setButtonText ("AUTO LEVEL");
        if (done != lastDone)
        {
            lastDone = done;
            if (proc.learnWasMaster.load())
                status = "Done: limiter drive set to +" + String (proc.learnOutSet.load(), 1) + " dB for " + String (proc.getRoleTarget(), 1) + " LUFS (measured " + String (proc.learnOutLufs.load(), 1) + ").";
            else
                status = "Done: input was " + String (proc.learnInLufs.load(), 1) + " LUFS, so trim is " + String (proc.learnTrimSet.load(), 1)
                         + " dB. Output set to " + String (proc.learnOutSet.load(), 1) + " dB so this channel sits at " + String (proc.getRoleTarget(), 1) + " LUFS.";
        }
    }
    button.setToggleState (ph != 0, juce::dontSendNotification);
    repaint();
}
void AutoLevel::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (panel); g.fillRoundedRectangle (b, 10);
    g.setColour (line); g.drawRoundedRectangle (b.reduced (0.5f), 10, 1);
    auto r = getLocalBounds().reduced (14, 10);
    g.setColour (textCol); g.setFont (font (13.0f, true));
    g.drawText ("GAIN STAGING", r.removeFromTop (18), juce::Justification::centredLeft);
    auto txt = button.getBounds().translated (0, button.getHeight() + 30).withHeight (78);
    g.setColour (dimText); g.setFont (font (12.0f));
    g.drawFittedText (status, txt, juce::Justification::topLeft, 5, 1.0f);
    auto tgt = txt.translated (0, txt.getHeight() + 4).withHeight (40);
    g.setColour (panelHi); g.fillRoundedRectangle (tgt.toFloat(), 8);
    g.setColour (dimText); g.setFont (font (11.0f));
    g.drawText (proc.isMasterRole() ? "MASTER TARGET" : "TARGET FOR THIS INSTRUMENT", tgt.reduced (10, 4).removeFromTop (14), juce::Justification::centredLeft);
    g.setColour (accent2); g.setFont (font (15.0f, true));
    g.drawText (String (proc.getRoleTarget(), 1) + " LUFS", tgt.reduced (10, 4).removeFromBottom (18), juce::Justification::centredLeft);
    // progress
    auto pr = button.getBounds().translated (0, button.getHeight() + 10).withHeight (8).toFloat();
    g.setColour (panelHi); g.fillRoundedRectangle (pr, 4);
    if (proc.learnPhase.load() != 0)
    {
        g.setColour (accent2); g.fillRoundedRectangle (pr.withWidth (pr.getWidth() * juce::jlimit (0.0f, 1.0f, proc.learnProgress.load())), 4);
    }
}
void AutoLevel::resized()
{
    auto r = getLocalBounds().reduced (14, 10);
    r.removeFromTop (26);
    button.setBounds (r.removeFromTop (44));
    r.removeFromTop (172);
    auto knobs = r;
    trim->setBounds (knobs.removeFromLeft (knobs.getWidth() / 2));
    out->setBounds (knobs);
}

// ======================================================================== mix page
static const char* macroIds[] = { "m_punch", "m_body", "m_bright", "m_smooth", "m_grit", "m_space", "m_width" };
static const char* macroDesc[] = { "Attack and snap", "Low-end weight", "Presence and air", "Glue: compress and de-ess", "Saturation and drive", "Reverb and delay", "Stereo spread" };

MixPage::MixPage (GhostMixProcessor& p) : proc (p), autoLevel (p), meters (p)
{
    addAndMakeVisible (autoLevel); addAndMakeVisible (meters);
    for (auto* id : macroIds) { macros.push_back (std::make_unique<ParamControl> (p, id, String(), true)); addAndMakeVisible (*macros.back()); }
    startTimerHz (4);
}
void MixPage::paint (juce::Graphics& g)
{
    g.setColour (panel); g.fillRoundedRectangle (macroArea.toFloat(), 10);
    g.setColour (line); g.drawRoundedRectangle (macroArea.toFloat().reduced (0.5f), 10, 1);
    auto head = macroArea.reduced (14, 10).removeFromTop (18);
    g.setColour (textCol); g.setFont (font (13.0f, true));
    g.drawText ("SHAPE THE SOUND", head, juce::Justification::centredLeft);
    g.setColour (dimText); g.setFont (font (11.0f));
    g.drawText ("Center = the preset. Turn to taste. Double-click a knob to reset it.", head.withTrimmedLeft (140), juce::Justification::centredLeft);
    for (size_t i = 0; i < macros.size(); ++i)
    {
        auto mb = macros[i]->getBounds();
        g.setColour (dimText); g.setFont (font (11.0f));
        g.drawText (macroDesc[i], mb.translated (0, mb.getHeight()).withHeight (16), juce::Justification::centred);
    }
    // chain summary
    const auto p = proc.effectiveParams();
    juce::StringArray chain;
    if (proc.getArtist() > 0) chain.add ("Sound: " + String (gmpresets::artists()[(size_t) proc.getArtist()].name).upToFirstOccurrenceOf (" (", false, false));
    if (p.trimDb != 0) chain.add ("Trim " + String (p.trimDb, 1) + " dB");
    if (p.mono) chain.add ("Mono");
    if (p.gateOn) chain.add ("Gate");
    if (p.hpOn) chain.add ("Low cut " + String (juce::roundToInt (p.hpFreq)) + " Hz");
    if (p.lpOn) chain.add ("High cut " + String (p.lpFreq / 1000.0f, 1) + " kHz");
    if (p.eqOn) chain.add ("EQ");
    if (p.dsOn) chain.add ("De-ess");
    if (p.compOn) chain.add ("Comp " + String (p.cRatio, 1) + ":1");
    if (p.trOn) chain.add ("Transient");
    if (p.satOn) chain.add (juce::StringArray { "Tape", "Tube", "Fuzz", "Clip" }[p.satType] + " " + String (juce::roundToInt (p.satDrive)) + " dB");
    if (p.duckOn) chain.add (proc.meters.sidechainActive.load() ? "Duck (sidechain on)" : "Duck (no sidechain)");
    if (std::abs (p.width - 1) > 0.01f && ! p.mono) chain.add ("Width " + String (juce::roundToInt (p.width * 100)) + "%");
    if (p.revOn && p.revMix > 0.001f) chain.add (juce::StringArray { "Plate", "Room", "Hall", "Drown" }[p.revType] + " " + String (juce::roundToInt (p.revMix * 100)) + "%");
    if (p.dlyOn && p.dlyMix > 0.001f) chain.add ("Delay " + juce::StringArray { "1/32", "1/16", "1/8T", "1/8", "1/8D", "1/4T", "1/4", "1/4D", "1/2", "1 bar" }[p.dlyTime]);
    if (p.mbOn) chain.add ("Multiband");
    if (p.clipOn) chain.add ("Clipper");
    if (p.limOn) chain.add ("Limiter " + String (p.limCeil, 1) + " dBTP");
    { int fixes = 0; for (float gdb : p.aG) if (gdb != 0) ++fixes; if (fixes > 0) chain.add ("ASSIST " + String (fixes) + (fixes == 1 ? " fix" : " fixes") + (p.assistOn ? "" : " (off)")); }
    g.setColour (panel); g.fillRoundedRectangle (chainArea.toFloat(), 10);
    g.setColour (line); g.drawRoundedRectangle (chainArea.toFloat().reduced (0.5f), 10, 1);
    auto cr = chainArea.reduced (14, 8);
    g.setColour (textCol); g.setFont (font (12.0f, true));
    g.drawText ("SIGNAL CHAIN", cr.removeFromLeft (110), juce::Justification::centredLeft);
    g.setColour (accent2.withAlpha (0.9f)); g.setFont (font (12.0f));
    g.drawFittedText (chain.isEmpty() ? String ("Nothing on. Pick an instrument above.") : chain.joinIntoString ("  >  "), cr, juce::Justification::centredLeft, 2, 0.8f);
}
void MixPage::resized()
{
    auto b = getLocalBounds().reduced (12, 10);
    chainArea = b.removeFromBottom (48); b.removeFromBottom (10);
    autoLevel.setBounds (b.removeFromLeft (250)); b.removeFromLeft (10);
    meters.setBounds (b.removeFromRight (190)); b.removeFromRight (10);
    macroArea = b;
    auto m = b.reduced (12, 10); m.removeFromTop (24);
    const int rowH = m.getHeight() / 2;
    auto row1 = m.removeFromTop (rowH), row2 = m;
    const int w1 = row1.getWidth() / 4;
    for (int i = 0; i < 4; ++i) macros[(size_t) i]->setBounds (row1.getX() + i * w1, row1.getY(), w1, rowH - 18);
    const int x2 = row2.getX() + w1 / 2;
    for (int i = 0; i < 3; ++i) macros[(size_t) i + 4]->setBounds (x2 + i * w1, row2.getY(), w1, rowH - 18);
}

// ======================================================================= grid page
void GridPage::addRow (float h, std::vector<std::pair<std::unique_ptr<juce::Component>, float>> items)
{
    Row r { h, {} };
    for (auto& [c, w] : items)
    {
        addAndMakeVisible (*c);
        if (auto* s = dynamic_cast<Section*> (c.get())) sections.push_back (s);
        r.items.emplace_back (std::move (c), w);
    }
    rows.push_back (std::move (r));
}
void GridPage::resized()
{
    auto b = getLocalBounds().reduced (12, 10);
    float total = 0; for (auto& r : rows) total += r.h;
    const int gap = 10, avail = b.getHeight() - gap * ((int) rows.size() - 1);
    for (auto& r : rows)
    {
        auto rb = b.removeFromTop ((int) (avail * r.h / total)); b.removeFromTop (gap);
        float tw = 0; for (auto& it : r.items) tw += it.second;
        const int aw = rb.getWidth() - gap * ((int) r.items.size() - 1);
        for (auto& it : r.items) { it.first->setBounds (rb.removeFromLeft ((int) (aw * it.second / tw))); rb.removeFromLeft (gap); }
    }
}

// ========================================================================== editor
GhostMixEditor::GhostMixEditor (GhostMixProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);
    fillInstrumentBox();
    instrument.onChange = [this] { const int id = instrument.getSelectedId(); if (id > 0 && id - 1 != proc.getRole()) proc.loadRole (id - 1, proc.getStyle(), true); };
    for (int i = 0; i < 4; ++i) style.addItem (gmpresets::styleNames[i], i + 1);
    style.onChange = [this] { const int id = style.getSelectedId(); if (id > 0 && id - 1 != proc.getStyle()) proc.loadRole (proc.getRole(), id - 1, false); };
    {
        String cat;
        const auto& arts = gmpresets::artists();
        for (size_t i = 0; i < arts.size(); ++i)
        {
            if (String (arts[i].category).isNotEmpty() && cat != arts[i].category) { cat = arts[i].category; artistBox.addSectionHeading (cat); }
            artistBox.addItem (arts[i].name, (int) i + 1);
        }
    }
    artistBox.setTooltip ("Artist sound: sets the effects the way that artist's vocals are usually treated. Use the same-named GhostTune preset for the pitch side.");
    artistBox.onChange = [this] { const int id = artistBox.getSelectedId(); if (id > 0 && id - 1 != proc.getArtist()) proc.setArtist (id - 1); };
    addAndMakeVisible (instrument); addAndMakeVisible (style); addAndMakeVisible (artistBox);
    compare.setButtonText ("A/B COMPARE");
    compare.setClickingTogglesState (true);
    compare.setTooltip ("Hear the untouched track at the same loudness, to judge the processing honestly.");
    compareA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "compare", compare);
    addAndMakeVisible (compare);

    tabs.setTabBarDepth (42); tabs.setOutline (0); tabs.setIndent (0);
    tabs.addTab ("MIX", bg, new MixPage (p), true);

    using S = Section; using V = std::vector<String>;
    auto mk = [&p] (const char* t, const char* pw, V ids, const char* hint = "") { return std::make_unique<S> (p, t, pw, ids, hint); };
    auto pr = [] (std::unique_ptr<juce::Component> c, float w) { return std::pair<std::unique_ptr<juce::Component>, float> (std::move (c), w); };
    auto vec = [] (auto... items) { std::vector<std::pair<std::unique_ptr<juce::Component>, float>> v; (v.push_back (std::move (items)), ...); return v; };

    auto* eqd = new GridPage();
    eqd->addRow (0.9f, vec (pr (std::make_unique<EqCurve> (p), 1)));
    eqd->addRow (1.3f, vec (pr (mk ("FILTERS", "", { "hp_on", "hp_freq", "hp_slope", "lp_on", "lp_freq" }), 0.5f),
                            pr (mk ("EQ", "eq_on", { "ls_f", "ls_g", "b1_f", "b1_g", "b1_q", "b2_f", "b2_g", "b2_q", "hs_f", "hs_g" }), 1)));
    eqd->addRow (1.25f, vec (pr (mk ("COMPRESSOR", "c_on", { "c_thr", "c_ratio", "c_att", "c_rel", "c_makeup", "c_mix" }, "Mix < 100% = parallel"), 1.25f),
                            pr (mk ("DE-ESSER", "ds_on", { "ds_freq", "ds_amt" }), 0.42f),
                            pr (mk ("TRANSIENT", "tr_on", { "tr_att", "tr_sus" }), 0.42f),
                            pr (mk ("GATE", "gate_on", { "gate_thr", "gate_range" }), 0.42f)));
    tabs.addTab ("EQ & DYNAMICS", bg, eqd, true);

    auto* cs = new GridPage();
    cs->addRow (1, vec (pr (mk ("SATURATION", "sat_on", { "sat_type", "sat_drive", "sat_mix" }, "2x oversampled, loudness-matched"), 1),
                        pr (mk ("STEREO", "", { "mono", "width", "pan", "mono_bass" }), 1.1f)));
    cs->addRow (1, vec (pr (mk ("REVERB", "rev_on", { "rev_type", "rev_mix", "rev_pre", "rev_tone" }, "Convolution: Plate, Room, Hall, Drown"), 1),
                        pr (mk ("DELAY", "dly_on", { "dly_time", "dly_fb", "dly_tone", "dly_ping", "dly_mix" }, "Synced to your FL tempo"), 1.1f)));
    tabs.addTab ("COLOR & SPACE", bg, cs, true);

    auto* op = new GridPage();
    auto duckSec = mk ("SIDECHAIN DUCK", "duck_on", { "duck_src", "duck_amt", "duck_rel" }, "Kick -> 808");
    duckSection = duckSec.get();
    op->addRow (1, vec (pr (std::move (duckSec), 0.8f),
                        pr (mk ("MULTIBAND", "mb_on", { "mb_low", "mb_mid", "mb_high" }, "150 Hz / 4 kHz splits"), 1)));
    op->addRow (1, vec (pr (mk ("CLIPPER", "clip_on", { "clip_amt" }), 0.45f),
                        pr (mk ("LIMITER", "lim_on", { "lim_ceil", "lim_drive", "lim_rel", "lim_target" }, "True-peak, look-ahead"), 1.2f),
                        pr (mk ("OUTPUT", "", { "trim", "out" }), 0.6f)));
    tabs.addTab ("OUTPUT", bg, op, true);
    tabs.addTab ("ASSIST", bg, new gmui::AssistTab (p), true);
    addAndMakeVisible (tabs);

    setResizable (true, true);
    setResizeLimits (1000, 680, 1700, 1200);
    setSize (1120, 780);
    startTimerHz (6);
}
GhostMixEditor::~GhostMixEditor() { setLookAndFeel (nullptr); }

void GhostMixEditor::fillInstrumentBox()
{
    instrument.clear (juce::dontSendNotification);
    String cat;
    const auto& r = gmpresets::roles();
    for (size_t i = 0; i < r.size(); ++i)
    {
        if (cat != r[i].category) { cat = r[i].category; instrument.addSectionHeading (cat); }
        instrument.addItem (r[i].name, (int) i + 1);
    }
}

void GhostMixEditor::timerCallback()
{
    if (proc.getRole() != shownRole) { shownRole = proc.getRole(); instrument.setSelectedId (shownRole + 1, juce::dontSendNotification); }
    if (proc.getStyle() != shownStyle) { shownStyle = proc.getStyle(); style.setSelectedId (shownStyle + 1, juce::dontSendNotification); }
    if (proc.getArtist() != shownArtist) { shownArtist = proc.getArtist(); artistBox.setSelectedId (shownArtist + 1, juce::dontSendNotification); }
    // sidechain status on the duck section
    if (duckSection != nullptr)
    {
        const bool want = proc.apvts.getRawParameterValue ("duck_on")->load() > 0.5f;
        const bool linked = proc.apvts.getRawParameterValue ("duck_src")->load() > 0.5f;
        const String t = ! want ? String()
                         : linked ? (proc.duckSourceSlot.load() >= 0 ? "linked to the Kick's GhostMix (no routing needed)" : "linked: set another GhostMix to Kick")
                         : proc.meters.sidechainActive.load() ? "sidechain connected" : "no sidechain yet: route your kick here, or set Duck Source to Linked: Kick";
        if (t != duckSection->extraText) { duckSection->extraText = t; duckSection->repaint(); }
    }
}

void GhostMixEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    auto top = getLocalBounds().removeFromTop (70).reduced (18, 10);
    auto logo = top.removeFromLeft (240);
    g.setFont (font (28.0f, true));
    g.setGradientFill (juce::ColourGradient (accent2, (float) logo.getX(), 0, accent, (float) logo.getX() + 190, 0, false));
    g.drawText ("GHOSTMIX", logo.removeFromTop (34), juce::Justification::centredLeft);
    g.setColour (dimText); g.setFont (font (11.0f));
    g.drawText ("channel strip  by ptwn.ghst.", logo, juce::Justification::topLeft);
    g.setColour (dimText); g.setFont (font (10.5f, true));
    g.drawText ("ON THIS CHANNEL", instrument.getBounds().translated (0, -15).withHeight (14), juce::Justification::centredLeft);
    g.drawText ("ARTIST SOUND", artistBox.getBounds().translated (0, -15).withHeight (14), juce::Justification::centredLeft);
    g.drawText ("STYLE", style.getBounds().translated (0, -15).withHeight (14), juce::Justification::centredLeft);
}

void GhostMixEditor::resized()
{
    auto b = getLocalBounds();
    auto head = b.removeFromTop (70).reduced (18, 12);
    head.removeFromLeft (240);
    auto place = [&head] (juce::Component& c, int w, int h) { c.setBounds (head.removeFromLeft (w).withSizeKeepingCentre (w, h).translated (0, 8)); head.removeFromLeft (12); };
    const int avail = head.getWidth() - 36;
    const int wi = (int) (avail * 0.29f), wa = (int) (avail * 0.33f), ws = (int) (avail * 0.23f), wc = avail - wi - wa - ws;
    place (instrument, wi, 34); place (artistBox, wa, 34); place (style, ws, 34); place (compare, wc, 38);
    tabs.setBounds (b.reduced (6, 0).withTrimmedBottom (6));
}
