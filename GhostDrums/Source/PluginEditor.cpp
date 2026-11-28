#include "PluginEditor.h"

using namespace gdui;
using juce::String;

// ================================================================== grid
juce::Rectangle<int> Grid::laneRow (int l) const
{
    constexpr int top = 16; // room for the bar numbers
    const float h = (float) (getHeight() - top) / gd::kLanes;
    return { 0, top + (int) (l * h), getWidth(), (int) h };
}

juce::Rectangle<float> Grid::cell (int l, int i) const
{
    const int n = proc.model().pattern.steps();
    const float x0 = (float) headerW + 8, w = ((float) getWidth() - x0) / (float) n;
    auto row = laneRow (l).toFloat();
    const float gapX = n > 32 ? 1.5f : 2.5f;
    return { x0 + i * w + gapX * 0.5f + ((i % 4 == 0) ? 0.5f : 0.0f), row.getY() + 3, w - gapX, row.getHeight() - 6 };
}

std::pair<int, int> Grid::hitCell (juce::Point<float> p) const
{
    const int n = proc.model().pattern.steps();
    for (int l = 0; l < gd::kLanes; ++l)
        if (laneRow (l).toFloat().contains (p))
            for (int i = 0; i < n; ++i)
                if (cell (l, i).expanded (1.5f, 3).contains (p)) return { l, i };
    return { -1, -1 };
}

void Grid::timerCallback()
{
    const double ph = proc.playheadBeat();
    const int s = ph < 0 ? -1 : (int) (ph / 0.25);
    if (s != playStep) { playStep = s; repaint(); }
}

void Grid::paint (juce::Graphics& g)
{
    const auto& m = proc.model();
    const int n = m.pattern.steps();
    for (int l = 0; l < gd::kLanes; ++l)
    {
        const auto row = laneRow (l);
        const auto col = gd::laneColour (l);
        const bool muted = m.mute[(size_t) l];
        // header
        auto head = row.withWidth (headerW).reduced (0, 3).toFloat();
        g.setColour (panelHi); g.fillRoundedRectangle (head, 8);
        g.setColour (col.withAlpha (muted ? 0.3f : 1.0f)); g.fillRoundedRectangle (head.withWidth (5), 2.5f);
        auto na = nameArea (l).reduced (12, 0);
        auto grip = na.removeFromLeft (12).toFloat().withSizeKeepingCentre (8, 12);
        g.setColour (dimText.withAlpha (0.7f));
        for (int r = 0; r < 3; ++r) for (int c = 0; c < 2; ++c) g.fillEllipse (grip.getX() + c * 5.0f, grip.getY() + r * 5.0f, 2.6f, 2.6f);
        g.setColour (muted ? dimText : textCol); g.setFont (font (13.5f, true));
        g.drawFittedText (gd::laneNames()[l], na.withTrimmedLeft (4), juce::Justification::centredLeft, 1, 0.7f);
        // dice + mute
        auto d = diceArea (l).toFloat();
        g.setColour (panel.brighter (0.06f)); g.fillRoundedRectangle (d, 5);
        g.setColour (col.withAlpha (0.9f));
        const auto dc = d.withSizeKeepingCentre (12, 12);
        g.drawRoundedRectangle (dc, 2.5f, 1.3f);
        g.fillEllipse (dc.getX() + 2.2f, dc.getY() + 2.2f, 2.6f, 2.6f); g.fillEllipse (dc.getCentreX() - 1.3f, dc.getCentreY() - 1.3f, 2.6f, 2.6f);
        g.fillEllipse (dc.getRight() - 4.8f, dc.getBottom() - 4.8f, 2.6f, 2.6f);
        auto mu = muteArea (l).toFloat();
        g.setColour (muted ? warm : panel.brighter (0.06f)); g.fillRoundedRectangle (mu, 5);
        g.setColour (muted ? juce::Colours::black : dimText); g.setFont (font (11.0f, true));
        g.drawText ("M", mu, juce::Justification::centred);

        // steps
        for (int i = 0; i < n; ++i)
        {
            auto c = cell (l, i);
            const auto& st = m.pattern.s[(size_t) l][(size_t) i];
            const bool beatShade = (i / 4) % 2 == 0;
            g.setColour (i == playStep ? panelHi.brighter (0.25f) : (beatShade ? panelHi : panelHi.darker (0.25f)));
            g.fillRoundedRectangle (c, 3.5f);
            if (st.on)
            {
                const float v = (float) st.vel / 127.0f;
                auto fill = col.withAlpha (muted ? 0.25f : 0.35f + 0.65f * v);
                g.setColour (fill);
                if (st.rat > 1)
                {
                    const float w = c.getWidth() / st.rat;
                    for (int k = 0; k < st.rat; ++k) g.fillRoundedRectangle (c.getX() + k * w + 0.5f, c.getY(), w - 1.0f, c.getHeight(), 2.0f);
                }
                else g.fillRoundedRectangle (c, 3.5f);
                // velocity tick
                g.setColour (juce::Colours::white.withAlpha (0.55f));
                g.fillRect (c.getX() + 2, c.getBottom() - 3 - (c.getHeight() - 6) * v, c.getWidth() - 4, 1.5f);
                if (l == gd::Bass808)
                {
                    g.setColour (juce::Colours::white);
                    g.setFont (font (juce::jlimit (8.0f, 11.0f, c.getWidth() * 0.45f), true));
                    if (st.pitch != 0) g.drawText ((st.pitch > 0 ? "+" : "") + String ((int) st.pitch), c, juce::Justification::centred);
                    if (st.glide)
                    {
                        juce::Path p; p.startNewSubPath (c.getX() + 2, c.getBottom() - 4); p.lineTo (c.getX() + c.getWidth() * 0.45f, c.getY() + 4);
                        g.strokePath (p, juce::PathStrokeType (1.6f));
                    }
                }
            }
        }
    }
    // bar numbers
    g.setColour (dimText); g.setFont (font (10.0f, true));
    for (int b = 0; b < m.pattern.bars; ++b)
    {
        auto c = cell (0, b * 16);
        g.drawText ("BAR " + String (b + 1), juce::Rectangle<float> (c.getX(), 0, 60, 14.0f), juce::Justification::left);
    }
}

