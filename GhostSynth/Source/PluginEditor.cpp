#include "PluginEditor.h"

using namespace gsui;
using juce::String;

static String shortLabel (const String& name)
{
    String s = name;
    for (auto pre : { "A ", "B ", "Env 1 ", "Env 2 ", "Env 3 ", "LFO 1 ", "LFO 2 ", "Filter ", "Reverb ", "Delay ", "Chorus ", "Dist ", "Distortion ", "Sub ", "Noise ", "Hyper ", "EQ ", "Unison " })
        if (s.startsWith (pre) && s.length() > (int) strlen (pre)) { s = s.substring ((int) strlen (pre)); break; }
    if (name.startsWith ("Mod ")) s = name.fromFirstOccurrenceOf (" ", false, false).fromFirstOccurrenceOf (" ", false, false);
    if (s == "Detune" && name.startsWith ("A")) s = "Detune";
    return s;
}

// ================================================================== param control
ParamControl::ParamControl (GhostSynthProcessor& p, const String& id, const String& lab, juce::Colour c)
{
    auto* prm = p.apvts.getParameter (id);
    jassert (prm != nullptr);
    label = lab == "-" ? String() : (lab.isNotEmpty() ? lab : shortLabel (prm->getName (40)));
    if (auto* chp = dynamic_cast<juce::AudioParameterChoice*> (prm))
    {
        kind = Kind::combo;
        combo.addItemList (chp->choices, 1);
        addAndMakeVisible (combo);
        cA = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, id, combo);
    }
    else if (dynamic_cast<juce::AudioParameterBool*> (prm))
    {
        kind = Kind::toggle;
        toggle.setButtonText (label);
        addAndMakeVisible (toggle);
        bA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, id, toggle);
    }
    else
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 15);
        slider.setColour (juce::Slider::thumbColourId, c);
        slider.setPopupDisplayEnabled (false, false, nullptr);
        addAndMakeVisible (slider);
        sA = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (p.apvts, id, slider);
        slider.setNumDecimalPlacesToDisplay (2);
        if (auto* fp = dynamic_cast<juce::AudioParameterFloat*> (prm))
        {
            const auto lab2 = fp->getLabel();
            slider.textFromValueFunction = [lab2, fp] (double v)
            {
                const auto& r = fp->range;
                if (lab2 == "Hz") return v >= 1000 ? String (v / 1000.0, 1) + " kHz" : (v < 10 ? String (v, 2) + " Hz" : String ((int) v) + " Hz");
                if (lab2 == "s") return v < 1 ? String ((int) std::round (v * 1000)) + " ms" : String (v, 2) + " s";
                if (lab2 == "dB") return String (v, 1) + " dB";
                if (lab2 == "ct") return String ((int) std::round (v)) + " ct";
                if (r.start < 0 && r.end > 0) return std::abs (v) < 0.1 && std::abs (v) > 1e-6 ? String (v * 100, 1) + " %" : String ((int) std::round (v * 100)) + " %";
                if (r.end <= 1.0f) return String ((int) std::round (v * 100)) + " %";
                return String (v, 2);
            };
            slider.updateText();
        }
    }
}

void ParamControl::paint (juce::Graphics& g)
{
    if (kind == Kind::toggle || label.isEmpty()) return;
    g.setColour (big ? textCol : dimText);
    g.setFont (font (big ? 14.0f : 10.5f, true));
    g.drawFittedText (label, getLocalBounds().removeFromTop (big ? 20 : 14), juce::Justification::centred, 1, 0.7f);
}

void ParamControl::resized()
{
    auto r = getLocalBounds();
    if (kind == Kind::toggle) { toggle.setBounds (r.withSizeKeepingCentre (r.getWidth(), std::min (28, r.getHeight()))); return; }
    if (label.isNotEmpty()) r.removeFromTop (big ? 20 : 14);
    if (kind == Kind::combo) { combo.setBounds (r.withSizeKeepingCentre (r.getWidth() - 4, std::min (28, r.getHeight()))); return; }
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, r.getWidth(), big ? 18 : 15);
    slider.setBounds (r);
}

// ================================================================== section
Section::Section (GhostSynthProcessor& p, const String& t, const String& powerId, juce::Colour c) : proc (p), title (t), colour (c)
{
    if (powerId.isNotEmpty())
    {
        power = std::make_unique<juce::ToggleButton> ("");
        power->setTooltip ("On / off");
        addAndMakeVisible (*power);
        pA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, powerId, *power);
    }
}

