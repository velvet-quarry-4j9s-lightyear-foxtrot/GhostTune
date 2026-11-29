#include "PluginEditor.h"

using namespace gdbui;
using juce::String;

String gdbui::noteName (int m) { return m < 0 ? String ("-") : gdb::keyNames[m % 12] + String (m / 12); }

static juce::Colour slotColour (int s) { static const juce::uint32 c[] = { 0xffff5c7a, 0xff5ce1e6, 0xffffd166, 0xffffb547, 0xff7ee0a1, 0xffff5cd6 }; return juce::Colour (c[s % 6]); }

// ================================================================== trace
void Trace::push (const GhostDubProcessor::UiFrame* f, int n)
{
    for (int i = 0; i < n; ++i) { frames[(size_t) head] = f[i]; head = (head + 1) % (int) frames.size(); }
    // follow the singer: keep the view centred on recent pitch
    float sum = 0; int c = 0;
    for (int k = 0; k < 250; ++k) { const auto& fr = frames[(size_t) ((head - 1 - k + (int) frames.size()) % (int) frames.size())]; if (fr.midi > 0) { sum += fr.midi; ++c; } }
    if (c > 20) centre += (sum / c - centre) * 0.05f;
    repaint();
}

void Trace::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (bg.brighter (0.035f)); g.fillRoundedRectangle (b, 10);
    if ((int) proc.p ("mode") == 2) { paintHits (g, b); return; }
    const int key = (int) proc.p ("key"), scale = (int) proc.p ("scale");
    const float span = 24.0f;
    const float lo = centre - span / 2, hi = centre + span / 2;
    auto plot = b.reduced (44, 8).withTrimmedRight (-36);
    auto Y = [&] (float m) { return plot.getBottom() - (m - lo) / (hi - lo) * plot.getHeight(); };
    // key rows
    for (int m = (int) std::floor (lo); m <= (int) std::ceil (hi); ++m)
    {
        const bool inKey = gdb::inScale (m % 12, key, scale);
        const float y = Y ((float) m);
        if (y < plot.getY() - 4 || y > plot.getBottom() + 4) continue;
        g.setColour (inKey ? (m % 12 == key ? accent.withAlpha (0.25f) : line.withAlpha (0.8f)) : line.withAlpha (0.25f));
        g.fillRect (plot.getX(), y - 0.5f, plot.getWidth(), m % 12 == key ? 1.6f : 1.0f);
        if (inKey) { g.setColour (m % 12 == key ? accent : dimText); g.setFont (font (10.0f, true)); g.drawText (noteName (m), juce::Rectangle<float> (b.getX() + 4, y - 7, 38, 14), juce::Justification::centredLeft); }
    }
    const int N = (int) frames.size();
    const float dx = plot.getWidth() / (float) N;
    // output notes (blocks)
    for (int i = 0; i < N; ++i)
    {
        const auto& f = frames[(size_t) ((head + i) % N)];
        if (f.outNote < 0) continue;
        const float m = (float) (f.outNote - 12 * (int) proc.p ("octave") - (int) proc.p ("transpose"));
        g.setColour (warm.withAlpha (0.55f));
        g.fillRect (plot.getX() + i * dx, Y (m) - 4, dx + 0.5f, 8.0f);
    }
    // raw sung pitch
    juce::Path pth; bool drawing = false;
    for (int i = 0; i < N; ++i)
    {
        const auto& f = frames[(size_t) ((head + i) % N)];
        const float x = plot.getX() + i * dx;
        if (f.midi <= 0) { drawing = false; continue; }
        const float y = Y (f.midi);
        if (y < plot.getY() - 2 || y > plot.getBottom() + 2) { drawing = false; continue; }
        if (! drawing) { pth.startNewSubPath (x, y); drawing = true; } else pth.lineTo (x, y);
    }
    g.setColour (accent2); g.strokePath (pth, juce::PathStrokeType (2.0f));
    g.setColour (dimText); g.setFont (font (10.5f));
    g.drawText ((int) proc.p ("mode") == 1 ? "blue = what you sang   orange = the chord root it picked" : "blue = what you sang   orange = the note GhostDub plays", b.reduced (10, 4).removeFromTop (14), juce::Justification::right);
}

