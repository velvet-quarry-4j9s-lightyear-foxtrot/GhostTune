#include "AssistTab.h"
#include "Link.h"

using namespace juce;
using namespace gmui;

namespace
{
GhostMixProcessor* findMaster()
{
    for (auto* o : gm::Link::get().instances()) if (o->isMasterRole()) return o;
    return nullptr;
}
void styleTeal (TextButton& b, bool strong = false)
{
    b.setColour (TextButton::buttonColourId, strong ? teal : tealDark);
    b.setColour (TextButton::textColourOffId, strong ? Colour (0xff06191a) : teal);
    b.setColour (TextButton::textColourOnId, Colour (0xff06191a));
}
void card (Graphics& g, Rectangle<int> r, const String& title, const String& sub = {})
{
    g.setColour (panel); g.fillRoundedRectangle (r.toFloat(), 10);
    g.setColour (teal.withAlpha (0.28f)); g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 10, 1);
    auto h = r.reduced (14, 8).removeFromTop (18);
    g.setColour (teal); g.setFont (font (12.0f, true));
    g.drawText (title, h, Justification::centredLeft);
    if (sub.isNotEmpty())
    {
        g.setColour (dimText); g.setFont (font (10.5f));
        g.drawText (sub, h.withTrimmedLeft (GlyphArrangement::getStringWidthInt (font (12.0f, true), title) + 10), Justification::centredLeft);
    }
}
float xLog (float f, Rectangle<float> r, float lo = 25, float hi = 16000) { return r.getX() + std::log (f / lo) / std::log (hi / lo) * r.getWidth(); }
const char* monNames[5] = { "PHONE", "EARBUDS", "CAR", "CLUB", "MONO" };
} // namespace

// ================================================================== fix curve
void FixCurve::paint (Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (bg.withAlpha (0.6f)); g.fillRoundedRectangle (b, 8);
    auto plot = b.reduced (30, 10).withTrimmedBottom (10);
    const double sr = proc.getSampleRateSafe();
    gm::Biquad bands[3];
    const bool on = proc.getParamValue ("a_on") > 0.5f;
    for (int k = 0; k < 3; ++k)
    {
        const String n = "a" + String (k + 1);
        bands[k].set (gm::Biquad::Type::bell, sr, std::min ((double) proc.getParamValue (n + "_f"), sr * 0.45), proc.getParamValue (n + "_q"), proc.getParamValue (n + "_g"));
    }
    auto yOf = [&] (double db) { return plot.getCentreY() - (float) (db / 12.0) * plot.getHeight() / 2; };
    g.setFont (font (9.5f));
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
    {
        const float x = xLog (f, plot, 20, 20000);
        g.setColour (line); g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
        g.setColour (dimText); g.drawText (f >= 1000 ? String ((int) (f / 1000)) + "k" : String ((int) f), Rectangle<float> (x - 15, plot.getBottom() + 1, 30, 10), Justification::centred);
    }
    for (int db : { -6, 0, 6 })
    {
        g.setColour (db == 0 ? line.brighter (0.3f) : line); g.drawHorizontalLine ((int) yOf (db), plot.getX(), plot.getRight());
        g.setColour (dimText); g.drawText ((db > 0 ? "+" : "") + String (db), Rectangle<float> (b.getX() + 2, yOf (db) - 6, 24, 12), Justification::centredRight);
    }
    Path p;
    for (int i = 0; i <= (int) plot.getWidth(); ++i)
    {
        const double f = 20.0 * std::pow (1000.0, i / plot.getWidth());
        double m = 1; for (auto& bq : bands) m *= bq.magnitude (f, sr);
        const float y = jlimit (plot.getY(), plot.getBottom(), yOf (20.0 * std::log10 (m)));
        if (i == 0) p.startNewSubPath (plot.getX(), y); else p.lineTo (plot.getX() + i, y);
    }
    g.setColour ((on ? teal : dimText).withAlpha (0.9f)); g.strokePath (p, PathStrokeType (2.0f));
    for (int k = 0; k < 3; ++k)
    {
        const String n = "a" + String (k + 1);
        const float gdb = proc.getParamValue (n + "_g");
        if (gdb == 0) continue;
        const float x = xLog (proc.getParamValue (n + "_f"), plot, 20, 20000), y = yOf (gdb);
        g.setColour (on ? teal : dimText); g.fillEllipse (x - 5, y - 5, 10, 10);
        g.setColour (bg); g.setFont (font (8.5f, true)); g.drawText (String (k + 1), Rectangle<float> (x - 5, y - 5, 10, 10), Justification::centred);
    }
    if (! on) { g.setColour (dimText); g.setFont (font (11.0f, true)); g.drawText ("ASSIST FIXES OFF (bypassed)", plot, Justification::centredTop); }
}

