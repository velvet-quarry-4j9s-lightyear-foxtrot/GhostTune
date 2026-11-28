#include "PluginEditor.h"
#include "Presets.h"

using namespace ghostui;

static juce::String noteName (int midi)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (names[(midi % 12 + 12) % 12]) + juce::String (midi / 12 - 1);
}

juce::Font ghostui::font (float size, bool bold)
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
    setColour (juce::TextButton::buttonColourId, panelHi);
    setColour (juce::TextButton::buttonOnColourId, accent);
    setColour (juce::TextButton::textColourOffId, textCol);
    setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    setColour (juce::TabbedComponent::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::TabbedComponent::backgroundColourId, bg);
}

void LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                    float a0, float a1, juce::Slider&)
{
    const auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
    const float r = juce::jmin (b.getWidth(), b.getHeight()) / 2.0f;
    if (r < 6.0f) return;
    const auto c = b.getCentre();
    const float ang = a0 + pos * (a1 - a0);
    const float lw = juce::jmax (3.0f, r * 0.14f);

    juce::Path track;
    track.addCentredArc (c.x, c.y, r - lw, r - lw, 0.0f, a0, a1, true);
    g.setColour (panelHi.brighter (0.05f));
    g.strokePath (track, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    juce::Path val;
    val.addCentredArc (c.x, c.y, r - lw, r - lw, 0.0f, a0, ang, true);
    g.setGradientFill (juce::ColourGradient (accent2, c.x - r, c.y, accent, c.x + r, c.y, false));
    g.strokePath (val, juce::PathStrokeType (lw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const float kr = r - lw * 2.2f;
    g.setColour (panel.brighter (0.1f));
    g.fillEllipse (c.x - kr, c.y - kr, kr * 2, kr * 2);
    juce::Path ptr;
    ptr.addRoundedRectangle (-1.5f, -kr + 3.0f, 3.0f, kr * 0.45f, 1.5f);
    g.setColour (textCol);
    g.fillPath (ptr, juce::AffineTransform::rotation (ang).translated (c.x, c.y));
}

void LookAndFeel::drawTabButton (juce::TabBarButton& b, juce::Graphics& g, bool over, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (3.0f, 4.0f);
    const bool front = b.isFrontTab();
    g.setColour (front ? accent : (over ? panelHi.brighter (0.1f) : panelHi));
    g.fillRoundedRectangle (r, 7.0f);
    g.setColour (front ? juce::Colours::white : textCol.withAlpha (0.8f));
    g.setFont (font (12.5f, true));
    g.drawText (b.getButtonText(), r, juce::Justification::centred);
}

int LookAndFeel::getTabButtonBestWidth (juce::TabBarButton& b, int)
{
    return juce::jmax (90, juce::GlyphArrangement::getStringWidthInt (font (12.5f, true), b.getButtonText()) + 34);
}

void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& base, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.5f);
    auto c = b.getToggleState() ? accent : base;
    if (over) c = c.brighter (0.12f);
    if (down) c = c.darker (0.1f);
    g.setColour (c);
    g.fillRoundedRectangle (r, 6.0f);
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
    const int show = 400;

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

// ================================================================ ParamControl
ParamControl::ParamControl (GhostTuneProcessor& p, const juce::String& id, const juce::String& labelOverride)
{
    auto* prm = p.apvts.getParameter (id);
    jassert (prm != nullptr);
    const juce::String name = labelOverride.isNotEmpty() ? labelOverride : prm->getName (40);
    label.setText (name.toUpperCase(), juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    label.setFont (font (10.5f, true));
    label.setColour (juce::Label::textColourId, dimText);
    label.setMinimumHorizontalScale (0.7f);

    if (dynamic_cast<juce::AudioParameterBool*> (prm) != nullptr)
    {
        kind = Kind::toggle;
        toggle.setButtonText (name);
        addAndMakeVisible (toggle);
        bAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, id, toggle);
    }
    else if (auto* ch = dynamic_cast<juce::AudioParameterChoice*> (prm))
    {
        kind = Kind::combo;
        combo.addItemList (ch->choices, 1);
        addAndMakeVisible (combo);
        addAndMakeVisible (label);
        cAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, id, combo);
    }
    else
    {
        kind = Kind::knob;
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 17);
        slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        slider.setColour (juce::Slider::textBoxBackgroundColourId, panelHi.withAlpha (0.6f));
        addAndMakeVisible (slider);
        addAndMakeVisible (label);
        sAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, id, slider);
        slider.setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
    }
}