void Trace::paintHits (juce::Graphics& g, juce::Rectangle<float> b)
{
    // drum lanes: one row per pad, a dot for every hit, and the mic level underneath
    auto plot = b.reduced (12, 10);
    plot.removeFromLeft (70);
    const float rowH = plot.getHeight() / (float) (gdb::kSlots + 1);
    for (int s = 0; s < gdb::kSlots; ++s)
    {
        const float y = plot.getY() + rowH * (s + 0.5f);
        g.setColour (line.withAlpha (0.6f)); g.drawHorizontalLine ((int) y, plot.getX(), plot.getRight());
        g.setColour (slotColour (s)); g.setFont (font (11.0f, true));
        g.drawText (gdb::slotNames()[s], juce::Rectangle<float> (b.getX() + 10, y - 8, 70, 16), juce::Justification::centredLeft);
    }
    const int N = (int) frames.size();
    const float dx = plot.getWidth() / (float) N;
    juce::Path lvl; bool started = false;
    const float base = plot.getBottom(), h = rowH * 0.9f;
    for (int i = 0; i < N; ++i)
    {
        const auto& f = frames[(size_t) ((head + i) % N)];
        const float x = plot.getX() + i * dx;
        const float v = juce::jlimit (0.0f, 1.0f, (f.rmsDb + 70.0f) / 60.0f);
        if (! started) { lvl.startNewSubPath (x, base - v * h); started = true; } else lvl.lineTo (x, base - v * h);
        if (f.trigger >= 0)
        {
            const float y = plot.getY() + rowH * (f.trigger + 0.5f);
            g.setColour (slotColour (f.trigger)); g.fillEllipse (x - 6, y - 6, 12, 12);
        }
    }
    g.setColour (accent2.withAlpha (0.7f)); g.strokePath (lvl, juce::PathStrokeType (1.2f));
    g.setColour (dimText); g.setFont (font (10.5f));
    g.drawText ("hits over the last 6 seconds", b.reduced (10, 4).removeFromTop (14), juce::Justification::right);
}

// ================================================================== key wheel
void KeyWheel::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    const float r = std::min (b.getWidth(), b.getHeight()) * 0.5f - 6;
    const auto c = b.getCentre();
    const int key = (int) proc.p ("key"), scale = (int) proc.p ("scale");
    const int cur = proc.currentNote();
    const auto chord = proc.currentChord();
    for (int i = 0; i < 12; ++i)
    {
        const int pc = (i * 7) % 12; // circle of fifths
        const float a = juce::MathConstants<float>::twoPi * (float) i / 12.0f - juce::MathConstants<float>::halfPi;
        const float x = c.x + std::cos (a) * r * 0.78f, y = c.y + std::sin (a) * r * 0.78f;
        const bool inKey = gdb::inScale (pc, key, scale);
        bool lit = cur >= 0 && (cur - 12 * (int) proc.p ("octave") - (int) proc.p ("transpose") + 120) % 12 == pc;
        for (int n : chord) if (n % 12 == pc) lit = true;
        const float rr = r * 0.2f;
        g.setColour (lit ? warm : (pc == key ? accent : (inKey ? panelHi.brighter (0.2f) : panel)));
        g.fillEllipse (x - rr, y - rr, rr * 2, rr * 2);
        g.setColour (inKey ? accent.withAlpha (0.8f) : line); g.drawEllipse (x - rr, y - rr, rr * 2, rr * 2, 1.2f);
        g.setColour (lit ? juce::Colours::black : (inKey ? textCol : dimText.withAlpha (0.6f)));
        g.setFont (font (std::max (10.0f, rr * 0.75f), true));
        g.drawText (gdb::keyNames[pc], juce::Rectangle<float> (x - rr, y - rr, rr * 2, rr * 2), juce::Justification::centred);
    }
    g.setColour (textCol); g.setFont (font (15.0f, true));
    g.drawText (gdb::keyNames[key], juce::Rectangle<float> (c.x - 50, c.y - 16, 100, 18), juce::Justification::centred);
    g.setColour (dimText); g.setFont (font (10.5f, true));
    g.drawText (gdb::scales()[(size_t) scale].name, juce::Rectangle<float> (c.x - 60, c.y + 2, 120, 14), juce::Justification::centred);
}