void Grid::mouseMove (const juce::MouseEvent& e)
{
    for (int l = 0; l < gd::kLanes; ++l)
        if (nameArea (l).contains (e.getPosition())) { setMouseCursor (juce::MouseCursor::DraggingHandCursor); return; }
    setMouseCursor (juce::MouseCursor::NormalCursor);
}

void Grid::mouseDown (const juce::MouseEvent& e)
{
    dragLane = -1; paintMode = false; draggedOut = false;
    for (int l = 0; l < gd::kLanes; ++l)
    {
        if (nameArea (l).contains (e.getPosition())) { dragLane = l; proc.audition (l); return; }
        if (diceArea (l).contains (e.getPosition())) { proc.generateLane (l); if (onHint) onHint ("New " + gd::laneNames()[l].toLowerCase() + " pattern."); return; }
        if (muteArea (l).contains (e.getPosition())) { proc.update ([l] (auto& x) { x.mute[(size_t) l] = ! x.mute[(size_t) l]; }); return; }
    }
    const auto [l, i] = hitCell (e.position);
    if (l < 0) return;
    if (e.mods.isPopupMenu()) { stepMenu (l, i); return; }
    const bool nowOn = ! proc.model().pattern.s[(size_t) l][(size_t) i].on;
    paintMode = true; paintOn = nowOn; lastPainted = { l, i };
    proc.update ([l = l, i = i, nowOn] (auto& x)
    {
        auto& st = x.pattern.s[(size_t) l][(size_t) i];
        st = gd::Step(); st.on = nowOn; st.vel = (juce::uint8) (l == gd::Hat ? 90 : 110);
    });
    if (nowOn) proc.audition (l);
}

