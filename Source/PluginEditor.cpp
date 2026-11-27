#include "PluginEditor.h"

using namespace ghostui;

static juce::String noteName (int midi)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (names[(midi % 12 + 12) % 12]) + juce::String (midi / 12 - 1);
}

static juce::Font font (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}

// ================================================================ LookAndFeel
LookAndFeel::LookAndFeel()
{
    setColour (juce::ComboBox::backgroundColourId, panelHi);
    setColour (juce::ComboBox::outlineColourId, panelHi.brighter (0.15f));
    setColour (juce::ComboBox::textColourId, textCol);
    setColour (juce::ComboBox::arrowColourId, accent);
    setColour (juce::PopupMenu::backgroundColourId, panel);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, accent.withAlpha (0.35f));
    setColour (juce::PopupMenu::textColourId, textCol);
    setColour (juce::Label::textColourId, textCol);
    setColour (juce::Slider::textBoxTextColourId, textCol);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::ToggleButton::textColourId, textCol);
    setColour (juce::ToggleButton::tickColourId, accent);
    setColour (juce::ToggleButton::tickDisabledColourId, dimText);
}

void LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                    float a0, float a1, juce::Slider&)
{
    const auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (6.0f);
    const float r = juce::jmin (b.getWidth(), b.getHeight()) / 2.0f;
    const auto c = b.getCentre();
    const float ang = a0 + pos * (a1 - a0);
    const float lw = juce::jmax (3.0f, r * 0.14f);

    juce::Path track;
    track.addCentredArc (c.x, c.y, r - lw, r - lw, 0.0f, a0, a1, true);
    g.setColour (panelHi);
    g.strokePath (track, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    juce::Path val;
    val.addCentredArc (c.x, c.y, r - lw, r - lw, 0.0f, a0, ang, true);
    g.setGradientFill (juce::ColourGradient (accent2, c.x - r, c.y, accent, c.x + r, c.y, false));
    g.strokePath (val, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const float kr = r - lw * 2.2f;
    g.setColour (panel.brighter (0.08f));
    g.fillEllipse (c.x - kr, c.y - kr, kr * 2, kr * 2);
    juce::Path ptr;
    ptr.addRoundedRectangle (-1.5f, -kr + 3.0f, 3.0f, kr * 0.45f, 1.5f);
    g.setColour (textCol);
    g.fillPath (ptr, juce::AffineTransform::rotation (ang).translated (c.x, c.y));
}

// ================================================================== PitchGraph
PitchGraph::PitchGraph (GhostTuneProcessor& p) : proc (p) { startTimerHz (30); }

void PitchGraph::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (b, 10.0f);
    auto area = b.reduced (8.0f);
    const float labelW = 40.0f;
    auto plot = area.withTrimmedLeft (labelW);

    auto& h = proc.getHistory();
    const int N = ghost::PitchHistory::size;
    const int wi = h.writeIndex.load (std::memory_order_acquire);
    const int show = 400; // ~1 s at 48k / 128 hop

    // follow the singer vertically
    const float cur = h.currentOut.load();
    if (cur > 0) centre += (cur - centre) * 0.08f;
    const float span = 14.0f;
    const float lo = centre - span / 2, hi = centre + span / 2;
    auto yOf = [&] (float m) { return plot.getBottom() - (m - lo) / (hi - lo) * plot.getHeight(); };

    const auto allowed = proc.getAllowedNotes();
    for (int n = (int) std::floor (lo); n <= (int) std::ceil (hi); ++n)
    {
        const float y = yOf ((float) n);
        if (y < plot.getY() || y > plot.getBottom()) continue;
        const bool on = allowed[(size_t) ((n % 12 + 12) % 12)];
        g.setColour (on ? panelHi.brighter (0.12f) : panelHi.withAlpha (0.4f));
        g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
        g.setColour (on ? textCol.withAlpha (0.85f) : dimText.withAlpha (0.4f));
        g.setFont (font (11.0f, on));
        g.drawText (noteName (n), juce::Rectangle<float> (area.getX(), y - 7, labelW - 4, 14), juce::Justification::centredRight);
    }

    auto drawLine = [&] (std::array<std::atomic<float>, ghost::PitchHistory::size>& arr, juce::Colour col, float thick) {
        juce::Path path;
        bool started = false;
        for (int k = 0; k < show; ++k)
        {
            const int idx = (wi - show + k + N * 2) % N;
            const float v = arr[(size_t) idx].load (std::memory_order_relaxed);
            const float x = plot.getX() + plot.getWidth() * (float) k / (float) (show - 1);
            if (v <= 0.0f) { started = false; continue; }
            const float y = juce::jlimit (plot.getY(), plot.getBottom(), yOf (v));
            if (! started) { path.startNewSubPath (x, y); started = true; }
            else path.lineTo (x, y);
        }
        g.setColour (col);
        g.strokePath (path, juce::PathStrokeType (thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    drawLine (h.in, dimText.withAlpha (0.8f), 1.6f);
    drawLine (h.out, accent, 2.6f);

    g.setFont (font (11.0f));
    g.setColour (dimText);
    g.drawText ("input", plot.removeFromTop (16).removeFromRight (110), juce::Justification::centredRight);
    g.setColour (accent);
    g.drawText ("tuned", plot.removeFromTop (14).removeFromRight (110), juce::Justification::centredRight);
}

// ====================================================================== Editor
GhostTuneEditor::GhostTuneEditor (GhostTuneProcessor& p)
    : AudioProcessorEditor (&p), proc (p), graph (p)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (graph);

    setupCombo (presetBox, presetLbl, "PRESET");
    for (int i = 0; i < proc.getNumPrograms(); ++i)
        presetBox.addItem (proc.getProgramName (i), i + 1);
    presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
    presetBox.onChange = [this] { proc.setCurrentProgram (presetBox.getSelectedId() - 1); };

    setupCombo (keyBox, keyLbl, "KEY");
    keyBox.addItemList (GhostTuneProcessor::keyNames, 1);
    setupCombo (scaleBox, scaleLbl, "SCALE");
    scaleBox.addItemList (GhostTuneProcessor::scaleNames, 1);
    setupCombo (voiceBox, voiceLbl, "INPUT TYPE");
    voiceBox.addItemList (GhostTuneProcessor::voiceNames, 1);
    keyAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "key", keyBox);
    scaleAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "scale", scaleBox);
    voiceAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "voice", voiceBox);

    addAndMakeVisible (midiBtn);
    midiBtn.setTooltip ("When on, MIDI notes sent to GhostTune pick the target notes instead of the scale.");
    midiAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "midi", midiBtn);

    addKnob ("retune", "RETUNE SPEED", true);
    addKnob ("humanize", "HUMANIZE");
    addKnob ("flex", "FLEX TUNE");
    addKnob ("amount", "AMOUNT");
    addKnob ("transpose", "TRANSPOSE");
    addKnob ("formant", "FORMANT");
    addKnob ("vibdepth", "VIBRATO");
    addKnob ("vibrate", "VIB RATE");
    addKnob ("mix", "MIX");
    addKnob ("output", "OUTPUT");

    setResizable (true, true);
    setResizeLimits (800, 600, 1400, 1000);
    setSize (900, 660);
    startTimerHz (20);
}