// ================================================================== big note
void BigNote::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    panelBox (g, getLocalBounds(), 12);
    const int mode = (int) proc.p ("mode");
    const int cur = proc.currentNote();
    auto top = b.reduced (16, 10);
    g.setColour (dimText); g.setFont (font (11.0f, true));
    g.drawText (mode == 1 ? "CHORD" : "NOTE", top.removeFromTop (14), juce::Justification::left);
    if (mode == 1)
    {
        const auto ch = proc.currentChord();
        String names; for (int n : ch) names << noteName (n) << "  ";
        g.setColour (ch.empty() ? dimText : warm); g.setFont (font (ch.empty() ? 34.0f : 26.0f, true));
        g.drawFittedText (ch.empty() ? String ("sing...") : names.trim(), top.removeFromTop (top.getHeight() * 0.62f).toNearestInt(), juce::Justification::centredLeft, 1, 0.6f);
    }
    else
    {
        g.setColour (cur >= 0 ? warm : dimText); g.setFont (font (54.0f, true));
        g.drawText (cur >= 0 ? noteName (cur) : String ("sing..."), top.removeFromTop (top.getHeight() * 0.62f), juce::Justification::centredLeft);
    }
    // tuning meter: how far the raw voice is from the note it's being snapped to
    auto bar = top.removeFromTop (16).reduced (0, 4);
    g.setColour (panelHi); g.fillRoundedRectangle (bar, 4);
    g.setColour (line.brighter (0.3f)); g.fillRect (bar.getCentreX() - 1, bar.getY() - 3, 2.0f, bar.getHeight() + 6);
    if (lastMidi > 0)
    {
        const float cents = (lastMidi - std::round (lastMidi)) * 100.0f;
        const float x = bar.getCentreX() + cents / 50.0f * bar.getWidth() * 0.5f;
        g.setColour (std::abs (cents) < 15 ? green : accent2);
        g.fillEllipse (x - 6, bar.getCentreY() - 6, 12, 12);
        g.setColour (dimText); g.setFont (font (10.5f, true));
        g.drawText ("you: " + noteName ((int) std::round (lastMidi)) + "  " + (cents >= 0 ? "+" : "") + String ((int) cents) + " ct", top, juce::Justification::left);
    }
}

// ================================================================== meter
void Meter::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (panelHi); g.fillRoundedRectangle (b, 6);
    auto X = [&] (float db) { return b.getX() + juce::jlimit (0.0f, 1.0f, (db + 80.0f) / 80.0f) * b.getWidth(); };
    const float gate = proc.p ("gate");
    g.setColour (level > gate ? green : dimText.withAlpha (0.6f));
    g.fillRoundedRectangle (b.withWidth (X (level) - b.getX()), 6);
    g.setColour (warm); g.fillRect (X (gate) - 1.0f, b.getY(), 2.5f, b.getHeight());
    g.setColour (textCol); g.setFont (font (10.5f, true));
    g.drawText ("MIC  " + String (juce::roundToInt (level)) + " dB      threshold " + String (juce::roundToInt (gate)) + " dB  (drag to set)", b.reduced (8, 0), juce::Justification::centredLeft);
}