void Grid::mouseDrag (const juce::MouseEvent& e)
{
    if (dragLane >= 0)
    {
        if (draggedOut || e.getDistanceFromDragStart() < 5) return;
        draggedOut = true;
        const auto f = proc.makeMidiFile (1 << dragLane, false, gd::laneNames()[dragLane].toLowerCase());
        if (onHint) onHint ("Drop " + gd::laneNames()[dragLane] + " on its channel in FL (piano roll / Channel Rack). Drum notes land on C5 so samples play at their own pitch.");
        juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
        return;
    }
    if (! paintMode) return;
    const auto [l, i] = hitCell (e.position);
    if (l < 0 || l != lastPainted.first || i == lastPainted.second) return;
    lastPainted = { l, i };
    const bool on = paintOn;
    proc.update ([l = l, i = i, on] (auto& x)
    {
        auto& st = x.pattern.s[(size_t) l][(size_t) i];
        if (st.on == on) return;
        st = gd::Step(); st.on = on; st.vel = (juce::uint8) (l == gd::Hat ? 90 : 110);
    });
}

void Grid::mouseUp (const juce::MouseEvent&)
{
    if (dragLane >= 0 && ! draggedOut && onHint)
        onHint ("Drag " + gd::laneNames()[dragLane] + " by its name into FL. Click a step to add / remove, right-click a step for rolls, velocity" +
                String (dragLane == gd::Bass808 ? ", pitch and glide." : "."));
    dragLane = -1; paintMode = false;
}

void Grid::stepMenu (int l, int i)
{
    const auto& st = proc.model().pattern.s[(size_t) l][(size_t) i];
    juce::PopupMenu menu;
    menu.addSectionHeader (gd::laneNames()[l] + "  step " + String (i + 1));
    juce::PopupMenu vel;
    const std::pair<int, const char*> vels[] = { { 127, "Hard (127)" }, { 110, "Normal (110)" }, { 85, "Medium (85)" }, { 60, "Soft (60)" }, { 40, "Ghost (40)" } };
    for (auto& v : vels) vel.addItem (1000 + v.first, v.second, true, st.on && st.vel == v.first);
    menu.addSubMenu ("Velocity", vel);
    if (l != gd::Bass808)
    {
        menu.addItem (2001, "Single hit", true, st.on && st.rat == 1);
        menu.addItem (2002, "Roll x2 (32nds)", true, st.on && st.rat == 2);
        menu.addItem (2003, "Roll x3 (triplet)", true, st.on && st.rat == 3);
        menu.addItem (2004, "Roll x4 (64ths)", true, st.on && st.rat == 4);
    }
    else
    {
        const std::pair<int, const char*> ps[] = { { 0, "Root" }, { 12, "+12 (octave up)" }, { 7, "+7 (fifth)" }, { 5, "+5 (fourth)" }, { 3, "+3 (minor third)" },
                                                   { -2, "-2 (step down)" }, { -5, "-5 (fourth down)" }, { -12, "-12 (octave down)" } };
        juce::PopupMenu pitch;
        for (auto& p : ps) pitch.addItem (3100 + p.first, p.second, true, st.on && st.pitch == p.first);
        menu.addSubMenu ("Pitch", pitch);
        menu.addItem (3000, "Glide into this note", true, st.on && st.glide);
    }
    menu.addSeparator();
    menu.addItem (4000, "Clear step", st.on);
    auto& pr = proc;
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (cell (l, i).toNearestInt())),
                        [&pr, l, i] (int r)
                        {
                            if (r <= 0) return;
                            pr.update ([&] (auto& x)
                            {
                                auto& s = x.pattern.s[(size_t) l][(size_t) i];
                                if (r == 4000) { s = gd::Step(); return; }
                                if (! s.on) { s = gd::Step(); s.on = true; }
                                if (r >= 1000 && r < 2000) s.vel = (juce::uint8) (r - 1000);
                                else if (r > 2000 && r < 2010) s.rat = (juce::uint8) (r - 2000);
                                else if (r == 3000) s.glide = ! s.glide;
                                else if (r >= 3080 && r < 3120) s.pitch = (juce::int8) (r - 3100);
                            });
                        });
}