ParamControl* Section::add (const String& id, const String& label)
{
    controls.push_back (std::make_unique<ParamControl> (proc, id, label, colour));
    addAndMakeVisible (*controls.back());
    return controls.back().get();
}

void Section::paint (juce::Graphics& g)
{
    panelBox (g, getLocalBounds(), 10);
    auto h = getLocalBounds().reduced (10, 6).removeFromTop (20);
    if (power) h.removeFromLeft (24);
    g.setColour (colour); g.setFont (font (13.0f, true));
    g.drawText (title, h, juce::Justification::centredLeft);
    if (note.isNotEmpty())
    {
        g.setColour (dimText); g.setFont (font (11.0f));
        g.drawFittedText (note, getLocalBounds().reduced (12, 8).removeFromBottom (16), juce::Justification::centredLeft, 1, 0.8f);
    }
}

void Section::resized()
{
    auto r = getLocalBounds().reduced (8, 6);
    auto head = r.removeFromTop (22);
    if (power) power->setBounds (head.removeFromLeft (24));
    for (auto it = extras.rbegin(); it != extras.rend(); ++it) { it->first->setBounds (head.removeFromRight (it->second).reduced (0, 1)); head.removeFromRight (6); }
    r.removeFromTop (4);
    if (note.isNotEmpty()) r.removeFromBottom (18);
    if (view) { view->setBounds (r.removeFromTop (viewH)); r.removeFromTop (6); }
    const int n = (int) controls.size();
    if (n == 0) return;
    const int cols = columns > 0 ? std::min (columns, n) : n;
    const int rows = (n + cols - 1) / cols;
    const int cw = r.getWidth() / cols;
    const int ch = std::min (r.getHeight() / rows, 150);
    const int top = r.getY() + std::max (0, (r.getHeight() - ch * rows) / 3);
    for (int i = 0; i < n; ++i)
    {
        auto* c = controls[(size_t) i].get();
        auto cell = juce::Rectangle<int> (r.getX() + (i % cols) * cw, top + (i / cols) * ch, cw, ch).reduced (3, 2);
        if (c->kind == ParamControl::Kind::knob) cell = cell.withSizeKeepingCentre (std::min (cell.getWidth(), std::min (c->big ? 150 : 104, cell.getHeight() + 6)), cell.getHeight());
        else if (c->kind != ParamControl::Kind::knob) cell = cell.withSizeKeepingCentre (cell.getWidth(), std::min (cell.getHeight(), 52));
        c->setBounds (cell);
    }
}

// ================================================================== views
void WaveView::timerCallback()
{
    const float pos = proc.apvts.getRawParameterValue (osc == 0 ? "a_pos" : "b_pos")->load();
    const int t = (int) proc.apvts.getRawParameterValue (osc == 0 ? "a_table" : "b_table")->load();
    if (std::abs (pos - lastPos) > 0.001f || t != lastTable) { lastPos = pos; lastTable = t; repaint(); }
}

void WaveView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (bg.brighter (0.03f)); g.fillRoundedRectangle (b, 8);
    const auto* t = proc.tableFor (osc);
    if (t == nullptr || t->frames == 0) return;
    const float pos = proc.apvts.getRawParameterValue (osc == 0 ? "a_pos" : "b_pos")->load();
    const bool on = proc.apvts.getRawParameterValue (osc == 0 ? "a_on" : "b_on")->load() > 0.5f;
    const auto col = osc == 0 ? accent2 : accent;
    auto plot = b.reduced (12, 16);
    const int stack = std::min (t->frames, 14);
    const float dx = plot.getWidth() * 0.18f / (float) std::max (1, stack - 1), dy = plot.getHeight() * 0.32f / (float) std::max (1, stack - 1);
    const float w = plot.getWidth() * 0.8f, h = plot.getHeight() * 0.62f;
    auto drawFrame = [&] (float fpos, float ox, float oy, juce::Colour c, float thick)
    {
        juce::Path p;
        const int pts = 160;
        for (int i = 0; i <= pts; ++i)
        {
            const float ph = (float) i / pts;
            const float s = juce::jlimit (-1.2f, 1.2f, t->sample (fpos, 4, ph));
            const float x = plot.getX() + ox + ph * w, y = plot.getBottom() - h * 0.5f - oy - s * h * 0.45f;
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (c); g.strokePath (p, juce::PathStrokeType (thick));
    };
    for (int k = stack - 1; k >= 0; --k)
    {
        const float fp = stack > 1 ? (float) k / (float) (stack - 1) : 0.0f;
        drawFrame (fp, dx * (float) k, dy * (float) k, dimText.withAlpha (0.12f + 0.1f * (1.0f - fp)), 1.0f);
    }
    const float kp = pos * (float) (stack - 1);
    drawFrame (pos, dx * kp, dy * kp, on ? col : dimText, 2.2f);
    g.setColour (on ? textCol : dimText); g.setFont (font (11.5f, true));
    g.drawText (t->name, b.reduced (10, 4).removeFromTop (14), juce::Justification::left);
    g.setColour (dimText); g.setFont (font (10.5f));
    g.drawText ("position " + String ((int) std::round (pos * 100)) + "%  |  " + String (t->frames) + " frames", b.reduced (10, 4).removeFromBottom (14), juce::Justification::right);
}