void ParamControl::resized()
{
    auto b = getLocalBounds();
    switch (kind)
    {
        case Kind::knob:
        {
            const int h = juce::jmin (b.getHeight(), juce::jmax (90, b.getWidth() + 18));
            b = b.withSizeKeepingCentre (b.getWidth(), h);
            label.setBounds (b.removeFromTop (14));
            slider.setBounds (b);
            break;
        }
        case Kind::combo:
        {
            b = b.withSizeKeepingCentre (b.getWidth(), 46);
            label.setBounds (b.removeFromTop (14));
            combo.setBounds (b.withSizeKeepingCentre (b.getWidth() - 6, 28));
            break;
        }
        case Kind::toggle:
            toggle.setBounds (b.withSizeKeepingCentre (b.getWidth() - 6, 28));
            break;
    }
}

// ===================================================================== Section
Section::Section (GhostTuneProcessor& p, const juce::String& t, const juce::String& pid,
                  const std::vector<juce::String>& ids, const juce::String& h)
    : proc (p), title (t), powerId (pid), hint (h)
{
    if (powerId.isNotEmpty())
    {
        addAndMakeVisible (power);
        pAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, powerId, power);
        power.onClick = [this] { refreshPower(); };
    }
    for (auto& id : ids)
    {
        controls.push_back (std::make_unique<ParamControl> (p, id));
        addAndMakeVisible (*controls.back());
    }
    refreshPower();
}

void Section::refreshPower()
{
    const bool on = powerId.isEmpty() || proc.apvts.getRawParameterValue (powerId)->load() > 0.5f;
    for (auto& c : controls) c->setAlpha (on ? 1.0f : 0.4f);
}

void Section::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (b, 10.0f);
    auto top = getLocalBounds().reduced (12, 6).removeFromTop (22);
    g.setColour (textCol);
    g.setFont (font (13.0f, true));
    g.drawText (title, top, juce::Justification::centredLeft);
    if (hint.isNotEmpty())
    {
        g.setColour (dimText);
        g.setFont (font (11.0f));
        g.drawText (hint, top.withTrimmedLeft (juce::GlyphArrangement::getStringWidthInt (font (13.0f, true), title) + 14)
                              .withTrimmedRight (powerId.isNotEmpty() ? 70 : 0),
                    juce::Justification::centredLeft);
    }
}

void Section::resized()
{
    auto b = getLocalBounds().reduced (10, 6);
    auto top = b.removeFromTop (22);
    if (powerId.isNotEmpty()) power.setBounds (top.removeFromRight (64));
    b.removeFromTop (4);
    const int n = (int) controls.size();
    if (n == 0) return;
    const int maxCell = 120;
    int perRow = juce::jmax (1, juce::jmin (n, b.getWidth() / 86));
    const int rows = (n + perRow - 1) / perRow;
    perRow = (n + rows - 1) / rows;
    const int cw = juce::jmin (maxCell, b.getWidth() / perRow);
    const int rh = b.getHeight() / rows;
    for (int i = 0; i < n; ++i)
    {
        const int r = i / perRow, c = i % perRow;
        controls[(size_t) i]->setBounds (b.getX() + c * cw, b.getY() + r * rh, cw, rh);
    }
}