// ================================================================== editor
juce::Slider& GhostDrumsEditor::makeBar (juce::Slider& s, double lo, double hi, juce::Colour c, std::function<void (double)> fn)
{
    s.setSliderStyle (juce::Slider::LinearBar);
    s.setRange (lo, hi, 1);
    s.setColour (juce::Slider::thumbColourId, c);
    s.setTextValueSuffix (" %");
    s.onValueChange = [&s, fn] { fn (s.getValue()); };
    return s;
}

GhostDrumsEditor::GhostDrumsEditor (GhostDrumsProcessor& p) : AudioProcessorEditor (&p), proc (p), grid (p)
{
    setLookAndFeel (&lnf);
    juce::LookAndFeel::setDefaultLookAndFeel (&lnf);

    play.onClick = [this] { proc.setPlaying (! proc.isPlaying()); play.playing = proc.isPlaying(); play.repaint(); };
    addAndMakeVisible (play);
    follow.onClick = [this] { const bool v = follow.getToggleState(); proc.update ([v] (auto& x) { x.followHost = v; }); };
    follow.setVisible (! proc.isStandalone());
    addChildComponent (follow);
    link.setTooltip ("The 808 plays the root of each chord you set in GhostChords (turn on 'Send to Ghost plugins' there)");
    link.onClick = [this] { const bool v = link.getToggleState(); proc.update ([v] (auto& x) { x.link808 = v; }); };
    addAndMakeVisible (link);
    bpm.setSliderStyle (juce::Slider::IncDecButtons);
    bpm.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 50, 26);
    bpm.setRange (40, 240, 1);
    bpm.onValueChange = [this] { const double v = bpm.getValue(); proc.update ([v] (auto& x) { x.standaloneBpm = v; }); };
    if (proc.isStandalone()) addAndMakeVisible (bpm);

    kitBox.addItemList (gd::kitNames(), 1);
    kitBox.onChange = [this] { const int v = kitBox.getSelectedId() - 1; if (v >= 0) proc.update ([v] (auto& x) { x.kit = v; }); };
    capKit = std::make_unique<gdui::Captioned> ("PREVIEW KIT", kitBox); addAndMakeVisible (*capKit);

    for (int i = 0; i <= (int) gd::styles().size(); ++i)
    {
        const bool rnd = i == (int) gd::styles().size();
        auto* b = styleButtons.add (new juce::TextButton (rnd ? "SURPRISE ME" : String (gd::styles()[(size_t) i].name).toUpperCase()));
        b->setColour (juce::TextButton::buttonOnColourId, rnd ? gdui::accent : juce::Colour (gd::styles()[(size_t) i].colour).darker (0.35f));
        b->onClick = [this, i, rnd]
        {
            const int st = rnd ? juce::Random::getSystemRandom().nextInt ((int) gd::styles().size()) : i;
            proc.setStyle (st);
            if (rnd) proc.generateAll (true);
            const auto& s = gd::styles()[(size_t) st];
            hint (String (s.name) + ": " + s.blurb + ".  Try " + s.tempo + ".");
        };
        addAndMakeVisible (b);
    }

    generate.setColour (juce::TextButton::buttonColourId, gdui::accent.darker (0.3f));
    generate.onClick = [this] { proc.generateAll (true); hint ("Fresh pattern. Keep hitting GENERATE, or re-roll one lane with its dice."); };
    addAndMakeVisible (generate);

    barsBox.addItem ("1 bar", 1); barsBox.addItem ("2 bars", 2); barsBox.addItem ("4 bars", 4);
    barsBox.onChange = [this]
    {
        const int b = barsBox.getSelectedId();
        if (b <= 0) return;
        proc.update ([b] (auto& x)
        {
            const int old = x.pattern.bars;
            x.pattern.bars = b;
            if (b > old) // repeat what's there, then add variation with GENERATE if you want
                for (auto& lane : x.pattern.s)
                    for (int i = old * 16; i < b * 16; ++i) lane[(size_t) i] = lane[(size_t) (i % (old * 16))];
            for (auto& lane : x.pattern.s) for (int i = b * 16; i < gd::kMaxSteps; ++i) lane[(size_t) i] = gd::Step();
        });
    };
    capBars = std::make_unique<gdui::Captioned> ("LENGTH", barsBox); addAndMakeVisible (*capBars);

    for (int k = 0; k < 12; ++k) keyBox.addItem (juce::StringArray { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }[k], k + 1);
    keyBox.onChange = [this] { const int v = keyBox.getSelectedId() - 1; if (v >= 0) proc.update ([v] (auto& x) { x.keyRoot = v; }); };
    capKey = std::make_unique<gdui::Captioned> ("808 KEY", keyBox); addAndMakeVisible (*capKey);
    octBox.addItem ("FL sampler (C4-B4)", 1); octBox.addItem ("Mid (C3-B3)", 2); octBox.addItem ("Synth 808 (C2-B2)", 3);
    octBox.setTooltip ("Where the 808 notes land in the piano roll. FL sampler = an 808 sample tuned to C plays at its natural pitch. Synth 808 = GhostSynth / Serum 808 presets.");
    octBox.onChange = [this] { const int v = octBox.getSelectedId() - 1; if (v >= 0) proc.update ([v] (auto& x) { x.octave808 = v; }); };
    capOct = std::make_unique<gdui::Captioned> ("808 NOTES FOR", octBox); addAndMakeVisible (*capOct);

    capCx = std::make_unique<gdui::Captioned> ("COMPLEXITY", makeBar (complexity, 0, 100, gdui::accent, [this] (double v)
        { proc.update ([v] (auto& x) { x.gen.complexity = (float) v / 100.0f; gd::generate (x.pattern, x.gen); }); }));
    capRolls = std::make_unique<gdui::Captioned> ("HAT ROLLS", makeBar (rolls, 0, 100, juce::Colour (0xffffd166), [this] (double v)
        { proc.update ([v] (auto& x) { x.gen.rolls = (float) v / 100.0f; gd::genLane (x.pattern, gd::Hat, x.gen); }); }));
    capSwing = std::make_unique<gdui::Captioned> ("SWING", makeBar (swing, 0, 100, gdui::green, [this] (double v)
        { proc.update ([v] (auto& x) { x.swing = (float) v / 100.0f; }); }));
    capGlide = std::make_unique<gdui::Captioned> ("808 SLIDES", makeBar (glide, 0, 100, gdui::accent, [this] (double v)
        { proc.update ([v] (auto& x) { x.gen.glide = (float) v / 100.0f; auto o = x.gen; gd::genLane (x.pattern, gd::Bass808, o); }); }));
    capDecay = std::make_unique<gdui::Captioned> ("808 LENGTH (preview)", makeBar (decay, 0, 100, gdui::pink, [this] (double v)
        { proc.update ([v] (auto& x) { x.decay808 = (float) v / 100.0f; }); }));
    for (auto* c : { capCx.get(), capRolls.get(), capSwing.get(), capGlide.get(), capDecay.get() }) addAndMakeVisible (c);
    for (auto* s : { &complexity, &rolls, &swing, &glide, &decay }) { s->setChangeNotificationOnlyOnRelease (true); }

    grid.onHint = [this] (const String& s) { hint (s); };
    addAndMakeVisible (grid);

    dragAll = std::make_unique<gdui::DragOut> ("ALL DRUMS", gdui::green);
    dragAll->sub = "one file, GM map (FPC / drum kits)";
    dragAll->makeFile = [this] { return proc.makeMidiFile (0xff & ~(1 << gd::Bass808), true, "Drums"); };
    drag808 = std::make_unique<gdui::DragOut> ("808", gd::laneColour (gd::Bass808));
    drag808->sub = "pitched, with slides";
    drag808->makeFile = [this] { return proc.makeMidiFile (1 << gd::Bass808, false, "808"); };
    for (auto* d : { dragAll.get(), drag808.get() }) { d->onHint = [this] (const String& s) { hint (s); }; addAndMakeVisible (d); }

    saveMidi.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Pick a folder for the .mid files", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& fc)
        {
            const auto dir = fc.getResult();
            if (! dir.isDirectory()) return;
            int written = 0;
            for (int l = 0; l < gd::kLanes; ++l)
            {
                const auto src = proc.makeMidiFile (1 << l, false, gd::laneNames()[l].toLowerCase());
                if (src.copyFileTo (dir.getChildFile (src.getFileName()))) ++written;
            }
            const auto all = proc.makeMidiFile (0xff & ~(1 << gd::Bass808), true, "Drums");
            if (all.copyFileTo (dir.getChildFile (all.getFileName()))) ++written;
            hint ("Saved " + String (written) + " .mid files to " + dir.getFullPathName());
        });
    };
    addAndMakeVisible (saveMidi);

    hintText = "Pick a style, hit GENERATE, then drag each lane's NAME onto its channel in FL. Right-click steps for rolls / 808 pitch + glide.";
    proc.addChangeListener (this);
    setResizable (true, true);
    setResizeLimits (1100, 720, 1900, 1200);
    setSize (1240, 800);
    refreshAll();
    startTimerHz (10);
}