// ================================================================== this track's view
TrackAssistView::TrackAssistView (GhostMixProcessor& p)
    : proc (p), fixesOn (p, "a_on", "ASSIST fixes on"), allow (p, "a_allow", "Let ASSIST change this track"), duckSrc (p, "duck_src", "Duck to"), curve (p)
{
    addAndMakeVisible (fixesOn); addAndMakeVisible (allow); addAndMakeVisible (duckSrc); addAndMakeVisible (curve);
    for (int k = 1; k <= 3; ++k)
        for (auto [suf, lbl] : { std::pair<const char*, const char*> { "_f", "Freq" }, { "_g", "Gain" }, { "_q", "Q" } })
        {
            knobs.push_back (std::make_unique<ParamControl> (p, "a" + String (k) + suf, "Fix " + String (k) + " " + lbl));
            addAndMakeVisible (*knobs.back());
        }
    styleTeal (clearFixes);
    clearFixes.onClick = [this] { for (int k = 1; k <= 3; ++k) proc.setParamValue (("a" + String (k) + "_g").toRawUTF8(), 0); };
    addAndMakeVisible (clearFixes);
    startTimerHz (4);
    timerCallback();
}

void TrackAssistView::timerCallback()
{
    auto* m = findMaster();
    const int n = (int) gm::Link::get().instances().size();
    String t;
    if (proc.isMasterRole()) t = "This is your master GhostMix: it runs the Mix Doctor for all " + String (n) + " linked GhostMix.";
    else if (m == nullptr) t = "No master GhostMix found. Put GhostMix on FL's Master track and pick the Master preset: its ASSIST tab analyzes every track.";
    else t = "Linked to the master GhostMix (" + String (n) + " GhostMix in this project). Press ANALYZE in the master's ASSIST tab.";
    if (proc.getParamValue ("duck_on") > 0.5f && proc.getParamValue ("duck_src") > 0.5f)
        t << (proc.duckSourceSlot.load() >= 0 ? "  Linked duck: following the Kick." : "  Linked duck is on, but no GhostMix is set to Kick.");
    StringArray d;
    if (m != nullptr)
    {
        const auto rep = m->assist().getReport();
        for (auto& p : rep.proposals)
            if (p.slot == proc.getLinkIndex())
                d.add ((p.applied ? "[APPLIED] " : (p.selected ? "[SUGGESTED] " : "[OPTIONAL] ")) + p.title);
        for (auto& note : rep.notes) if (note.startsWith (proc.getTrackName() + " ")) d.add (note);
        if (d.isEmpty() && m->assist().phase.load() == gm::AssistSession::done) d.add ("Nothing to change on this track in the last analysis.");
    }
    if (d.isEmpty()) d.add ("No analysis yet.");
    if (t != linkText || d != diagnosis) { linkText = t; diagnosis = d; repaint(); }
}

void TrackAssistView::paint (Graphics& g)
{
    card (g, headArea, "ASSIST ON THIS TRACK", proc.getTrackName());
    g.setColour (textCol); g.setFont (font (12.5f));
    g.drawFittedText (linkText, headArea.reduced (14, 0).withTrimmedTop (30).removeFromTop (34), Justification::topLeft, 2);
    card (g, bandArea, "FIXES ASSIST MADE", "separate from your preset EQ; Reset puts them back to flat");
    card (g, diagArea, "LAST DIAGNOSIS");
    g.setFont (font (12.0f));
    auto r = diagArea.reduced (14, 0).withTrimmedTop (32);
    for (auto& s : diagnosis)
    {
        g.setColour (s.startsWith ("[APPLIED]") ? teal : (s.startsWith ("[SUGGESTED]") ? textCol : dimText));
        const int h = s.length() > 70 ? 34 : 18;
        g.drawFittedText (s, r.removeFromTop (h), Justification::topLeft, 2);
        r.removeFromTop (4);
        if (r.getHeight() < 18) break;
    }
}