void ModulePage::resized()
{
    auto b = getLocalBounds().reduced (12, 8);
    float total = 0;
    for (float w : weights) total += w;
    const int gap = 10;
    const int avail = b.getHeight() - gap * ((int) sections.size() - 1);
    for (size_t i = 0; i < sections.size(); ++i)
    {
        const int h = (int) (avail * weights[i] / total);
        sections[i]->setBounds (b.removeFromTop (h));
        b.removeFromTop (gap);
    }
}

// ==================================================================== TunePage
TunePage::TunePage (GhostTuneProcessor& p) : proc (p), graph (p)
{
    addAndMakeVisible (graph);
    for (auto id : { "key", "scale", "voice", "midi" })
    {
        top.push_back (std::make_unique<ParamControl> (p, id));
        addAndMakeVisible (*top.back());
    }
    for (auto id : { "retune", "humanize", "flex", "amount", "transpose", "formant", "vibdepth", "vibrate", "mix", "output" })
    {
        knobs.push_back (std::make_unique<ParamControl> (p, id, juce::String (id) == "mix" ? "TUNE MIX" : juce::String()));
        addAndMakeVisible (*knobs.back());
    }
}

void TunePage::resized()
{
    auto b = getLocalBounds().reduced (12, 8);
    auto row = b.removeFromTop (48);
    const int widths[] = { 80, 170, 150, 140 };
    for (size_t i = 0; i < top.size(); ++i)
    {
        top[i]->setBounds (row.removeFromLeft (widths[i]));
        row.removeFromLeft (10);
    }
    b.removeFromTop (8);
    auto knobArea = b.removeFromBottom (juce::jmax (200, (int) (b.getHeight() * 0.46f)));
    graph.setBounds (b.withTrimmedBottom (8));
    auto big = knobArea.removeFromLeft (knobArea.getWidth() / 5);
    knobs[0]->setBounds (big);
    const int cols = 5, rows = 2;
    const int cw = knobArea.getWidth() / cols, rh = knobArea.getHeight() / rows;
    for (size_t i = 1; i < knobs.size(); ++i)
    {
        const int idx = (int) i - 1;
        knobs[i]->setBounds (knobArea.getX() + (idx % cols) * cw, knobArea.getY() + (idx / cols) * rh, cw, rh);
    }
}

// ================================================================= PresetsPage
PresetsPage::PresetsPage (GhostTuneProcessor& p) : proc (p)
{
    int idx = 0;
    for (auto* c : ghostpresets::categories)
    {
        auto* b = catButtons.add (new juce::TextButton (c));
        b->setClickingTogglesState (true);
        b->setRadioGroupId (1001);
        const int ci = idx++;
        b->onClick = [this, ci] { showCategory (ci); };
        addAndMakeVisible (b);
    }
    const auto& list = ghostpresets::all();
    if (juce::isPositiveAndBelow (proc.getCurrentProgram(), (int) list.size()))
        for (int i = 0; i < catButtons.size(); ++i)
            if (juce::String (ghostpresets::categories[i]) == list[(size_t) proc.getCurrentProgram()].category)
                category = i;
    catButtons[category]->setToggleState (true, juce::dontSendNotification);
    showCategory (category);
}

void PresetsPage::showCategory (int c)
{
    category = c;
    presetButtons.clear();
    presetIndex.clear();
    const auto& list = ghostpresets::all();
    for (int i = 0; i < (int) list.size(); ++i)
    {
        if (juce::String (list[(size_t) i].category) != ghostpresets::categories[c]) continue;
        auto* b = presetButtons.add (new juce::TextButton (list[(size_t) i].name));
        b->onClick = [this, i] { proc.setCurrentProgram (i); refresh(); };
        addAndMakeVisible (b);
        presetIndex.push_back (i);
    }
    refresh();
    resized();
}

void PresetsPage::refresh()
{
    for (int k = 0; k < presetButtons.size(); ++k)
        presetButtons[k]->setToggleState (presetIndex[(size_t) k] == proc.getCurrentProgram(), juce::dontSendNotification);
}