// ================================================================== trigger pad
TriggerPad::TriggerPad (GhostDubProcessor& p, int s) : proc (p), slot (s)
{
    trainBtn.onClick = [this] { proc.trainSlot (slot, 8); };
    trainBtn.setTooltip ("Click, then make this sound 8 times");
    clearBtn.onClick = [this] { proc.clearSlot (slot); repaint(); };
    note = std::make_unique<ParamControl> (p.apvts, "bb_note" + String (s), "SENDS", slotColour (s));
    note->setTextFunction ([] (double v) { return noteName ((int) std::round (v)); });
    addAndMakeVisible (trainBtn); addAndMakeVisible (clearBtn); addAndMakeVisible (*note);
}

void TriggerPad::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (3);
    const auto col = slotColour (slot);
    const bool armed = proc.armedSlot() == slot;
    g.setColour (panelHi.interpolatedWith (col, 0.1f + 0.6f * glow)); g.fillRoundedRectangle (r, 10);
    g.setColour (armed ? warm : col.withAlpha (0.6f)); g.drawRoundedRectangle (r, 10, armed ? 2.5f : 1.2f);
    g.setColour (textCol); g.setFont (font (16.0f, true));
    g.drawText (gdb::slotNames()[slot], r.reduced (12, 8).removeFromTop (20), juce::Justification::left);
    const int n = proc.trainCount (slot);
    g.setColour (armed ? warm : (glow > 0.3f ? textCol : dimText)); g.setFont (font (11.0f, true));
    g.drawText (armed ? "Make the sound now... (" + String (n) + ")" : (n == 0 ? String ("not trained (using a guess)") : String (n) + " examples"), r.reduced (12, 8).withTrimmedTop (22).removeFromTop (14), juce::Justification::left);
}

void TriggerPad::resized()
{
    auto r = getLocalBounds().reduced (14, 10);
    r.removeFromTop (40);
    auto bottom = r.removeFromBottom (28);
    trainBtn.setBounds (bottom.removeFromLeft (bottom.getWidth() / 2 - 3));
    bottom.removeFromLeft (6);
    clearBtn.setBounds (bottom);
    r.removeFromBottom (4);
    note->setBounds (r.withSizeKeepingCentre (std::min (r.getWidth(), 90), r.getHeight()));
}

// ================================================================== take roll
void TakeRoll::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (bg.brighter (0.035f)); g.fillRoundedRectangle (b, 8);
    const auto t = proc.take();
    if (t.empty())
    {
        g.setColour (dimText); g.setFont (font (12.0f));
        g.drawText (proc.isRecording() ? "Recording... sing!" : "Hit REC, perform, then drag the take into FL", b, juce::Justification::centred);
        return;
    }
    double len = 4; int lo = 127, hi = 0;
    for (auto& n : t) { len = std::max (len, n.start + n.len); lo = std::min (lo, n.note); hi = std::max (hi, n.note); }
    len = std::ceil (len / 4.0) * 4.0;
    lo -= 1; hi += 1;
    auto plot = b.reduced (8, 6);
    for (int bar = 0; bar <= (int) (len / 4); ++bar) { g.setColour (line); g.drawVerticalLine ((int) (plot.getX() + bar * 4 / len * plot.getWidth()), plot.getY(), plot.getBottom()); }
    const float rowH = plot.getHeight() / (float) (hi - lo + 1);
    for (auto& n : t)
    {
        g.setColour (warm.withAlpha (0.5f + 0.5f * n.vel / 127.0f));
        g.fillRoundedRectangle (plot.getX() + (float) (n.start / len) * plot.getWidth(), plot.getBottom() - (float) (n.note - lo + 1) * rowH,
                                std::max (2.0f, (float) (n.len / len) * plot.getWidth()), std::max (2.0f, rowH - 1), 2);
    }
}