void TrackAssistView::resized()
{
    auto b = getLocalBounds();
    headArea = b.removeFromTop (110);
    auto ctl = headArea.reduced (14, 0).withTrimmedTop (68).removeFromTop (34);
    fixesOn.setBounds (ctl.removeFromLeft (190)); ctl.removeFromLeft (10);
    allow.setBounds (ctl.removeFromLeft (260)); ctl.removeFromLeft (10);
    duckSrc.setBounds (ctl.removeFromRight (230).withTrimmedTop (-12));
    b.removeFromTop (10);
    diagArea = b.removeFromRight (jmax (300, b.getWidth() / 3));
    b.removeFromRight (10);
    bandArea = b;
    auto in = bandArea.reduced (14, 0).withTrimmedTop (32).withTrimmedBottom (12);
    clearFixes.setBounds (bandArea.getRight() - 130, bandArea.getY() + 6, 116, 24);
    curve.setBounds (in.removeFromTop (jmax (90, in.getHeight() - 150)));
    in.removeFromTop (8);
    const int colW = in.getWidth() / 3;
    for (int k = 0; k < 3; ++k)
    {
        auto col = in.removeFromLeft (colW).reduced (4, 0);
        const int w = col.getWidth() / 3;
        for (int j = 0; j < 3; ++j) knobs[(size_t) (k * 3 + j)]->setBounds (col.removeFromLeft (w));
    }
}

// ================================================================== the tab
AssistTab::AssistTab (GhostMixProcessor& p) : proc (p), trackView (p)
{
    addChildComponent (trackView);
    for (auto* b : { &viewDoctor, &viewFixes }) { styleTeal (*b); addChildComponent (*b); }
    viewDoctor.onClick = [this] { showMyFixes = false; resized(); repaint(); };
    viewFixes.onClick = [this] { showMyFixes = true; resized(); repaint(); };
    for (int i = 0; i < 3; ++i)
    {
        styleTeal (refButtons[i]); refButtons[i].onClick = [this, i] { pickReference (i); }; addChildComponent (refButtons[i]);
        refClear[i].setButtonText ("X"); styleTeal (refClear[i]); refClear[i].onClick = [this, i] { proc.assist().clearReference (i); }; addChildComponent (refClear[i]);
    }
    styleTeal (analyze, true); analyze.onClick = [this] { proc.assist().startAnalyze (length.getSelectedId() == 1 ? 8.0 : length.getSelectedId() == 3 ? 20.0 : 12.0); };
    styleTeal (cancel); cancel.onClick = [this] { proc.assist().cancelAnalyze(); };
    length.addItem ("8 s", 1); length.addItem ("12 s", 2); length.addItem ("20 s", 3); length.setSelectedId (2, dontSendNotification);
    styleTeal (apply, true);
    apply.onClick = [this] { proc.assist().applySelected(); };
    for (auto* b : { &undo, &beforeAfter, &selAll, &selNone, &scan }) styleTeal (*b);
    undo.onClick = [this] { proc.assist().undo(); };
    beforeAfter.onClick = [this] { proc.assist().toggleBeforeAfter(); };
    selAll.onClick = [this] { for (int i = 0; i < (int) report.proposals.size(); ++i) proc.assist().setSelected (i, true); shownReport = -1; };
    selNone.onClick = [this] { for (int i = 0; i < (int) report.proposals.size(); ++i) proc.assist().setSelected (i, false); shownReport = -1; };
    for (int i = 0; i < 5; ++i)
    {
        mon[i].setButtonText (monNames[i]); styleTeal (mon[i]);
        mon[i].onClick = [this, i] { proc.setMonitor (proc.monitorMode.load() == i + 1 ? 0 : i + 1); };
        addChildComponent (mon[i]);
    }
    scan.onClick = [this]
    {
        if (proc.scanOn.load()) proc.scanOn.store (false);
        else { proc.startScan(); energyText = "Scanning: play the whole song from the start."; }
    };
    for (auto* c : std::initializer_list<Component*> { &analyze, &cancel, &length, &apply, &undo, &beforeAfter, &selAll, &selNone, &scan, &list }) addChildComponent (*c);
    list.setRowHeight (60);
    list.setColour (ListBox::backgroundColourId, Colours::transparentBlack);
    list.setOutlineThickness (0);
    startTimerHz (10);
    timerCallback();
}