void EnvView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (bg.brighter (0.03f)); g.fillRoundedRectangle (b, 8);
    const String id = "e" + String (env + 1) + "_";
    auto val = [&] (const char* s) { return proc.apvts.getRawParameterValue (id + s)->load(); };
    const float a = std::sqrt (val ("a")), d = std::sqrt (val ("d")), s = val ("s"), r = std::sqrt (val ("r"));
    const float hold = 0.6f, total = a + d + hold + r;
    auto plot = b.reduced (10, 10);
    auto X = [&] (float t) { return plot.getX() + t / total * plot.getWidth(); };
    auto Y = [&] (float v) { return plot.getBottom() - v * plot.getHeight(); };
    juce::Path p;
    p.startNewSubPath (X (0), Y (0));
    p.lineTo (X (a), Y (1));
    p.quadraticTo (X (a + d * 0.25f), Y (s + (1 - s) * 0.1f), X (a + d), Y (s));
    p.lineTo (X (a + d + hold), Y (s));
    p.quadraticTo (X (a + d + hold + r * 0.25f), Y (s * 0.1f), X (total), Y (0));
    juce::Path fill (p); fill.lineTo (X (0), Y (0)); fill.closeSubPath();
    const auto col = env == 0 ? accent2 : (env == 1 ? accent : pink);
    g.setColour (col.withAlpha (0.18f)); g.fillPath (fill);
    g.setColour (col); g.strokePath (p, juce::PathStrokeType (2.0f));
}

void LfoView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (bg.brighter (0.03f)); g.fillRoundedRectangle (b, 8);
    const String id = "l" + String (lfo + 1) + "_";
    const int shape = (int) proc.apvts.getRawParameterValue (id + "shape")->load();
    auto plot = b.reduced (10, 10);
    juce::Path p;
    const float rnd[5] = { 0.2f, 0.8f, 0.45f, 0.95f, 0.1f };
    for (int i = 0; i <= 200; ++i)
    {
        const float t = (float) i / 200.0f * 2.0f;
        const int cyc = (int) t; const float ph = t - (float) cyc;
        const float v = gs::lfoShape (shape, ph, rnd[cyc % 5], rnd[(cyc + 1) % 5]);
        const float x = plot.getX() + (float) i / 200.0f * plot.getWidth(), y = plot.getBottom() - v * plot.getHeight();
        if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
    }
    g.setColour (warm); g.strokePath (p, juce::PathStrokeType (2.0f));
}