void PresetsPage::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().reduced (12, 8);
    auto right = b.withTrimmedLeft (190);
    g.setColour (panel);
    g.fillRoundedRectangle (right.toFloat(), 10.0f);
    g.setColour (dimText);
    g.setFont (font (11.5f));
    g.drawText ("Click a preset to load it. Your Key, Scale and Input Type stay as you set them. "
                "Artist names describe a vibe - set the key first!",
                right.reduced (14, 0).removeFromBottom (30), juce::Justification::centredLeft);
}

void PresetsPage::resized()
{
    auto b = getLocalBounds().reduced (12, 8);
    auto left = b.removeFromLeft (180);
    b.removeFromLeft (10);
    const int ch = juce::jmin (44, left.getHeight() / juce::jmax (1, catButtons.size()));
    for (auto* cb : catButtons) cb->setBounds (left.removeFromTop (ch).reduced (0, 3));

    auto grid = b.reduced (14, 14).withTrimmedBottom (26);
    const int cols = 3;
    const int rowsNeeded = (presetButtons.size() + cols - 1) / cols;
    const int bh = juce::jmin (52, grid.getHeight() / juce::jmax (1, rowsNeeded));
    const int bw = grid.getWidth() / cols;
    for (int k = 0; k < presetButtons.size(); ++k)
        presetButtons[k]->setBounds (juce::Rectangle<int> (grid.getX() + (k % cols) * bw, grid.getY() + (k / cols) * bh, bw, bh).reduced (4));
}

// ====================================================================== Editor
GhostTuneEditor::GhostTuneEditor (GhostTuneProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);
    tabs.setTabBarDepth (40);
    tabs.setOutline (0);
    tabs.setIndent (0);

    presetsPage = new PresetsPage (p);
    tabs.addTab ("PRESETS", bg, presetsPage, true);
    tabs.addTab ("TUNE", bg, new TunePage (p), true);

    auto page = [this] () { auto* m = new ModulePage(); modulePages.push_back (m); return m; };
    using S = Section;

    auto* voices = page();
    voices->add (std::make_unique<S> (p, "HARMONY", "", std::vector<juce::String> { "harm_mode", "harm1_int", "harm1_lvl", "harm1_pan",
                                                                                    "harm2_int", "harm2_lvl", "harm2_pan", "harm_formant" },
                                      "Extra tuned voices. Level 0 = off. +12 / -12 = octaves. Scale steps: +2 = 3rd, +4 = 5th"), 1.3f);
    voices->add (std::make_unique<S> (p, "DOUBLER", "dbl_on", std::vector<juce::String> { "dbl_mix", "dbl_detune", "dbl_width" },
                                      "Two detuned, slightly late copies left and right"));
    tabs.addTab ("VOICES", bg, voices, true);

    auto* tone = page();
    tone->add (std::make_unique<S> (p, "EQ", "eq_on", std::vector<juce::String> { "eq_hp", "eq_mud", "eq_presence", "eq_air", "eq_lp" },
                                    "Low cut, mud, presence, air, high cut"));
    tone->add (std::make_unique<S> (p, "DE-ESSER", "", std::vector<juce::String> { "deess" }, "Tames harsh S and T sounds (0 = off)"), 0.8f);
    tone->add (std::make_unique<S> (p, "COMPRESSOR", "comp_on", std::vector<juce::String> { "comp_thresh", "comp_ratio", "comp_attack", "comp_release", "comp_makeup" },
                                    "Evens out the level"));
    tabs.addTab ("TONE", bg, tone, true);

    auto* dirt = page();
    dirt->add (std::make_unique<S> (p, "SATURATION", "sat_on", std::vector<juce::String> { "sat_type", "sat_drive", "sat_mix" },
                                    "Tape = warm, Tube = rich, Fuzz = gritty, Hard Clip = blown-out (loudness auto-matched)"));
    dirt->add (std::make_unique<S> (p, "LO-FI", "lofi_on", std::vector<juce::String> { "lofi_bits", "lofi_down", "lofi_crackle", "lofi_mix" },
                                    "Bitcrush, sample-rate crunch and vinyl crackle"));
    tabs.addTab ("DIRT", bg, dirt, true);

    auto* fxp = page();
    fxp->add (std::make_unique<S> (p, "FILTER", "filt_on", std::vector<juce::String> { "filt_type", "filt_cutoff", "filt_reso", "filt_mix" },
                                   "Telephone = instant radio/phone voice"));
    fxp->add (std::make_unique<S> (p, "GLITCH", "glitch_on", std::vector<juce::String> { "glitch_mode", "glitch_rate", "glitch_chance", "glitch_mix" },
                                   "Tempo-synced stutters, chops and reverses at random"));
    fxp->add (std::make_unique<S> (p, "STEREO", "", std::vector<juce::String> { "width" }, "100 % = normal, 0 % = mono, 200 % = extra wide"), 0.8f);
    tabs.addTab ("FX", bg, fxp, true);

    auto* space = page();
    space->add (std::make_unique<S> (p, "DELAY", "delay_on", std::vector<juce::String> { "delay_time", "delay_fb", "delay_tone", "delay_ping", "delay_mix" },
                                     "Synced to your FL tempo"));
    space->add (std::make_unique<S> (p, "REVERB", "rev_on", std::vector<juce::String> { "rev_size", "rev_damp", "rev_predelay", "rev_tone", "rev_width", "rev_mix" },
                                     "Lower tone = darker"));
    tabs.addTab ("SPACE", bg, space, true);

    tabs.setCurrentTabIndex (1);
    addAndMakeVisible (tabs);

    for (auto* b : { &prevBtn, &nextBtn, &presetName }) addAndMakeVisible (b);
    auto step = [this] (int d) {
        const int n = proc.getNumPrograms();
        proc.setCurrentProgram ((proc.getCurrentProgram() + d + n) % n);
    };
    prevBtn.onClick = [step] { step (-1); };
    nextBtn.onClick = [step] { step (1); };
    presetName.onClick = [this] { tabs.setCurrentTabIndex (0); };
    linkBtn.setTooltip ("Key + scale follow whatever you set in GhostChords");
    linkAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "link", linkBtn);
    addAndMakeVisible (linkBtn);

    setResizable (true, true);
    setResizeLimits (900, 640, 1600, 1100);
    setSize (1000, 700);
    startTimerHz (12);
}