AssistTab::~AssistTab() { proc.setMonitor (0); }

void AssistTab::pickReference (int slot)
{
    chooser = std::make_unique<FileChooser> ("Pick a reference song (a finished song that sounds how you want yours to)", File(),
                                             "*.wav;*.mp3;*.flac;*.aif;*.aiff;*.ogg;*.m4a");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this, slot] (const FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (f.existsAsFile()) proc.assist().loadReference (slot, f);
    });
}

void AssistTab::filesDropped (const StringArray& files, int, int)
{
    int slot = 0;
    auto r = proc.assist().getReferences();
    for (auto& f : files)
    {
        while (slot < 3 && r[(size_t) slot].ok) ++slot;
        if (slot >= 3) slot = 2;
        proc.assist().loadReference (slot, File (f));
        r[(size_t) slot].ok = true;
    }
}

void AssistTab::timerCallback()
{
    const bool master = proc.isMasterRole();
    if (master != wasMaster) { wasMaster = master; resized(); repaint(); }
    if (! master) return;
    auto& s = proc.assist();
    const int ph = s.phase.load();
    const bool busy = ph == gm::AssistSession::waiting || ph == gm::AssistSession::recording || ph == gm::AssistSession::analysing;
    analyze.setEnabled (! busy); cancel.setVisible (busy && ! showMyFixes); length.setEnabled (! busy);
    analyze.setButtonText (ph == gm::AssistSession::done ? "ANALYZE AGAIN" : "ANALYZE");
    const String st = s.getStatus();
    if (st != status) { status = st; repaint (analyzeArea); }
    repaint (progressArea);
    if (s.reportVersion.load() != shownReport)
    {
        shownReport = s.reportVersion.load();
        report = s.getReport();
        list.updateContent(); list.repaint();
        repaint();
    }
    if (s.refsVersion.load() != shownRefs || s.refLoading.load() >= 0)
    {
        shownRefs = s.refsVersion.load();
        refs = s.getReferences();
        for (int i = 0; i < 3; ++i)
        {
            const bool loading = s.refLoading.load() == i;
            refButtons[i].setButtonText (loading ? "Analysing..." : refs[(size_t) i].ok ? refs[(size_t) i].name + "   (" + String (refs[(size_t) i].f.lufs, 1) + " LUFS)" : "+  Load reference song " + String (i + 1));
            refClear[i].setVisible (refs[(size_t) i].ok && ! showMyFixes);
        }
    }
    int sel = 0, unapplied = 0;
    for (auto& p : report.proposals) { if (p.selected && ! p.applied) ++sel; if (! p.applied) ++unapplied; }
    apply.setEnabled (sel > 0 && ! busy);
    apply.setButtonText (sel > 0 ? "APPLY " + String (sel) + " SELECTED" : "APPLY SELECTED");
    undo.setEnabled (s.canUndo());
    beforeAfter.setEnabled (s.canUndo());
    beforeAfter.setButtonText (s.isShowingBefore() ? "HEARING: BEFORE" : "HEARING: AFTER");
    styleTeal (beforeAfter, s.isShowingBefore());
    const int m = proc.monitorMode.load();
    for (int i = 0; i < 5; ++i) styleTeal (mon[i], m == i + 1);
    // energy scan
    scan.setButtonText (proc.scanOn.load() ? "STOP SCAN" : "SCAN SONG");
    styleTeal (scan, proc.scanOn.load());
    const int c = proc.scanCount.load();
    if (c != (int) energy.size())
    {
        energy.assign (proc.scanVals, proc.scanVals + c);
        if (! proc.scanOn.load() && c > 0) energyText = gm::assist::energyMap (energy).text;
        repaint (energyArea);
    }
    else if (! proc.scanOn.load() && c > 0 && energyText.startsWith ("Scanning")) { energyText = gm::assist::energyMap (energy).text; repaint (energyArea); }
    (void) unapplied;
}