// ================================================================== browser
Browser::Browser (GhostSynthProcessor& p) : proc (p)
{
    cats = gs::presetCategories();
    cats.add ("User");
    for (int i = 0; i < cats.size(); ++i)
    {
        auto* b = catButtons.add (new juce::TextButton (cats[i].toUpperCase()));
        b->onClick = [this, i] { cat = i; refresh(); };
        addAndMakeVisible (b);
    }
    list.setModel (this);
    list.setRowHeight (26);
    list.setColour (juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
    list.setColour (juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
    addAndMakeVisible (list);
    cat = std::max (0, cats.indexOf (proc.presetCategory));
    proc.addChangeListener (this);
    refresh();
}

Browser::~Browser() { proc.removeChangeListener (this); }

void Browser::refresh()
{
    rows.clear(); users.clear();
    if (cats[cat] == "User") users = proc.userPresets();
    else for (int i = 0; i < (int) gs::presets().size(); ++i) if (gs::presets()[(size_t) i].category == cats[cat]) rows.push_back (i);
    for (int i = 0; i < catButtons.size(); ++i) catButtons[i]->setToggleState (i == cat, juce::dontSendNotification);
    list.updateContent();
    list.repaint();
}

int Browser::getNumRows() { return cats[cat] == "User" ? std::max (1, users.size()) : (int) rows.size(); }

void Browser::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool)
{
    String name; bool current = false;
    if (cats[cat] == "User")
    {
        if (users.isEmpty()) { g.setColour (dimText); g.setFont (font (12.0f)); g.drawText ("Your saved sounds show up here (SAVE)", 8, 0, w - 8, h, juce::Justification::centredLeft); return; }
        name = users[row].getFileNameWithoutExtension();
        current = proc.presetCategory == "User" && proc.presetName == name;
    }
    else
    {
        const int idx = rows[(size_t) row];
        name = gs::presets()[(size_t) idx].name;
        current = proc.presetCategory != "User" && proc.factoryIndex == idx;
    }
    auto r = juce::Rectangle<float> (2, 1, (float) w - 4, (float) h - 2);
    if (current) { g.setColour (accent.withAlpha (0.35f)); g.fillRoundedRectangle (r, 6); }
    g.setColour (current ? textCol : textCol.withAlpha (0.85f));
    g.setFont (font (13.0f, current));
    g.drawText (name, r.reduced (8, 0), juce::Justification::centredLeft);
}

void Browser::listBoxItemClicked (int row, const juce::MouseEvent&)
{
    if (cats[cat] == "User") { if (juce::isPositiveAndBelow (row, users.size())) proc.loadUserPreset (users[row]); }
    else if (juce::isPositiveAndBelow (row, (int) rows.size())) proc.loadFactoryPreset (rows[(size_t) row]);
    list.repaint();
}

void Browser::paint (juce::Graphics& g)
{
    panelBox (g, getLocalBounds(), 10);
    g.setColour (accent2); g.setFont (font (13.0f, true));
    g.drawText ("PRESETS", getLocalBounds().reduced (12, 6).removeFromTop (20), juce::Justification::centredLeft);
}

void Browser::resized()
{
    auto r = getLocalBounds().reduced (8, 6);
    r.removeFromTop (24);
    auto left = r.removeFromLeft (132);
    const int bh = std::min (30, (left.getHeight() - 4 * (catButtons.size() - 1)) / std::max (1, catButtons.size()));
    for (auto* b : catButtons) { b->setBounds (left.removeFromTop (bh)); left.removeFromTop (4); }
    r.removeFromLeft (8);
    list.setBounds (r);
}

// ================================================================== editor
GhostSynthEditor::GhostSynthEditor (GhostSynthProcessor& p)
    : AudioProcessorEditor (&p), proc (p), keyboard (p.keyboard, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel (&lnf);
    juce::LookAndFeel::setDefaultLookAndFeel (&lnf);

    prevBtn.onClick = [this] { step (-1); };
    nextBtn.onClick = [this] { step (1); };
    presetBtn.onClick = [this] { showPage (0); };
    saveBtn.onClick = [this]
    {
        auto* w = new juce::AlertWindow ("Save preset", "Name your sound. It goes in the USER list (Documents / ptwn.ghst / GhostSynth Presets).", juce::MessageBoxIconType::NoIcon, this);
        w->addTextEditor ("name", proc.presetCategory == "User" ? proc.presetName : proc.presetName + " (mine)");
        w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w] (int r)
        {
            if (r == 1 && w->getTextEditorContents ("name").trim().isNotEmpty()) proc.saveUserPreset (w->getTextEditorContents ("name").trim());
        }), true);
    };
    for (auto* b : { &prevBtn, &nextBtn, &presetBtn, &saveBtn }) addAndMakeVisible (b);
    saveBtn.setColour (juce::TextButton::buttonColourId, gsui::accent.darker (0.35f));

    masterSlider.setSliderStyle (juce::Slider::LinearBar);
    masterSlider.setColour (juce::Slider::thumbColourId, gsui::accent2);
    masterAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, "master", masterSlider);
    masterSlider.textFromValueFunction = [] (double v) { return "MASTER  " + String (v, 1) + " dB"; };
    masterSlider.updateText();
    addAndMakeVisible (masterSlider);

    const char* names[] = { "MAIN", "OSC + FILTER", "ENV + LFO", "MOD MATRIX", "FX" };
    for (int i = 0; i < 5; ++i)
    {
        auto* b = tabButtons.add (new juce::TextButton (names[i]));
        b->onClick = [this, i] { showPage (i); };
        addAndMakeVisible (b);
    }
    buildPages();

    keyboard.setKeyWidth (22);
    keyboard.setAvailableRange (24, 108);
    keyboard.setLowestVisibleKey (36);
    keyboard.setColour (juce::MidiKeyboardComponent::whiteNoteColourId, juce::Colour (0xffe9e6f0));
    keyboard.setColour (juce::MidiKeyboardComponent::blackNoteColourId, juce::Colour (0xff1b1824));
    keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, gsui::accent.withAlpha (0.7f));
    keyboard.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, gsui::accent2.withAlpha (0.3f));
    keyboard.setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, juce::Colour (0xff8f88a3));
    keyboard.setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::transparentBlack);
    keyboard.setColour (juce::MidiKeyboardComponent::upDownButtonBackgroundColourId, gsui::panelHi);
    keyboard.setColour (juce::MidiKeyboardComponent::upDownButtonArrowColourId, gsui::textCol);
    addAndMakeVisible (keyboard);

    proc.addChangeListener (this);
    setResizable (true, true);
    setResizeLimits (1100, 760, 1900, 1300);
    setSize (1240, 840);
    showPage (0);
    refresh();
    startTimerHz (15);
}