GhostTuneEditor::~GhostTuneEditor() { setLookAndFeel (nullptr); }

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
    else { noteText = "--"; centsText = ""; centsDev = 0; }

    if (proc.getCurrentProgram() != lastProgram)
    {
        lastProgram = proc.getCurrentProgram();
        const auto& list = ghostpresets::all();
        if (juce::isPositiveAndBelow (lastProgram, (int) list.size()))
            presetName.setButtonText (juce::String (list[(size_t) lastProgram].category) + "  /  " + list[(size_t) lastProgram].name);
        if (presetsPage) presetsPage->refresh();
    }
    for (auto* m : modulePages) m->refreshPower();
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
    if (linkBtn.getToggleState())
    {
        g.setColour (accent2);
        g.setFont (font (10.0f, true));
        g.drawText (proc.linkedText.isNotEmpty() ? "linked: " + proc.linkedText : "waiting for GhostChords...",
                    linkBtn.getBounds().translated (0, 21).withHeight (12), juce::Justification::centredLeft);
    }
}

void GhostTuneEditor::resized()
{
    auto b = getLocalBounds();
    auto header = b.removeFromTop (64).reduced (16, 14);
    header.removeFromLeft (270);
    header.removeFromRight (240);
    linkBtn.setBounds (header.removeFromRight (176).withSizeKeepingCentre (176, 28));
    auto nav = header.withSizeKeepingCentre (juce::jmin (420, header.getWidth()), 34);
    prevBtn.setBounds (nav.removeFromLeft (34));
    nextBtn.setBounds (nav.removeFromRight (34));
    presetName.setBounds (nav.reduced (6, 0));
    tabs.setBounds (b.reduced (4, 0).withTrimmedBottom (6));
}