GhostTuneEditor::~GhostTuneEditor() { setLookAndFeel (nullptr); }

void GhostTuneEditor::setupCombo (juce::ComboBox& box, juce::Label& lbl, const juce::String& text)
{
    addAndMakeVisible (box);
    lbl.setText (text, juce::dontSendNotification);
    lbl.setFont (font (10.5f, true));
    lbl.setColour (juce::Label::textColourId, dimText);
    addAndMakeVisible (lbl);
}

void GhostTuneEditor::addKnob (const juce::String& id, const juce::String& name, bool)
{
    auto k = std::make_unique<Knob>();
    k->slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 84, 18);
    k->slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    k->slider.setColour (juce::Slider::textBoxBackgroundColourId, panel);
    k->label.setText (name, juce::dontSendNotification);
    k->label.setJustificationType (juce::Justification::centred);
    k->label.setFont (font (11.0f, true));
    k->label.setColour (juce::Label::textColourId, dimText);
    addAndMakeVisible (k->slider);
    addAndMakeVisible (k->label);
    k->att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k->slider);
    if (auto* prm = proc.apvts.getParameter (id))
        k->slider.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
    knobs.push_back (std::move (k));
}

void GhostTuneEditor::timerCallback()
{
    auto& h = proc.getHistory();
    const float in = h.currentIn.load(), tgt = h.currentTarget.load();
    if (in > 0 && tgt > 0)
    {
        noteText = noteName ((int) std::lround (tgt));
        centsDev = (in - (tgt - std::round (proc.apvts.getRawParameterValue ("transpose")->load()))) * 100.0f;
        centsText = (centsDev >= 0 ? "+" : "") + juce::String (juce::roundToInt (centsDev)) + " ct";
    }
    else
    {
        noteText = "--";
        centsText = "";
        centsDev = 0;
    }
    if (presetBox.getSelectedId() != proc.getCurrentProgram() + 1)
        presetBox.setSelectedId (proc.getCurrentProgram() + 1, juce::dontSendNotification);
    repaint (0, 0, getWidth(), 64);
}