GhostSynthEditor::~GhostSynthEditor()
{
    proc.removeChangeListener (this);
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void GhostSynthEditor::buildPages()
{
    using namespace gsui;
    auto newSection = [this] (const String& t, const String& power, juce::Colour c = gsui::accent) { auto* s = new Section (proc, t, power, c); owned.add (s); return s; };
    auto own = [this] (juce::Component* c) { owned.add (c); return c; };

    // ---------------------------------------------------------------- MAIN
    {
        auto* pg = pages.add (new Page());
        auto* browser = (Browser*) own (new Browser (proc));
        pg->addAndMakeVisible (browser);
        auto* macros = newSection ("MACROS", "", gsui::warm);
        for (int m = 1; m <= 4; ++m) { auto* k = macros->add ("macro" + String (m), proc.macroNames[m - 1]); k->big = true; macroKnobs.push_back (k); }
        pg->addAndMakeVisible (macros);
        auto* waveA = newSection ("OSC A", "a_on", gsui::accent2);
        waveA->setView (own (new WaveView (proc, 0)), 120);
        waveA->add ("a_table"); waveA->add ("a_pos"); waveA->add ("a_level");
        auto* waveB = newSection ("OSC B", "b_on", gsui::accent);
        waveB->setView (own (new WaveView (proc, 1)), 120);
        waveB->add ("b_table"); waveB->add ("b_pos"); waveB->add ("b_level");
        pg->addAndMakeVisible (waveA); pg->addAndMakeVisible (waveB);
        auto* quick = newSection ("QUICK EDIT", "");
        const std::pair<const char*, const char*> q[] = { { "flt_cutoff", "Cutoff" }, { "flt_res", "Resonance" }, { "e1_a", "Attack" }, { "e1_d", "Decay" }, { "e1_s", "Sustain" },
                                                          { "e1_r", "Release" }, { "glide", "Glide" }, { "a_detune", "Unison detune" }, { "rev_mix", "Reverb" }, { "delay_mix", "Delay" } };
        for (auto& x : q) quick->add (x.first, x.second);
        pg->addAndMakeVisible (quick);
        pg->layout = [=] (Page&, juce::Rectangle<int> r)
        {
            browser->setBounds (r.removeFromLeft (390)); r.removeFromLeft (10);
            macros->setBounds (r.removeFromTop (172)); r.removeFromTop (10);
            auto qb = r.removeFromBottom (118); r.removeFromBottom (10);
            quick->setBounds (qb);
            waveA->setBounds (r.removeFromLeft (r.getWidth() / 2 - 5)); r.removeFromLeft (10);
            waveB->setBounds (r);
        };
    }
    // ---------------------------------------------------------------- OSC + FILTER
    {
        auto* pg = pages.add (new Page());
        Section* osc[2];
        for (int o = 0; o < 2; ++o)
        {
            const String n = o == 0 ? "a" : "b";
            auto* s = newSection (o == 0 ? "OSC A" : "OSC B", n + "_on", o == 0 ? gsui::accent2 : gsui::accent);
            s->setView (own (new WaveView (proc, o)), 170);
            auto* imp = (juce::TextButton*) own (new juce::TextButton ("IMPORT WAV"));
            imp->setTooltip ("Load a WAV as a wavetable: Serum-style 2048-sample tables load frame by frame; any other sound is sliced into 64 frames");
            imp->onClick = [this, o] { importTable (o); };
            auto* tbl = (ParamControl*) own (new ParamControl (proc, n + "_table", "-", o == 0 ? gsui::accent2 : gsui::accent));
            s->addExtra (imp, 104);
            s->addExtra (tbl, 170);
            for (auto id : { "_pos", "_warp", "_warpamt", "_oct", "_semi", "_fine", "_level", "_pan", "_uni", "_detune", "_blend", "_width" }) s->add (n + id);
            s->columns = 6;
            osc[o] = s;
            pg->addAndMakeVisible (s);
        }
        auto* sub = newSection ("SUB", "sub_on", gsui::green); sub->add ("sub_shape"); sub->add ("sub_oct", "Octave"); sub->add ("sub_level");
        auto* noise = newSection ("NOISE", "noise_on", gsui::dimText); noise->add ("noise_type"); noise->add ("noise_level");
        auto* filt = newSection ("FILTER", "flt_on", gsui::warm);
        for (auto id : { "flt_type", "flt_cutoff", "flt_res", "flt_drive", "flt_key", "flt_env" }) filt->add (id);
        filt->note = "Filter Env = how much Envelope 2 opens the cutoff";
        for (auto* c : { sub, noise, filt }) pg->addAndMakeVisible (c);
        pg->layout = [=] (Page&, juce::Rectangle<int> r)
        {
            auto bottom = r.removeFromBottom (150); r.removeFromBottom (10);
            osc[0]->setBounds (r.removeFromLeft (r.getWidth() / 2 - 5)); r.removeFromLeft (10);
            osc[1]->setBounds (r);
            sub->setBounds (bottom.removeFromLeft (250)); bottom.removeFromLeft (10);
            noise->setBounds (bottom.removeFromLeft (180)); bottom.removeFromLeft (10);
            filt->setBounds (bottom);
        };
    }
    // ---------------------------------------------------------------- ENV + LFO
    {
        auto* pg = pages.add (new Page());
        Section* envs[3]; Section* lfos[2];
        const char* envNames[] = { "ENV 1  (VOLUME)", "ENV 2  (FILTER + MOD)", "ENV 3  (MOD)" };
        for (int e = 0; e < 3; ++e)
        {
            auto* s = newSection (envNames[e], "", e == 0 ? gsui::accent2 : (e == 1 ? gsui::accent : gsui::pink));
            s->setView (own (new EnvView (proc, e)), 150);
            const String id = "e" + String (e + 1) + "_";
            s->add (id + "a"); s->add (id + "d"); s->add (id + "s"); s->add (id + "r");
            envs[e] = s; pg->addAndMakeVisible (s);
        }
        for (int l = 0; l < 2; ++l)
        {
            auto* s = newSection ("LFO " + String (l + 1), "", gsui::warm);
            s->setView (own (new LfoView (proc, l)), 110);
            const String id = "l" + String (l + 1) + "_";
            s->add (id + "shape"); s->add (id + "rate"); s->add (id + "sync", "Sync"); s->add (id + "div"); s->add (id + "retrig", "Retrig");
            s->note = "Route it in the MOD MATRIX (source LFO " + String (l + 1) + ")";
            lfos[l] = s; pg->addAndMakeVisible (s);
        }
        auto* voice = newSection ("VOICE", "", gsui::green);
        voice->add ("mono", "Mono"); voice->add ("legato", "Legato"); voice->add ("glide"); voice->add ("glide_always", "Always glide");
        voice->add ("bend", "Bend range"); voice->add ("vel_sens", "Velocity");
        voice->columns = 3;
        voice->note = "808 slides: Mono + Glide. Legato = slide only when notes overlap.";
        pg->addAndMakeVisible (voice);
        pg->layout = [=] (Page&, juce::Rectangle<int> r)
        {
            auto top = r.removeFromTop (r.getHeight() / 2 - 5); r.removeFromTop (10);
            const int w = (top.getWidth() - 20) / 3;
            for (int e = 0; e < 3; ++e) { envs[e]->setBounds (top.removeFromLeft (w)); top.removeFromLeft (10); }
            const int w2 = (r.getWidth() - 20) / 3;
            lfos[0]->setBounds (r.removeFromLeft (w2)); r.removeFromLeft (10);
            lfos[1]->setBounds (r.removeFromLeft (w2)); r.removeFromLeft (10);
            voice->setBounds (r);
        };
    }
    // ---------------------------------------------------------------- MOD
    {
        auto* pg = pages.add (new Page());
        Section* halves[2];
        for (int h = 0; h < 2; ++h)
        {
            auto* s = newSection (h == 0 ? "MOD MATRIX  1 - 4" : "MOD MATRIX  5 - 8", "", gsui::pink);
            for (int i = 1 + h * 4; i <= 4 + h * 4; ++i)
            {
                const String id = "m" + String (i) + "_";
                s->add (id + "src", "Source " + String (i)); s->add (id + "amt", "Amount"); s->add (id + "dst", "Destination " + String (i));
            }
            s->columns = 3;
            halves[h] = s; pg->addAndMakeVisible (s);
        }
        auto* mac = newSection ("MACROS", "", gsui::warm);
        std::vector<ParamControl*> mk;
        for (int m = 1; m <= 4; ++m) { auto* k = mac->add ("macro" + String (m), proc.macroNames[m - 1]); mk.push_back (k); macroKnobs.push_back (k); }
        mac->note = "Pick a Macro as a source above, then send it anywhere (cutoff, position, FX...)";
        pg->addAndMakeVisible (mac);
        pg->layout = [=] (Page&, juce::Rectangle<int> r)
        {
            mac->setBounds (r.removeFromBottom (150)); r.removeFromBottom (10);
            halves[0]->setBounds (r.removeFromLeft (r.getWidth() / 2 - 5)); r.removeFromLeft (10);
            halves[1]->setBounds (r);
        };
    }
    // ---------------------------------------------------------------- FX
    {
        auto* pg = pages.add (new Page());
        auto* hyper = newSection ("HYPER  (multiband squash)", "hyper_on", gsui::pink); hyper->add ("hyper_amt", "Amount");
        hyper->note = "Makes quiet details loud. Instant hyperpop / OTT sheen.";
        auto* dist = newSection ("DISTORTION", "dist_on", gsui::warm); dist->add ("dist_type", "Type"); dist->add ("dist_drive", "Drive"); dist->add ("dist_mix", "Mix");
        auto* chorus = newSection ("CHORUS", "chorus_on", gsui::accent2); chorus->add ("chorus_rate", "Rate"); chorus->add ("chorus_depth", "Depth"); chorus->add ("chorus_mix", "Mix");
        auto* delay = newSection ("DELAY  (synced)", "delay_on", gsui::accent); delay->add ("delay_div", "Time"); delay->add ("delay_fb", "Feedback");
        delay->add ("delay_tone", "Tone"); delay->add ("delay_mix", "Mix"); delay->add ("delay_ping", "Ping-pong");
        auto* rev = newSection ("REVERB", "rev_on", gsui::green); rev->add ("rev_size", "Size"); rev->add ("rev_damp", "Damping"); rev->add ("rev_width", "Width"); rev->add ("rev_mix", "Mix");
        auto* eq = newSection ("EQ", "eq_on", gsui::dimText); eq->add ("eq_low", "Low (150 Hz)"); eq->add ("eq_high", "High (6 kHz)");
        for (auto* s : { hyper, dist, chorus, delay, rev, eq }) pg->addAndMakeVisible (s);
        pg->layout = [=] (Page&, juce::Rectangle<int> r)
        {
            auto row1 = r.removeFromTop (r.getHeight() / 2 - 5); r.removeFromTop (10);
            hyper->setBounds (row1.removeFromLeft (260)); row1.removeFromLeft (10);
            dist->setBounds (row1.removeFromLeft ((row1.getWidth() - 10) / 2)); row1.removeFromLeft (10);
            chorus->setBounds (row1);
            delay->setBounds (r.removeFromLeft ((r.getWidth() - 20) * 5 / 11)); r.removeFromLeft (10);
            rev->setBounds (r.removeFromLeft ((r.getWidth() - 10) * 2 / 3)); r.removeFromLeft (10);
            eq->setBounds (r);
        };
    }
    for (auto* pg : pages) addChildComponent (pg);
}

void GhostSynthEditor::showPage (int i)
{
    page = i;
    for (int k = 0; k < pages.size(); ++k) pages[k]->setVisible (k == i);
    for (int k = 0; k < tabButtons.size(); ++k) tabButtons[k]->setToggleState (k == i, juce::dontSendNotification);
}

void GhostSynthEditor::step (int d)
{
    const int n = (int) gs::presets().size();
    proc.loadFactoryPreset (((proc.factoryIndex + d) % n + n) % n);
}

void GhostSynthEditor::importTable (int osc)
{
    chooser = std::make_unique<juce::FileChooser> ("Pick a WAV to use as a wavetable", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.wav;*.aif;*.aiff;*.flac");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, osc] (const juce::FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (! f.existsAsFile()) return;
        String err;
        if (! proc.importWavetable (osc, f, err))
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Import failed", err);
    });
}