// ================================================================== editor
GhostDubEditor::GhostDubEditor (GhostDubProcessor& p)
    : AudioProcessorEditor (&p), proc (p), meter (p), trace (p), wheel (p), bigNote (p), roll (p)
{
    setLookAndFeel (&lnf);
    juce::LookAndFeel::setDefaultLookAndFeel (&lnf);
    auto& s = proc.apvts;

    const juce::Colour modeCols[3] = { gdbui::accent2, gdbui::warm, gdbui::pink };
    for (int i = 0; i < 3; ++i)
    {
        auto* b = modeBtns.add (new juce::TextButton (gdb::modeNames[i]));
        b->setColour (juce::TextButton::buttonOnColourId, modeCols[i].darker (0.3f));
        b->onClick = [this, i] { proc.setParam ("mode", (float) i); refresh(); };
        addAndMakeVisible (b);
    }
    calibBtn.setTooltip ("Stay quiet for 2 seconds: sets the threshold just above your room noise");
    calibBtn.onClick = [this] { proc.calibrate(); hint ("Stay quiet for 2 seconds..."); };
    addAndMakeVisible (calibBtn);
    addAndMakeVisible (meter);
    recBtn.setClickingTogglesState (true);
    recBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe03a4e));
    recBtn.onClick = [this] { proc.setRecording (recBtn.getToggleState()); hint (recBtn.getToggleState() ? "Recording. Press play in FL to record in time with your beat." : "Stopped. Drag TAKE into FL's piano roll."); };
    clearTake.onClick = [this] { proc.clearTake(); roll.repaint(); };
    dragTake = std::make_unique<gdbui::DragOut> ("TAKE (MIDI)", gdbui::warm);
    dragTake->sub = "drag onto the piano roll";
    dragTake->isEnabled = [this] { return ! proc.take().empty(); };
    dragTake->makeFile = [this] { return proc.exportTake(); };
    dragTake->onHint = [this] (const String& t) { hint (t); };
    for (juce::Component* c : { (juce::Component*) &recBtn, (juce::Component*) &clearTake, (juce::Component*) dragTake.get() }) addAndMakeVisible (c);

    addAndMakeVisible (trace); addAndMakeVisible (bigNote); addAndMakeVisible (roll);

    keySec = std::make_unique<gdbui::Section> (s, "KEY", gdbui::accent);
    keySec->add ("key", "Key"); keySec->add ("scale", "Scale");
    keySec->add ("lock", "Snap to key"); keySec->add ("follow", "Follow GhostChords");
    keySec->columns = 2;
    addAndMakeVisible (*keySec);
    addAndMakeVisible (wheel);
    findKeyBtn.onClick = [this] { proc.applyKeyGuess(); hint ("Key set from what you've been singing."); };
    findKeyBtn.setColour (juce::TextButton::buttonColourId, gdbui::accent.darker (0.4f));
    addAndMakeVisible (findKeyBtn);

    notesSec = std::make_unique<gdbui::Section> (s, "NOTES", gdbui::accent2);
    notesSec->add ("range", "Voice range");
    notesSec->add ("stability", "Stability"); notesSec->add ("speed", "Speed / accuracy");
    notesSec->add ("octave", "Octave"); notesSec->add ("transpose", "Transpose"); notesSec->add ("vel_sens", "Velocity");
    notesSec->add ("bend", "Pitch bend"); notesSec->add ("bend_range", "Bend range"); notesSec->add ("legato", "Legato (glide)");
    notesSec->columns = 3;
    notesSec->note = "Stability = how far you move before it changes note. Speed = lower is faster, higher is cleaner.";
    addAndMakeVisible (*notesSec);

    chordsSec = std::make_unique<gdbui::Section> (s, "CHORDS", gdbui::warm);
    chordsSec->add ("chord_type", "Chord type"); chordsSec->add ("voicing", "Voicing"); chordsSec->add ("bass", "Bass note");
    chordsSec->add ("chord_oct", "Octave"); chordsSec->add ("strum", "Strum"); chordsSec->add ("strum_dir", "Strum dir");
    chordsSec->add ("melody_top", "Sung note on top"); chordsSec->add ("stability", "Stability"); chordsSec->add ("speed", "Speed / accuracy");
    chordsSec->columns = 3;
    addAndMakeVisible (*chordsSec);
    paletteSec = std::make_unique<gdbui::Section> (s, "CUSTOM CHORD PER SCALE DEGREE", gdbui::warm);
    for (int d = 1; d <= 7; ++d) paletteSec->add ("deg" + String (d), String (d));
    paletteSec->columns = 7;
    addChildComponent (*paletteSec);

    beatSec = std::make_unique<gdbui::Section> (s, "BEATBOX", gdbui::pink);
    beatSec->add ("bb_sens", "Sensitivity"); beatSec->add ("gate", "Threshold");
    beatSec->note = "Train each pad with your own sounds for the best accuracy.";
    addAndMakeVisible (*beatSec);
    for (int i = 0; i < gdb::kSlots; ++i) { auto* pd = pads.add (new gdbui::TriggerPad (proc, i)); addChildComponent (pd); }
    beatHelp.setText ("HOW TO TRAIN\n\n1. Click TRAIN on a pad.\n2. Make that sound 8 times (\"b\" / \"dum\" for a kick, \"pf\" / \"k\" for a snare, \"ts\" for a hat).\n"
                      "3. Do the same for each pad you want.\n\nUntrained pads use a built-in guess. Training is saved with your project, and SENDS picks the MIDI note each pad plays "
                      "(C3 = FL kick lane, 60 = C5).", juce::dontSendNotification);
    beatHelp.setFont (gdbui::font (12.5f));
    beatHelp.setColour (juce::Label::textColourId, gdbui::dimText);
    beatHelp.setJustificationType (juce::Justification::topLeft);
    addChildComponent (beatHelp);

    monitorSec = std::make_unique<gdbui::Section> (s, "HEAR IT", gdbui::green);
    monitorSec->add ("sound", "Sound"); monitorSec->add ("monitor_vol", "Volume"); monitorSec->add ("dry", "My voice");
    addAndMakeVisible (*monitorSec);
    ccSec = std::make_unique<gdbui::Section> (s, "EXPRESSION + MIDI", gdbui::accent);
    ccSec->add ("cc_expr", "Volume -> CC"); ccSec->add ("cc_expr_num", "CC #"); ccSec->add ("cc_vowel", "Vowel -> CC"); ccSec->add ("cc_vowel_num", "CC #"); ccSec->add ("midi_ch", "MIDI ch");
    ccSec->columns = 5;
    addAndMakeVisible (*ccSec);
    takeSec = std::make_unique<gdbui::Section> (s, "", gdbui::warm);
    takeSec->add ("quant", "Quantize");
    addAndMakeVisible (*takeSec);

    hintText = "Sing or hum into your mic. Set your key, pick NOTES / CHORDS / BEATBOX, hit REC, then drag the take into FL.";
    proc.addChangeListener (this);
    setResizable (true, true);
    setResizeLimits (1150, 760, 1900, 1300);
    setSize (1280, 820);
    refresh();
    startTimerHz (30);
}