GhostDrumsEditor::~GhostDrumsEditor()
{
    proc.removeChangeListener (this);
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void GhostDrumsEditor::timerCallback()
{
    if (play.playing != proc.isPlaying()) { play.playing = proc.isPlaying(); play.repaint(); }
    repaint (bpmArea);
}

void GhostDrumsEditor::refreshAll()
{
    const auto& m = proc.model();
    follow.setToggleState (m.followHost, juce::dontSendNotification);
    link.setToggleState (m.link808, juce::dontSendNotification);
    bpm.setValue (m.standaloneBpm, juce::dontSendNotification);
    kitBox.setSelectedId (m.kit + 1, juce::dontSendNotification);
    barsBox.setSelectedId (m.pattern.bars, juce::dontSendNotification);
    keyBox.setSelectedId (m.keyRoot + 1, juce::dontSendNotification);
    keyBox.setEnabled (! proc.linkActive());
    octBox.setSelectedId (m.octave808 + 1, juce::dontSendNotification);
    complexity.setValue (m.gen.complexity * 100, juce::dontSendNotification);
    rolls.setValue (m.gen.rolls * 100, juce::dontSendNotification);
    swing.setValue (m.swing * 100, juce::dontSendNotification);
    glide.setValue (m.gen.glide * 100, juce::dontSendNotification);
    decay.setValue (m.decay808 * 100, juce::dontSendNotification);
    for (int i = 0; i < styleButtons.size() - 1; ++i) styleButtons[i]->setToggleState (i == m.gen.style, juce::dontSendNotification);
    grid.repaint();
    repaint();
}

void GhostDrumsEditor::paint (juce::Graphics& g)
{
    g.fillAll (gdui::bg);
    g.setFont (gdui::font (24.0f, true));
    g.setColour (gdui::textCol);
    const float gw = juce::GlyphArrangement::getStringWidth (gdui::font (24.0f, true), "GHOST");
    g.drawText ("GHOST", logoArea, juce::Justification::centredLeft);
    g.setColour (gdui::pink);
    g.drawText ("DRUMS", logoArea.withTrimmedLeft ((int) gw + 2), juce::Justification::centredLeft);
    g.setColour (gdui::dimText); g.setFont (gdui::font (10.5f, true));
    g.drawText ("by ptwn.ghst.", logoArea.translated (0, 19), juce::Justification::centredLeft);

    if (! proc.isStandalone())
    {
        g.setColour (gdui::textCol); g.setFont (gdui::font (13.0f, true));
        g.drawText (String (proc.currentBpm(), 0) + " BPM  (from FL)", bpmArea, juce::Justification::centredLeft);
    }
    else { g.setColour (gdui::dimText); g.setFont (gdui::font (10.5f, true)); g.drawText ("BPM", bpm.getBounds().translated (0, -15).withHeight (14), juce::Justification::left); }

    // link status
    g.setFont (gdui::font (11.0f, true));
    if (link.getToggleState())
    {
        g.setColour (proc.linkActive() ? gdui::accent2 : gdui::dimText);
        g.drawFittedText (proc.linkActive() ? "808 chords: " + proc.linkStatus() : "waiting for GhostChords...", linkArea, juce::Justification::centredLeft, 1, 0.7f);
    }

    gdui::panelBox (g, ctrlArea);
    gdui::panelBox (g, gridArea);
    gdui::panelBox (g, bottomArea);
    g.setColour (gdui::textCol); g.setFont (gdui::font (15.0f, true));
    g.drawText ("DRAG INTO FL", bottomArea.reduced (14, 6).removeFromTop (18), juce::Justification::left);
    g.setColour (gdui::accent2.withAlpha (0.9f)); g.setFont (gdui::font (12.0f));
    g.drawFittedText (hintText, hintArea, juce::Justification::centredLeft, 2, 0.85f);
}

void GhostDrumsEditor::resized()
{
    auto r = getLocalBounds().reduced (14, 10);
    const int W = r.getWidth();
    auto h = r.removeFromTop (54);
    logoArea = h.removeFromLeft (196).withTrimmedBottom (12);
    h.removeFromTop (12);
    play.setBounds (h.removeFromLeft (120).withHeight (34).translated (0, 2)); h.removeFromLeft (16);
    if (proc.isStandalone()) { bpm.setBounds (h.removeFromLeft (110).withHeight (30).translated (0, 6)); bpmArea = {}; }
    else { follow.setBounds (h.removeFromLeft (130).withHeight (32).translated (0, 4)); bpmArea = h.removeFromLeft (150).withHeight (32).translated (0, 4); }
    capKit->setBounds (h.removeFromRight (150).withTrimmedTop (-10));
    h.removeFromRight (16);
    auto lk = h.removeFromRight (300);
    link.setBounds (lk.removeFromTop (22).translated (0, -2));
    linkArea = lk.withHeight (16).translated (24, 0);

    r.removeFromTop (8);
    auto chips = r.removeFromTop (64);
    {
        const int per = 7, gap = 6, bw = (W - gap * (per - 1)) / per;
        for (int i = 0; i < styleButtons.size(); ++i)
            styleButtons[i]->setBounds (chips.getX() + (i % per) * (bw + gap), chips.getY() + (i / per) * 33, bw, 29);
    }
    r.removeFromTop (8);
    ctrlArea = r.removeFromTop (66);
    {
        auto a = ctrlArea.reduced (12, 9);
        generate.setBounds (a.removeFromLeft (150).withTrimmedTop (8)); a.removeFromLeft (14);
        capBars->setBounds (a.removeFromLeft (90)); a.removeFromLeft (12);
        const int sw = (a.getWidth() - 12 * 6 - 90 - 170) / 5;
        for (auto* c : { capCx.get(), capRolls.get(), capSwing.get(), capGlide.get(), capDecay.get() }) { c->setBounds (a.removeFromLeft (sw)); a.removeFromLeft (12); }
        capKey->setBounds (a.removeFromLeft (90)); a.removeFromLeft (12);
        capOct->setBounds (a);
    }
    r.removeFromTop (8);
    bottomArea = r.removeFromBottom (88);
    r.removeFromBottom (8);
    gridArea = r;
    grid.setBounds (gridArea.reduced (10, 8));
    {
        auto a = bottomArea.reduced (14, 6);
        a.removeFromTop (22);
        auto row = a.removeFromTop (46);
        dragAll->setBounds (row.removeFromLeft (260)); row.removeFromLeft (10);
        drag808->setBounds (row.removeFromLeft (200)); row.removeFromLeft (16);
        saveMidi.setBounds (row.removeFromRight (150).withSizeKeepingCentre (150, 32));
        row.removeFromRight (12);
        hintArea = row;
    }
}