void GhostSynthEditor::refresh()
{
    presetBtn.setButtonText (proc.presetCategory + "  /  " + proc.presetName);
    for (size_t i = 0; i < macroKnobs.size(); ++i) macroKnobs[i]->setLabel (proc.macroNames[(int) (i % 4)]);
    repaint();
}

void GhostSynthEditor::timerCallback()
{
    meter = std::max (proc.outputPeak(), meter * 0.85f);
    repaint (headerArea);
}

void GhostSynthEditor::paint (juce::Graphics& g)
{
    g.fillAll (gsui::bg);
    g.setFont (gsui::font (24.0f, true));
    g.setColour (gsui::textCol);
    const float gw = juce::GlyphArrangement::getStringWidth (gsui::font (24.0f, true), "GHOST");
    g.drawText ("GHOST", logoArea, juce::Justification::centredLeft);
    g.setColour (gsui::accent2);
    g.drawText ("SYNTH", logoArea.withTrimmedLeft ((int) gw + 2), juce::Justification::centredLeft);
    g.setColour (gsui::dimText); g.setFont (gsui::font (10.5f, true));
    g.drawText ("by ptwn.ghst.", logoArea.translated (0, 19), juce::Justification::centredLeft);

    // voices + output meter
    auto m = headerArea;
    g.setColour (gsui::dimText); g.setFont (gsui::font (11.0f, true));
    g.drawText (String (proc.activeVoices()) + " voices", m.removeFromTop (16), juce::Justification::centredLeft);
    auto bar = m.removeFromTop (8).toFloat();
    g.setColour (gsui::panelHi); g.fillRoundedRectangle (bar, 3);
    const float db = juce::Decibels::gainToDecibels (meter, -60.0f);
    g.setColour (db > -1.0f ? juce::Colours::red : gsui::accent2);
    g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f)), 3);
}