void AssistTab::paint (Graphics& g)
{
    g.fillAll (bg);
    // teal stripe so the tab is obviously its own thing
    g.setGradientFill (ColourGradient (teal.withAlpha (0.18f), 0, 0, Colours::transparentBlack, 0, 60, false));
    g.fillRect (getLocalBounds().removeFromTop (60));
    auto top = getLocalBounds().reduced (12, 0).removeFromTop (40);
    g.setColour (teal); g.setFont (font (16.0f, true));
    g.drawText (proc.isMasterRole() && ! showMyFixes ? "ASSIST  /  MIX DOCTOR" : "ASSIST", top.removeFromLeft (260), Justification::centredLeft);
    g.setColour (dimText); g.setFont (font (11.0f));
    g.drawText (proc.isMasterRole() ? "analyzes every GhostMix in your project and sets their knobs when you press APPLY"
                                    : "the master GhostMix's ASSIST tab sets these for you",
                top, Justification::centredLeft);
    if (! proc.isMasterRole() || showMyFixes) return;

    // references
    card (g, refArea, "REFERENCES", "drop up to 3 songs here");
    g.setColour (dimText); g.setFont (font (10.5f));
    g.drawFittedText (refs.empty() || std::none_of (refs.begin(), refs.end(), [] (auto& r) { return r.ok; })
                          ? "No references: ASSIST compares with a built-in rap / trap balance."
                          : "Your mix gets compared with the average of these songs.",
                      refArea.reduced (14, 0).removeFromBottom (24), Justification::centredLeft, 1);
    // analyze
    card (g, analyzeArea, "ANALYZE", String (proc.assist().linkedCount.load() > 0 ? proc.assist().linkedCount.load() : (int) gm::Link::get().instances().size()) + " GhostMix linked");
    g.setColour (textCol); g.setFont (font (11.5f));
    g.drawFittedText (status.isNotEmpty() ? status : "Press ANALYZE, then play your song's hook. ASSIST listens to every track at once.",
                      analyzeArea.reduced (14, 0).removeFromBottom (36), Justification::topLeft, 2);
    g.setColour (bg); g.fillRoundedRectangle (progressArea.toFloat(), 4);
    const float pr = proc.assist().progress.load();
    g.setColour (teal); g.fillRoundedRectangle (progressArea.toFloat().withWidth (progressArea.getWidth() * jlimit (0.0f, 1.0f, pr)), 4);
    g.setColour (dimText); g.setFont (font (10.0f)); g.drawText ("Loop", length.getBounds().translated (-40, 0).withWidth (36), Justification::centredRight);
    // scores
    card (g, scoreArea, "SCORES", report.targetName.isNotEmpty() ? "vs " + report.targetName : String());
    auto sr = scoreArea.reduced (14, 0).withTrimmedTop (32);
    if (report.scores.empty()) { g.setColour (dimText); g.setFont (font (11.5f)); g.drawText ("Scores show up after the first analysis.", sr.removeFromTop (20), Justification::centredLeft); }
    for (auto& s : report.scores)
    {
        auto row = sr.removeFromTop (21);
        g.setColour (textCol); g.setFont (font (11.0f, true)); g.drawText (s.name, row.removeFromLeft (100), Justification::centredLeft);
        g.drawText (String (s.value), row.removeFromRight (30), Justification::centredRight);
        auto bar = row.reduced (4, 6).toFloat();
        g.setColour (bg); g.fillRoundedRectangle (bar, 3);
        g.setColour (s.value >= 75 ? teal : s.value >= 50 ? warm : Colour (0xffff5c7a));
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * s.value / 100.0f), 3);
    }
    // suggestions
    int sel = 0; for (auto& p : report.proposals) if (p.selected && ! p.applied) ++sel;
    card (g, listArea, "SUGGESTIONS", report.proposals.empty() ? String() : String ((int) report.proposals.size()) + " found, " + String (sel) + " ticked. Tick what you want, then APPLY.");
    if (report.proposals.empty())
    {
        g.setColour (dimText); g.setFont (font (12.0f));
        g.drawFittedText (report.notes.isEmpty() ? "Nothing yet. ASSIST changes knobs only when you press APPLY, and UNDO puts them all back."
                                                 : report.notes[0],
                          listArea.reduced (20, 40), Justification::centredTop, 3);
    }
    // tonal balance
    card (g, tonalArea, "TONAL BALANCE", "purple = your mix, teal = target");
    paintTonal (g, tonalArea.reduced (12, 0).withTrimmedTop (30).withTrimmedBottom (10).toFloat());
    // energy
    card (g, energyArea, "SONG ENERGY", "does the hook hit harder?");
    paintEnergy (g, energyArea.reduced (12, 0).withTrimmedTop (30).withTrimmedBottom (8).toFloat());
    // notes
    card (g, notesArea, "NOTES");
    g.setFont (font (11.0f)); g.setColour (dimText);
    auto nr = notesArea.reduced (14, 0).withTrimmedTop (30);
    for (int i = report.proposals.empty() ? 1 : 0; i < report.notes.size(); ++i)
    {
        if (nr.getHeight() < 28) break;
        g.drawFittedText (report.notes[i], nr.removeFromTop (28), Justification::topLeft, 2);
    }
    g.setColour (dimText); g.setFont (font (10.0f, true));
    g.drawText ("TRANSLATION CHECK" + String (proc.monitorMode.load() > 0 ? "  (" + String (roundToInt (proc.monitorSecondsLeft.load())) + " s)" : ""),
                monLabelArea, Justification::centredLeft);
}