void GhostTuneEditor::paint (juce::Graphics& g)
{
    g.fillAll (bg);
    auto top = getLocalBounds().removeFromTop (64).reduced (16, 8);

    g.setFont (font (26.0f, true));
    g.setGradientFill (juce::ColourGradient (accent2, (float) top.getX(), 0, accent, (float) top.getX() + 180, 0, false));
    g.drawText ("GHOSTTUNE", top.removeFromLeft (165), juce::Justification::centredLeft);
    g.setFont (font (10.0f));
    g.setColour (dimText);
    g.drawText ("by ptwn.ghst.", top.removeFromLeft (90).withTrimmedTop (16), juce::Justification::centredLeft);

    // current note readout
    auto noteArea = top.removeFromRight (190);
    g.setColour (panel);
    g.fillRoundedRectangle (noteArea.toFloat(), 8.0f);
    g.setColour (textCol);
    g.setFont (font (24.0f, true));
    g.drawText (noteText, noteArea.removeFromLeft (70), juce::Justification::centred);
    auto meter = noteArea.reduced (8, 14);
    g.setColour (panelHi);
    g.fillRoundedRectangle (meter.toFloat(), 4.0f);
    const float cx = (float) meter.getCentreX();
    g.setColour (dimText);
    g.drawVerticalLine ((int) cx, (float) meter.getY(), (float) meter.getBottom());
    if (noteText != "--")
    {
        const float dx = juce::jlimit (-1.0f, 1.0f, centsDev / 50.0f) * meter.getWidth() / 2.0f;
        g.setColour (std::abs (centsDev) < 10 ? accent2 : accent);
        g.fillRoundedRectangle (juce::Rectangle<float> (cx + juce::jmin (0.0f, dx), (float) meter.getY(), std::abs (dx) + 2, (float) meter.getHeight()), 3.0f);
        g.setColour (textCol);
        g.setFont (font (10.0f));
        g.drawText (centsText, meter.translated (0, 14), juce::Justification::centred);
    }
    if (proc.isMidiControlling())
    {
        g.setColour (accent2);
        g.setFont (font (10.0f, true));
        g.drawText ("MIDI", top.removeFromRight (40), juce::Justification::centred);
    }
}

void GhostTuneEditor::resized()
{
    auto b = getLocalBounds().reduced (16);
    b.removeFromTop (56);

    auto controls = b.removeFromTop (46);
    auto placeCombo = [&] (juce::ComboBox& box, juce::Label& lbl, int w) {
        auto a = controls.removeFromLeft (w);
        lbl.setBounds (a.removeFromTop (14));
        box.setBounds (a.removeFromTop (28));
        controls.removeFromLeft (10);
    };
    placeCombo (presetBox, presetLbl, 230);
    placeCombo (keyBox, keyLbl, 70);
    placeCombo (scaleBox, scaleLbl, 160);
    placeCombo (voiceBox, voiceLbl, 140);
    midiBtn.setBounds (controls.removeFromLeft (130).withTrimmedTop (14).withHeight (28));

    b.removeFromTop (10);
    auto knobArea = b.removeFromBottom (juce::jmax (220, (int) (b.getHeight() * 0.48f)));
    graph.setBounds (b.withTrimmedBottom (10));

    // retune gets a bigger knob on the left
    auto bigArea = knobArea.removeFromLeft (knobArea.getWidth() / 5);
    knobs[0]->label.setBounds (bigArea.removeFromTop (16));
    knobs[0]->slider.setBounds (bigArea);
    const int cols = 5, rows = 2;
    const int cw = knobArea.getWidth() / cols, rh = knobArea.getHeight() / rows;
    for (int i = 1; i < (int) knobs.size(); ++i)
    {
        const int idx = i - 1;
        auto cell = juce::Rectangle<int> (knobArea.getX() + (idx % cols) * cw, knobArea.getY() + (idx / cols) * rh, cw, rh).reduced (4);
        knobs[(size_t) i]->label.setBounds (cell.removeFromTop (14));
        knobs[(size_t) i]->slider.setBounds (cell);
    }
}