GhostDubEditor::~GhostDubEditor()
{
    proc.removeChangeListener (this);
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void GhostDubEditor::refresh()
{
    const int m = (int) proc.p ("mode");
    for (int i = 0; i < 3; ++i) modeBtns[i]->setToggleState (i == m, juce::dontSendNotification);
    recBtn.setToggleState (proc.isRecording(), juce::dontSendNotification);
    if (m != mode)
    {
        mode = m;
        notesSec->setVisible (m == 0);
        chordsSec->setVisible (m == 1);
        beatSec->setVisible (m == 2);
        beatHelp.setVisible (m == 2);
        bigNote.setVisible (m != 2);
        for (auto* pd : pads) pd->setVisible (m == 2);
        resized();
    }
    const bool pal = m == 1 && (int) proc.p ("chord_type") == 8;
    if (pal != paletteSec->isVisible()) { paletteSec->setVisible (pal); resized(); }
    roll.repaint(); wheel.repaint();
    repaint();
}

void GhostDubEditor::timerCallback()
{
    GhostDubProcessor::UiFrame buf[512];
    int n = proc.readUiFrames (buf, 512);
    for (int guard = 0; n == 512 && guard < 16; ++guard) { trace.push (buf, n); n = proc.readUiFrames (buf, 512); } // catch up after a stall
    if (n > 0)
    {
        trace.push (buf, n);
        for (int i = n - 1; i >= 0; --i) if (buf[i].midi > 0) { bigNote.lastMidi = buf[i].midi; break; }
        if (buf[n - 1].midi <= 0 && buf[n - 1].outNote < 0) bigNote.lastMidi = -1;
    }
    meter.level = proc.inputDb(); meter.repaint();
    bigNote.repaint(); wheel.repaint();
    const int lt = proc.lastTrigger();
    for (int i = 0; i < pads.size(); ++i)
    {
        bool hit = false;
        for (int k = 0; k < n; ++k) if (buf[k].trigger == i) hit = true;
        pads[i]->glow = hit ? 1.0f : pads[i]->glow * 0.85f;
        pads[i]->repaint();
    }
    juce::ignoreUnused (lt);
    if ((int) proc.p ("mode") != mode || paletteSec->isVisible() != (mode == 1 && (int) proc.p ("chord_type") == 8)) refresh();
    if (proc.isRecording()) roll.repaint();
    repaint (guessArea);
}

void GhostDubEditor::paint (juce::Graphics& g)
{
    g.fillAll (gdbui::bg);
    g.setFont (gdbui::font (24.0f, true));
    g.setColour (gdbui::textCol);
    const float gw = juce::GlyphArrangement::getStringWidth (gdbui::font (24.0f, true), "GHOST");
    g.drawText ("GHOST", logoArea, juce::Justification::centredLeft);
    g.setColour (gdbui::accent2);
    g.drawText ("DUB", logoArea.withTrimmedLeft ((int) gw + 2), juce::Justification::centredLeft);
    g.setColour (gdbui::dimText); g.setFont (gdbui::font (10.5f, true));
    g.drawText ("voice to MIDI  |  by ptwn.ghst.", logoArea.translated (0, 19), juce::Justification::centredLeft);

    // key guess
    const auto kg = proc.keyGuess();
    auto ga = guessArea.withTrimmedRight (78);
    g.setColour (gdbui::dimText); g.setFont (gdbui::font (10.5f, true));
    g.drawText ("KEY FINDER", ga.removeFromTop (14), juce::Justification::left);
    g.setColour (proc.keySeconds() > 4 ? gdbui::textCol : gdbui::dimText); g.setFont (gdbui::font (13.0f, true));
    g.drawFittedText (proc.keySeconds() > 4 ? "Sounds like " + gdb::keyNames[kg.key] + (kg.minor ? " minor" : " major") + "  (" + String ((int) (kg.confidence * 100)) + "%)"
                                            : String ("Sing a few lines and it guesses your key"), ga, juce::Justification::centredLeft, 2, 0.8f);
    if (proc.p ("follow") > 0.5f) { g.setColour (gdbui::accent2); g.setFont (gdbui::font (10.5f, true)); g.drawText ("linked: " + proc.linkText(), keySec->getBounds().translated (0, keySec->getHeight() + 2).withHeight (14), juce::Justification::left); }

    gdbui::panelBox (g, bottomArea, 12);
    g.setColour (gdbui::warm); g.setFont (gdbui::font (13.0f, true));
    g.drawText ("TAKE", bottomArea.reduced (12, 8).removeFromTop (16), juce::Justification::left);
    if (proc.isCalibrating()) { g.setColour (gdbui::warm); g.setFont (gdbui::font (12.0f, true)); g.drawText ("listening to the room...", calibBtn.getBounds().translated (0, 34), juce::Justification::centred); }
    g.setColour (gdbui::accent2.withAlpha (0.9f)); g.setFont (gdbui::font (12.0f));
    g.drawFittedText (hintText, hintArea, juce::Justification::centredLeft, 1, 0.85f);
}

void GhostDubEditor::resized()
{
    auto r = getLocalBounds().reduced (14, 10);
    auto h = r.removeFromTop (54);
    logoArea = h.removeFromLeft (220).withTrimmedBottom (12);
    auto modes = h.removeFromLeft (420).withSizeKeepingCentre (420, 38);
    for (auto* b : modeBtns) { b->setBounds (modes.removeFromLeft (136)); modes.removeFromLeft (6); }
    h.removeFromLeft (16);
    calibBtn.setBounds (h.removeFromRight (170).withSizeKeepingCentre (170, 32));
    h.removeFromRight (10);
    meter.setBounds (h.withSizeKeepingCentre (h.getWidth(), 26));
    r.removeFromTop (8);
    hintArea = r.removeFromBottom (18);
    r.removeFromBottom (6);
    bottomArea = r.removeFromBottom (176);
    r.removeFromBottom (8);

    leftArea = r.removeFromLeft (290);
    r.removeFromLeft (10);
    rightArea = r.removeFromRight (380);
    r.removeFromRight (10);
    centreArea = r;

    auto l = leftArea;
    guessArea = l.removeFromBottom (44);
    findKeyBtn.setBounds (guessArea.withLeft (guessArea.getRight() - 70).withSizeKeepingCentre (70, 28));
    l.removeFromBottom (18);
    keySec->setBounds (l.removeFromTop (128));
    l.removeFromTop (6);
    wheel.setBounds (l);

    auto c = centreArea;
    if (mode == 2)
    {
        auto padArea = c.removeFromTop (c.getHeight() / 2 + 40);
        const int pw = padArea.getWidth() / 3, ph = padArea.getHeight() / 2;
        for (int i = 0; i < pads.size(); ++i) pads[i]->setBounds (padArea.getX() + (i % 3) * pw, padArea.getY() + (i / 3) * ph, pw, ph);
        c.removeFromTop (8);
    }
    else { bigNote.setBounds (c.removeFromTop (150)); c.removeFromTop (8); }
    trace.setBounds (c);

    auto rr = rightArea;
    monitorSec->setBounds (rr.removeFromBottom (120)); rr.removeFromBottom (8);
    notesSec->setBounds (rr); chordsSec->setBounds (rr);
    beatSec->setBounds (rr.withHeight (170));
    beatHelp.setBounds (rr.withTrimmedTop (180).reduced (6, 0));
    if (mode == 1 && paletteSec->isVisible())
    {
        chordsSec->setBounds (rr.removeFromTop (rr.getHeight() - 110));
        rr.removeFromTop (8);
        paletteSec->setBounds (rr);
    }

    auto b = bottomArea.reduced (12, 8);
    b.removeFromTop (20);
    auto ctrls = b.removeFromRight (560);
    b.removeFromRight (10);
    roll.setBounds (b);
    auto row = ctrls.removeFromTop (46);
    recBtn.setBounds (row.removeFromLeft (80).withSizeKeepingCentre (80, 38)); row.removeFromLeft (8);
    dragTake->setBounds (row.removeFromLeft (200)); row.removeFromLeft (8);
    clearTake.setBounds (row.removeFromLeft (80).withSizeKeepingCentre (80, 32)); row.removeFromLeft (8);
    takeSec->setBounds (row.withTrimmedTop (-6));
    ctrls.removeFromTop (8);
    ccSec->setBounds (ctrls);
}