void AssistTab::paintTonal (Graphics& g, Rectangle<float> r)
{
    g.setColour (bg.withAlpha (0.6f)); g.fillRoundedRectangle (r, 6);
    if (! report.haveMix) { g.setColour (dimText); g.setFont (font (11.0f)); g.drawText ("Analyze to compare your mix with the target.", r, Justification::centred); return; }
    auto plot = r.reduced (26, 8).withTrimmedBottom (8);
    const auto& c = gm::assist::centres();
    float lo = 1e9f, hi = -1e9f;
    for (int b = 1; b < gm::assist::kBands - 1; ++b) { lo = std::min ({ lo, report.mixShape[(size_t) b], report.targetShape[(size_t) b] }); hi = std::max ({ hi, report.mixShape[(size_t) b], report.targetShape[(size_t) b] }); }
    lo = std::floor (lo / 6) * 6 - 3; hi = std::ceil (hi / 6) * 6 + 3;
    auto yOf = [&] (float db) { return plot.getBottom() - (db - lo) / (hi - lo) * plot.getHeight(); };
    g.setFont (font (9.5f));
    for (float f : { 50.0f, 100.0f, 250.0f, 500.0f, 1000.0f, 2500.0f, 5000.0f, 10000.0f })
    {
        const float x = xLog (f, plot);
        g.setColour (line); g.drawVerticalLine ((int) x, plot.getY(), plot.getBottom());
        g.setColour (dimText); g.drawText (f >= 1000 ? String (f / 1000, f == 2500 ? 1 : 0) + "k" : String ((int) f), Rectangle<float> (x - 15, plot.getBottom() + 1, 30, 10), Justification::centred);
    }
    auto curve = [&] (const gm::assist::Bands& s)
    {
        Path p;
        for (int b = 1; b < gm::assist::kBands - 1; ++b)
        {
            const float x = xLog (c[(size_t) b], plot), y = yOf (s[(size_t) b]);
            if (b == 1) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        return p;
    };
    // shaded gap
    for (int b = 1; b < gm::assist::kBands - 1; ++b)
    {
        const float d = report.targetShape[(size_t) b] - report.mixShape[(size_t) b];
        if (std::abs (d) < 1.5f) continue;
        const float x = xLog (c[(size_t) b], plot);
        g.setColour ((d > 0 ? teal : warm).withAlpha (0.18f));
        const float y1 = yOf (report.mixShape[(size_t) b]), y2 = yOf (report.targetShape[(size_t) b]);
        g.fillRect (Rectangle<float> (x - 4, std::min (y1, y2), 8, std::abs (y1 - y2)));
    }
    Path t = curve (report.targetShape), m = curve (report.mixShape);
    Path dashed; const float dash[] = { 5, 4 };
    PathStrokeType (2.0f).createDashedStroke (dashed, t, dash, 2);
    g.setColour (teal); g.fillPath (dashed);
    g.setColour (accent); g.strokePath (m, PathStrokeType (2.2f));
}

void AssistTab::paintEnergy (Graphics& g, Rectangle<float> r)
{
    auto graph = r.removeFromTop (r.getHeight() * 0.55f);
    g.setColour (bg.withAlpha (0.6f)); g.fillRoundedRectangle (graph, 6);
    std::vector<float> v; for (float x : energy) if (x > -60) v.push_back (x);
    if (v.size() > 2)
    {
        const float lo = *std::min_element (v.begin(), v.end()) - 1, hi = *std::max_element (v.begin(), v.end()) + 1;
        Path p; auto in = graph.reduced (6, 4);
        for (size_t i = 0; i < v.size(); ++i)
        {
            const float x = in.getX() + in.getWidth() * (float) i / (float) (v.size() - 1), y = in.getBottom() - (v[i] - lo) / (hi - lo) * in.getHeight();
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        g.setColour (teal); g.strokePath (p, PathStrokeType (1.6f));
    }
    g.setColour (energyText.contains ("may not") ? warm : textCol); g.setFont (font (11.0f));
    g.drawFittedText (energyText.isNotEmpty() ? energyText : "Press SCAN SONG and play the whole track: ASSIST checks that your hooks lift above the verses.",
                      r.toNearestInt().withTrimmedTop (4), Justification::topLeft, 3);
}

void AssistTab::paintListBoxItem (int row, Graphics& g, int w, int h, bool)
{
    if (! isPositiveAndBelow (row, (int) report.proposals.size())) return;
    const auto& p = report.proposals[(size_t) row];
    auto r = Rectangle<int> (0, 0, w, h).reduced (4, 3);
    g.setColour (p.applied ? tealDark : panelHi); g.fillRoundedRectangle (r.toFloat(), 7);
    auto box = r.removeFromLeft (34).withSizeKeepingCentre (18, 18).toFloat();
    g.setColour (p.applied ? teal.withAlpha (0.5f) : teal); g.drawRoundedRectangle (box, 4, 1.5f);
    if (p.selected || p.applied)
    {
        g.fillRoundedRectangle (box.reduced (4), 2);
    }
    auto tag = r.removeFromLeft (78).withSizeKeepingCentre (72, 18);
    g.setColour (teal.withAlpha (0.16f)); g.fillRoundedRectangle (tag.toFloat(), 4);
    g.setColour (teal); g.setFont (font (9.5f, true)); g.drawText (p.area, tag, Justification::centred);
    r.removeFromLeft (8);
    auto right = r.removeFromRight (120);
    g.setColour (p.applied ? teal : dimText); g.setFont (font (10.5f, true));
    g.drawText (p.applied ? "APPLIED" : p.track, right.reduced (6, 0), Justification::centredRight);
    g.setColour (textCol); g.setFont (font (12.5f, true));
    g.drawFittedText (p.title, r.removeFromTop (r.getHeight() / 2).withTrimmedTop (4), Justification::bottomLeft, 1, 0.8f);
    g.setColour (dimText); g.setFont (font (10.5f));
    g.drawFittedText (p.why, r.withTrimmedBottom (2), Justification::topLeft, 2, 0.85f);
}

void AssistTab::listBoxItemClicked (int row, const MouseEvent&)
{
    if (! isPositiveAndBelow (row, (int) report.proposals.size()) || report.proposals[(size_t) row].applied) return;
    proc.assist().setSelected (row, ! report.proposals[(size_t) row].selected);
    report.proposals[(size_t) row].selected = ! report.proposals[(size_t) row].selected;
    list.repaintRow (row);
    repaint (listArea.removeFromTop (34));
}

void AssistTab::resized()
{
    auto b = getLocalBounds().reduced (10, 0);
    auto top = b.removeFromTop (44);
    const bool master = proc.isMasterRole();
    viewDoctor.setVisible (master); viewFixes.setVisible (master);
    if (master)
    {
        viewFixes.setBounds (top.removeFromRight (110).reduced (0, 8)); top.removeFromRight (6);
        viewDoctor.setBounds (top.removeFromRight (120).reduced (0, 8));
        styleTeal (viewDoctor, ! showMyFixes); styleTeal (viewFixes, showMyFixes);
    }
    const bool doctor = master && ! showMyFixes;
    trackView.setVisible (! doctor);
    for (auto* c : std::initializer_list<Component*> { &analyze, &length, &apply, &undo, &beforeAfter, &selAll, &selNone, &scan, &list }) c->setVisible (doctor);
    for (int i = 0; i < 5; ++i) mon[i].setVisible (doctor);
    for (int i = 0; i < 3; ++i) { refButtons[i].setVisible (doctor); refClear[i].setVisible (doctor && i < (int) refs.size() && refs[(size_t) i].ok); }
    if (! doctor) { cancel.setVisible (false); trackView.setBounds (b.withTrimmedBottom (10)); return; }
    layoutMaster (b.withTrimmedBottom (8));
}

void AssistTab::layoutMaster (Rectangle<int> b)
{
    auto row1 = b.removeFromTop (156);
    b.removeFromTop (8);
    bottomArea = b.removeFromBottom (48);
    b.removeFromBottom (8);
    const int w1 = (int) (row1.getWidth() * 0.34f), w2 = (int) (row1.getWidth() * 0.31f);
    refArea = row1.removeFromLeft (w1); row1.removeFromLeft (8);
    analyzeArea = row1.removeFromLeft (w2); row1.removeFromLeft (8);
    scoreArea = row1;
    // references
    auto rr = refArea.reduced (14, 0).withTrimmedTop (32);
    for (int i = 0; i < 3; ++i)
    {
        auto line = rr.removeFromTop (30);
        refClear[i].setBounds (line.removeFromRight (30).reduced (0, 2));
        line.removeFromRight (4);
        refButtons[i].setBounds (line.reduced (0, 2));
        rr.removeFromTop (2);
    }
    // analyze
    auto ar = analyzeArea.reduced (14, 0).withTrimmedTop (32);
    auto arow = ar.removeFromTop (42);
    length.setBounds (arow.removeFromRight (70).reduced (0, 6));
    arow.removeFromRight (44);
    analyze.setBounds (arow);
    cancel.setBounds (analyze.getBounds().withWidth (90).withX (analyze.getRight() - 90));
    ar.removeFromTop (8);
    progressArea = ar.removeFromTop (8);
    // middle
    auto right = b.removeFromRight ((int) (b.getWidth() * 0.4f));
    b.removeFromRight (8);
    listArea = b;
    list.setBounds (listArea.reduced (8, 0).withTrimmedTop (32).withTrimmedBottom (8));
    selNone.setBounds (listArea.getRight() - 70, listArea.getY() + 6, 60, 22);
    selAll.setBounds (selNone.getX() - 54, listArea.getY() + 6, 50, 22);
    tonalArea = right.removeFromTop ((int) (right.getHeight() * 0.48f));
    right.removeFromTop (8);
    energyArea = right.removeFromTop ((int) (right.getHeight() * 0.5f));
    scan.setBounds (energyArea.getRight() - 112, energyArea.getY() + 6, 100, 22);
    right.removeFromTop (8);
    notesArea = right;
    // bottom bar
    auto bb = bottomArea;
    apply.setBounds (bb.removeFromLeft (190).reduced (0, 4)); bb.removeFromLeft (8);
    undo.setBounds (bb.removeFromLeft (80).reduced (0, 4)); bb.removeFromLeft (8);
    beforeAfter.setBounds (bb.removeFromLeft (150).reduced (0, 4)); bb.removeFromLeft (20);
    monLabelArea = bb.removeFromLeft (150);
    const int mw = jmin (90, bb.getWidth() / 5);
    for (int i = 0; i < 5; ++i) { mon[i].setBounds (bb.removeFromLeft (mw).reduced (2, 6)); }
}