void GhostSynthEditor::resized()
{
    auto r = getLocalBounds().reduced (14, 10);
    auto h = r.removeFromTop (56);
    logoArea = h.removeFromLeft (200).withTrimmedBottom (14);
    masterSlider.setBounds (h.removeFromRight (170).withSizeKeepingCentre (170, 30));
    h.removeFromRight (10);
    headerArea = h.removeFromRight (120).withSizeKeepingCentre (120, 28);
    h.removeFromRight (10);
    auto nav = h.withSizeKeepingCentre (std::min (560, h.getWidth()), 34);
    saveBtn.setBounds (nav.removeFromRight (80)); nav.removeFromRight (8);
    nextBtn.setBounds (nav.removeFromRight (34)); nav.removeFromRight (6);
    prevBtn.setBounds (nav.removeFromLeft (34)); nav.removeFromLeft (6);
    presetBtn.setBounds (nav);

    r.removeFromTop (6);
    auto tabs = r.removeFromTop (32);
    const int tw = 150;
    for (auto* b : tabButtons) { b->setBounds (tabs.removeFromLeft (tw)); tabs.removeFromLeft (6); }
    r.removeFromTop (10);
    keyboard.setBounds (r.removeFromBottom (86));
    keyboard.setKeyWidth ((float) keyboard.getWidth() / 50.0f);
    r.removeFromBottom (10);
    for (auto* pg : pages) pg->setBounds (r);
}
