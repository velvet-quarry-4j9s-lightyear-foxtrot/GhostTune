#include "PluginEditor.h"

using namespace gspui;
using juce::String;

juce::Colour gspui::laneColour (int l)
{
    static const juce::uint32 c[] = { 0xffff5c8a, 0xffffb547, 0xff5ce1e6, 0xff7ee0a1, 0xffa46bff, 0xff9aa4b8, 0xffff7a45, 0xffffd166, 0xff6be3ff, 0xffe28bff };
    return juce::Colour (c[l % gsp::kLanes]);
}
static const char* kNoteNames[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

// ================================================================== tabs
Tabs::Tabs (GhostSplitProcessor& p, const String& id, juce::StringArray labels, juce::Colour c) : proc (p), paramId (id), colour (c)
{
    for (int i = 0; i < labels.size(); ++i)
    {
        auto* b = buttons.add (new juce::TextButton (labels[i]));
        b->setColour (juce::TextButton::buttonOnColourId, colour.darker (0.35f));
        b->setConnectedEdges ((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < labels.size() - 1 ? juce::Button::ConnectedOnRight : 0));
        b->onClick = [this, i] { proc.setParam (paramId, (float) i); refresh(); if (onChange) onChange(); };
        addAndMakeVisible (b);
    }
    refresh();
}
void Tabs::resized()
{
    auto r = getLocalBounds();
    const int w = r.getWidth() / juce::jmax (1, buttons.size());
    for (auto* b : buttons) b->setBounds (r.removeFromLeft (w));
}
void Tabs::refresh()
{
    const int v = (int) proc.p (paramId.toRawUTF8());
    for (int i = 0; i < buttons.size(); ++i) buttons[i]->setToggleState (i == v, juce::dontSendNotification);
}

// ================================================================== lane row
LaneRow::LaneRow (GhostSplitProcessor& p, int l) : lane (l), proc (p), drag (gsp::laneNames()[l], laneColour (l))
{
    auto& s = proc.apvts;
    for (auto* b : { &mute, &solo }) { b->setClickingTogglesState (true); addAndMakeVisible (b); }
    mute.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe03a4e));
    solo.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffd4a017));
    mute.setTooltip ("Mute"); solo.setTooltip ("Solo");
    mA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, "mute" + String (l), mute);
    sA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, "solo" + String (l), solo);
    vol.setSliderStyle (juce::Slider::LinearBar); vol.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 0, 0);
    vol.setColour (juce::Slider::trackColourId, laneColour (l).withAlpha (0.55f));
    vA = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, "vol" + String (l), vol);
    vol.setDoubleClickReturnValue (true, 0.0);
    pan.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag); pan.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    pan.setColour (juce::Slider::rotarySliderFillColourId, laneColour (l));
    pA = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, "pan" + String (l), pan);
    pan.setDoubleClickReturnValue (true, 0.0);
    pan.setTooltip ("Pan");
    addAndMakeVisible (vol); addAndMakeVisible (pan);
    drag.sub = "drag into FL";
    drag.makeFile = [this] { auto s = proc.lanes(); return s != nullptr ? s->files[(size_t) lane] : juce::File(); };
    drag.isEnabled = [this] { auto s = proc.lanes(); return s != nullptr && s->files[(size_t) lane].existsAsFile(); };
    drag.onHint = [this] (const String& t) { if (onHint) onHint (t); };
    addAndMakeVisible (drag);
}

void LaneRow::resized()
{
    auto r = getLocalBounds().reduced (6, 4);
    auto left = r.removeFromLeft (300);
    drag.setBounds (r.removeFromRight (130).reduced (0, juce::jmax (0, (r.getHeight() - 46) / 2)));
    r.removeFromRight (8);
    waveArea = r;
    left.removeFromLeft (14);
    auto ctl = left.removeFromBottom (left.getHeight() / 2).reduced (0, 2);
    const int k = juce::jlimit (24, 40, left.getHeight() + ctl.getHeight() - 6);
    pan.setBounds (left.getRight() - k, getLocalBounds().getCentreY() - k / 2, k, k);
    ctl.removeFromRight (k + 6);
    mute.setBounds (ctl.removeFromLeft (28)); ctl.removeFromLeft (4);
    solo.setBounds (ctl.removeFromLeft (28)); ctl.removeFromLeft (8);
    meterArea = ctl.removeFromRight (8);
    ctl.removeFromRight (6);
    vol.setBounds (ctl);
    if (getHeight() < 54) { mute.setBounds (mute.getBounds().withHeight (20)); solo.setBounds (solo.getBounds().withHeight (20)); }
}

void LaneRow::paint (juce::Graphics& g)
{
    auto set = proc.lanes();
    auto r = getLocalBounds().reduced (2, 2).toFloat();
    const auto col = laneColour (lane);
    const bool audible = proc.laneAudible (lane) && ! (lane == gsp::LDrums && set != nullptr && set->drumsSplit && proc.p (("solo" + String (lane)).toRawUTF8()) < 0.5f);
    g.setColour (panel); g.fillRoundedRectangle (r, 8);
    g.setColour (col.withAlpha (audible ? 1.0f : 0.35f)); g.fillRoundedRectangle (r.withWidth (6), 3);
    // name
    auto left = getLocalBounds().reduced (6, 4).removeFromLeft (300).withTrimmedLeft (14);
    g.setColour (audible ? textCol : dimText); g.setFont (font (14.0f, true));
    String name = gsp::laneNames()[lane];
    if (lane == gsp::LDrums && set != nullptr && set->drumsSplit) name << "  (all)";
    g.drawText (name, left.removeFromTop (left.getHeight() / 2).withTrimmedRight (46), juce::Justification::bottomLeft);
    // meter
    const float lv = juce::jlimit (0.0f, 1.0f, proc.laneLevel (lane));
    g.setColour (panelHi); g.fillRect (meterArea);
    g.setColour (lv > 0.95f ? juce::Colour (0xffff4a4a) : col);
    g.fillRect (meterArea.withTrimmedTop ((int) (meterArea.getHeight() * (1.0f - std::sqrt (lv)))));
    // waveform
    auto w = waveArea.toFloat();
    g.setColour (bg.brighter (0.03f)); g.fillRoundedRectangle (w, 6);
    if (set != nullptr && set->has (lane))
    {
        const auto& pk = set->peaks[(size_t) lane];
        if (! pk.empty())
        {
            const float mid = w.getCentreY(), h = w.getHeight() * 0.46f;
            juce::Path pth;
            const int W = (int) w.getWidth();
            pth.startNewSubPath (w.getX(), mid);
            std::vector<float> col2 ((size_t) W);
            for (int x = 0; x < W; ++x)
            {
                const size_t a = (size_t) x * pk.size() / (size_t) W, e = std::max (a + 1, (size_t) (x + 1) * pk.size() / (size_t) W);
                float m = 0; for (size_t k = a; k < e && k < pk.size(); ++k) m = std::max (m, pk[k]);
                col2[(size_t) x] = std::sqrt (juce::jlimit (0.0f, 1.0f, m)); // sqrt so quiet stems are still visible
                pth.lineTo (w.getX() + (float) x, mid - col2[(size_t) x] * h);
            }
            for (int x = W - 1; x >= 0; --x) pth.lineTo (w.getX() + (float) x, mid + col2[(size_t) x] * h);
            pth.closeSubPath();
            g.setColour (col.withAlpha (audible ? 0.75f : 0.25f)); g.fillPath (pth);
        }
        const float px = w.getX() + w.getWidth() * (float) proc.positionFraction();
        g.setColour (juce::Colours::white.withAlpha (0.85f)); g.fillRect (px - 0.75f, w.getY(), 1.5f, w.getHeight());
    }
    if (lane == gsp::LDrums && set != nullptr && set->drumsSplit)
    {
        g.setColour (dimText); g.setFont (font (11.0f));
        g.drawText ("muted while the drum parts below play (solo to hear it)", waveArea.reduced (10, 4), juce::Justification::bottomRight);
    }
}

void LaneRow::mouseDown (const juce::MouseEvent& e)
{
    if (waveArea.contains (e.getPosition()))
        proc.seek ((e.position.x - (float) waveArea.getX()) / (float) waveArea.getWidth());
}

// ================================================================== editor
GhostSplitEditor::GhostSplitEditor (GhostSplitProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      modeTabs (p, "mode", { "SONG", "DRUM LOOP" }, gspui::accent),
      qualityTabs (p, "quality", { "FAST", "BEST" }, gspui::accent2),
      stemTabs (p, "stems", { "4 STEMS", "6 STEMS" }, gspui::warm)
{
    setLookAndFeel (&lnf);
    juce::LookAndFeel::setDefaultLookAndFeel (&lnf);
    auto& s = proc.apvts;
    for (auto* t : { &modeTabs, &qualityTabs, &stemTabs }) { t->onChange = [this] { refresh(); }; addAndMakeVisible (t); }

    splitDrums = std::make_unique<gspui::ParamControl> (s, "split_drums", "Split drums into kick / snare / hats / perc", gspui::warm);
    cleanLoop = std::make_unique<gspui::ParamControl> (s, "clean_loop", "Remove non-drum sounds first (AI)", gspui::warm);
    sumMix = std::make_unique<gspui::ParamControl> (s, "sum_mix", "Stems add up to the original", gspui::accent2);
    cleanup = std::make_unique<gspui::ParamControl> (s, "cleanup", "Bleed cleanup", gspui::accent2);
    drumStrength = std::make_unique<gspui::ParamControl> (s, "drum_strength", "Drum separation", gspui::warm);
    follow = std::make_unique<gspui::ParamControl> (s, "follow", "Play with FL", gspui::accent);
    startBar.setSliderStyle (juce::Slider::IncDecButtons);
    startBar.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 44, 26);
    startBar.setTooltip ("The bar in FL's Playlist where the song starts (for Play with FL)");
    startBarA = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, "start_bar", startBar);
    master.setSliderStyle (juce::Slider::LinearBar);
    master.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 0, 0);
    master.setColour (juce::Slider::trackColourId, gspui::accent.withAlpha (0.55f));
    masterA = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, "master", master);
    master.setDoubleClickReturnValue (true, 0.0);
    for (juce::Component* c : { (juce::Component*) splitDrums.get(), (juce::Component*) cleanLoop.get(), (juce::Component*) sumMix.get(), (juce::Component*) cleanup.get(),
                                (juce::Component*) drumStrength.get(), (juce::Component*) follow.get(), (juce::Component*) &startBar, (juce::Component*) &master }) addAndMakeVisible (c);

    loadBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Pick a song or drum loop", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.mp3;*.flac;*.aif;*.aiff;*.ogg;*.m4a");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
        {
            if (fc.getResult().existsAsFile()) proc.loadSource (fc.getResult());
        });
    };
    splitBtn.setColour (juce::TextButton::buttonColourId, gspui::accent.darker (0.25f));
    splitBtn.onClick = [this] { proc.startSplit(); refresh(); };
    cancelBtn.onClick = [this] { proc.cancelSplit(); };
    downloadBtn.setColour (juce::TextButton::buttonColourId, gspui::accent2.darker (0.5f));
    downloadBtn.onClick = [this]
    {
        if (proc.downloader.busy()) { proc.downloader.cancel(); return; }
        proc.downloader.start ((int) proc.p ("quality") == 1);
        hint ("Downloading the AI models into " + gsp::modelDir().getFullPathName() + ". You only do this once.");
    };
    importBtn.setTooltip ("Already downloaded the model files? Pick the folder they're in.");
    importBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Folder with the GhostSplit model files", juce::File::getSpecialLocation (juce::File::userHomeDirectory).getChildFile ("Downloads"));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& fc)
        {
            if (fc.getResult().isDirectory()) { const int n = gsp::ModelDownloader::importFrom (fc.getResult()); hint ("Imported " + String (n) + " model file(s)."); refresh(); }
        });
    };
    for (auto* b : { &loadBtn, &splitBtn, &cancelBtn, &downloadBtn, &importBtn, &exportBtn, &folderBtn }) addAndMakeVisible (b);

    playBtn.onClick = [this] { proc.setPreview (! proc.previewPlaying()); };
    addAndMakeVisible (playBtn);
    dragAll.sub = "every stem at once";
    dragAll.makeFiles = [this] { return proc.allLaneFiles(); };
    dragAll.isEnabled = [this] { return ! proc.allLaneFiles().isEmpty(); };
    dragAll.onHint = [this] (const String& t) { hint (t); };
    addAndMakeVisible (dragAll);
    exportBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Export the stems to...", juce::File::getSpecialLocation (juce::File::userDesktopDirectory));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& fc)
        {
            if (fc.getResult().isDirectory()) hint (proc.exportTo (fc.getResult()) ? "Exported to " + fc.getResult().getFullPathName() : String ("Export failed."));
        });
    };
    folderBtn.onClick = [this] { if (auto s = proc.lanes()) s->folder.startAsProcess(); };

    for (int l = 0; l < gsp::kLanes; ++l)
    {
        auto* r = rows.add (new gspui::LaneRow (proc, l));
        r->onHint = [this] (const String& t) { hint (t); };
        addChildComponent (r);
    }

    hintText = "Drag a song or drum loop onto GhostSplit (or click LOAD), choose SONG or DRUM LOOP, then SPLIT.";
    proc.addChangeListener (this);
    setResizable (true, true);
    setResizeLimits (1100, 720, 2000, 1400);
    setSize (1280, 860);
    refresh();
    startTimerHz (30);
}

GhostSplitEditor::~GhostSplitEditor()
{
    proc.removeChangeListener (this);
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

bool GhostSplitEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files) if (juce::File (f).hasFileExtension ("wav;mp3;flac;aif;aiff;ogg;m4a;aac;wma")) return true;
    return false;
}

void GhostSplitEditor::filesDropped (const juce::StringArray& files, int, int)
{
    dragHover = false;
    for (auto& f : files) if (proc.loadSource (juce::File (f))) break;
    repaint();
}

void GhostSplitEditor::refresh()
{
    modeTabs.refresh(); qualityTabs.refresh(); stemTabs.refresh();
    const bool song = (int) proc.p ("mode") == 0;
    qualityTabs.setVisible (song); stemTabs.setVisible (song);
    splitDrums->setVisible (song); cleanup->setVisible (song);
    cleanLoop->setVisible (! song);
    const bool busy = proc.busy();
    splitBtn.setEnabled (! busy && proc.source().existsAsFile());
    cancelBtn.setVisible (busy);
    const bool best = (int) proc.p ("quality") == 1;
    const bool ready = song ? proc.modelsReadyFor (best, (int) proc.p ("stems") == 0 ? 4 : 6) : true;
    downloadBtn.setButtonText (proc.downloader.busy() ? "STOP" : "DOWNLOAD");
    downloadBtn.setVisible (proc.downloader.busy() || ! ready || (! song && ! gsp::fastReady()));
    auto set = proc.lanes();
    if (set != shownSet) { shownSet = set; layoutLanes(); }
    for (auto* r : rows) r->repaint();
    repaint();
}

void GhostSplitEditor::timerCallback()
{
    playBtn.playing = proc.previewPlaying();
    playBtn.repaint();
    if (proc.busy() || proc.downloader.busy()) { repaint (progressArea); repaint (modelArea); }
    if (wasBusy != proc.busy() || wasDl != proc.downloader.busy()) { wasBusy = proc.busy(); wasDl = proc.downloader.busy(); refresh(); }
    for (auto* r : rows) if (r->isVisible()) r->repaint();
    repaint (timeArea);
}

void GhostSplitEditor::paint (juce::Graphics& g)
{
    using namespace gspui;
    g.fillAll (bg);
    // logo
    g.setFont (font (24.0f, true)); g.setColour (textCol);
    const float gw = juce::GlyphArrangement::getStringWidth (font (24.0f, true), "GHOST");
    g.drawText ("GHOST", logoArea, juce::Justification::centredLeft);
    g.setColour (laneColour (0)); g.drawText ("SPLIT", logoArea.withTrimmedLeft ((int) gw + 2), juce::Justification::centredLeft);
    g.setColour (dimText); g.setFont (font (10.5f, true));
    g.drawText ("stem + drum splitter  |  by ptwn.ghst.", logoArea.translated (0, 19), juce::Justification::centredLeft);

    // file box
    panelBox (g, fileArea, 10);
    auto fa = fileArea.reduced (12, 6).withTrimmedLeft (86);
    g.setColour (proc.source().existsAsFile() ? textCol : dimText); g.setFont (font (14.0f, true));
    g.drawFittedText (proc.source().existsAsFile() ? proc.source().getFileName() : String ("Drop a song or drum loop here"), fa.removeFromTop (fa.getHeight() / 2), juce::Justification::bottomLeft, 1, 0.7f);
    g.setColour (dimText); g.setFont (font (11.5f));
    String info = proc.sourceInfo();
    if (auto s = proc.lanes()) if (s->bpm > 0) info << "  |  " << String (s->bpm, 1) << " BPM  |  " << (s->keyRoot >= 0 ? String (kNoteNames[s->keyRoot % 12]) + (s->minor ? " minor" : " major") : String());
    g.drawFittedText (info.isEmpty() ? String ("WAV, MP3, FLAC, AIFF, OGG") : info, fa, juce::Justification::topLeft, 1, 0.8f);

    // models
    panelBox (g, modelArea, 10);
    auto ma = modelArea.reduced (12, 6);
    ma.removeFromRight (downloadBtn.isVisible() ? 200 : 96);
    g.setColour (dimText); g.setFont (font (10.5f, true));
    g.drawText ("AI MODELS", ma.removeFromTop (14), juce::Justification::left);
    if (proc.downloader.busy())
    {
        auto bar = ma.removeFromBottom (8);
        g.setColour (panelHi); g.fillRoundedRectangle (bar.toFloat(), 4);
        g.setColour (accent2); g.fillRoundedRectangle (bar.toFloat().withWidth (bar.getWidth() * proc.downloader.progress()), 4);
        g.setColour (textCol); g.setFont (font (11.5f));
        g.drawFittedText (proc.downloader.status(), ma, juce::Justification::centredLeft, 2, 0.8f);
    }
    else
    {
        const bool fast = gsp::fastReady(), best = gsp::bestReady (4);
        g.setFont (font (12.0f, true));
        g.setColour (fast ? green : dimText); g.drawText (String (fast ? "FAST ready" : "FAST not installed") , ma.removeFromTop (17), juce::Justification::left);
        g.setColour (best ? green : dimText); g.drawText (String (best ? "BEST ready" : "BEST not installed (" + String (gsp::downloadMegabytes (true) - (fast ? 0 : gsp::downloadMegabytes (false))) + " MB)"), ma.removeFromTop (17), juce::Justification::left);
        if (proc.downloader.hasFailed()) { g.setColour (juce::Colour (0xffff6b6b)); g.setFont (font (10.5f)); g.drawFittedText (proc.downloader.status(), ma, juce::Justification::topLeft, 2, 0.8f); }
    }

    // settings panel
    panelBox (g, settingsArea, 12);
    auto sa = settingsArea.reduced (14, 8);
    g.setColour (dimText); g.setFont (font (10.5f, true));
    const bool song = (int) proc.p ("mode") == 0;
    g.drawText ("WHAT ARE YOU SPLITTING?", sa.removeFromTop (14), juce::Justification::left);
    if (song)
    {
        g.drawText ("QUALITY", qualityTabs.getBounds().translated (0, -16).withHeight (14), juce::Justification::left);
        g.drawText ("STEMS", stemTabs.getBounds().translated (0, -16).withHeight (14), juce::Justification::left);
        g.setColour (dimText.withAlpha (0.8f)); g.setFont (font (10.5f));
        const bool best = (int) proc.p ("quality") == 1;
        g.drawFittedText (best ? "BEST: 4 specialist AI models, cleanest stems, ~4x slower" : "FAST: one AI model, all 6 stems in one pass",
                          qualityTabs.getBounds().translated (0, qualityTabs.getHeight() + 2).withHeight (14).withWidth (qualityTabs.getWidth() + stemTabs.getWidth() + 20), juce::Justification::left, 1, 0.8f);
    }
    else
    {
        g.setColour (dimText.withAlpha (0.8f)); g.setFont (font (11.0f));
        g.drawFittedText ("Splits a drum loop or break into Kick, Snare / Clap, Hi-Hats / Cymbals and Toms / Perc."
                          + String (gsp::fastReady() ? "" : " (Download the FAST model to also strip out non-drum sounds.)"),
                          qualityTabs.getBounds().withWidth (qualityTabs.getWidth() + stemTabs.getWidth() + 20).withHeight (40), juce::Justification::topLeft, 3, 0.8f);
    }

    // progress
    auto pa = progressArea;
    g.setColour (panelHi); g.fillRoundedRectangle (pa.removeFromTop (10).toFloat(), 5);
    if (proc.busy() || proc.jobProgress() > 0)
    {
        g.setColour (proc.lastFailed() ? juce::Colour (0xffff6b6b) : accent);
        g.fillRoundedRectangle (progressArea.withHeight (10).toFloat().withWidth (progressArea.getWidth() * proc.jobProgress()), 5);
    }
    pa.removeFromTop (4);
    g.setColour (proc.lastFailed() ? juce::Colour (0xffff8a8a) : textCol); g.setFont (font (12.0f, true));
    g.drawFittedText (proc.jobStatus(), pa.removeFromTop (16), juce::Justification::left, 1, 0.75f);
    g.setColour (dimText); g.setFont (font (11.0f));
    g.drawText (proc.busy() ? proc.jobEta() + "   (splitting uses most of your CPU; FL may stutter if it's playing)" : String(), pa, juce::Justification::left);

    // transport + time
    panelBox (g, transportArea, 10);
    g.setColour (textCol); g.setFont (font (16.0f, true));
    const double secs = proc.positionSeconds();
    double total = 0; if (auto s = proc.lanes()) total = s->length / (double) gsp::kModelRate;
    auto fmt = [] (double t) { return String ((int) t / 60) + ":" + String ((int) t % 60).paddedLeft ('0', 2); };
    g.drawText (fmt (secs) + " / " + fmt (total), timeArea, juce::Justification::centred);
    g.setColour (dimText); g.setFont (font (11.0f, true));
    g.drawText ("STARTS AT BAR", startBarCaption, juce::Justification::centredRight);
    g.drawText ("MASTER", masterCaption, juce::Justification::centredRight);

    // lanes area
    auto set = proc.lanes();
    if (set == nullptr)
    {
        auto la = lanesArea.toFloat().reduced (4);
        g.setColour (dragHover ? accent.withAlpha (0.12f) : panel.withAlpha (0.6f)); g.fillRoundedRectangle (la, 14);
        g.setColour (dragHover ? accent : line); g.drawRoundedRectangle (la, 14, 2.0f);
        g.setColour (dragHover ? textCol : dimText); g.setFont (font (20.0f, true));
        g.drawText (dragHover ? "Drop it!" : "Drag a song or drum loop in here", la.withTrimmedBottom (la.getHeight() * 0.25f), juce::Justification::centred);
        g.setFont (font (13.0f));
        g.drawFittedText ("SONG -> Vocals, Drums, Bass, Guitar, Piano, Other (and the drums split into Kick / Snare / Hats / Perc)\n"
                          "DRUM LOOP -> Kick, Snare / Clap, Hi-Hats / Cymbals, Toms / Perc\n"
                          "Then drag any stem (or DRAG ALL) into FL's Playlist. Every stem is also saved as a WAV in Music / GhostSplit.",
                          la.withTrimmedTop (la.getHeight() * 0.45f).reduced (40, 0).toNearestInt(), juce::Justification::centredTop, 4, 0.8f);
    }
    else if (dragHover)
    {
        g.setColour (accent.withAlpha (0.15f)); g.fillRoundedRectangle (lanesArea.toFloat(), 12);
    }
    g.setColour (accent2.withAlpha (0.9f)); g.setFont (font (12.0f));
    g.drawFittedText (hintText, hintArea, juce::Justification::centredLeft, 1, 0.85f);
}

void GhostSplitEditor::resized()
{
    auto r = getLocalBounds().reduced (14, 10);
    auto top = r.removeFromTop (64);
    logoArea = top.removeFromLeft (230).withTrimmedBottom (20);
    modelArea = top.removeFromRight (420);
    {
        auto m = modelArea.reduced (10, 10);
        importBtn.setBounds (m.removeFromRight (86).withSizeKeepingCentre (86, 30));
        m.removeFromRight (6);
        downloadBtn.setBounds (m.removeFromRight (104).withSizeKeepingCentre (104, 30));
    }
    top.removeFromRight (10);
    fileArea = top;
    loadBtn.setBounds (fileArea.reduced (10, 14).withWidth (72));
    r.removeFromTop (8);
    hintArea = r.removeFromBottom (18);
    r.removeFromBottom (4);

    settingsArea = r.removeFromTop (176);
    {
        auto s = settingsArea.reduced (14, 8);
        s.removeFromTop (18);
        auto row = s.removeFromTop (48);
        modeTabs.setBounds (row.removeFromLeft (230).withSizeKeepingCentre (230, 32).translated (0, 4)); row.removeFromLeft (24);
        auto right = row.removeFromRight (310);
        cancelBtn.setBounds (right.removeFromRight (110).withSizeKeepingCentre (110, 30).translated (0, 4)); right.removeFromRight (10);
        splitBtn.setBounds (right.withSizeKeepingCentre (right.getWidth(), 42).translated (0, 4));
        qualityTabs.setBounds (row.removeFromLeft (190).withTrimmedTop (18).withHeight (28)); row.removeFromLeft (16);
        stemTabs.setBounds (row.removeFromLeft (190).withTrimmedTop (18).withHeight (28));
        s.removeFromTop (18);
        auto toggles = s.removeFromLeft (420).withTrimmedTop (8);
        splitDrums->setBounds (toggles.removeFromTop (26)); cleanLoop->setBounds (splitDrums->getBounds());
        sumMix->setBounds (toggles.removeFromTop (26));
        auto knobs = s.removeFromLeft (240);
        cleanup->setBounds (knobs.removeFromLeft (120)); drumStrength->setBounds (knobs.removeFromLeft (120));
        s.removeFromLeft (16);
        progressArea = s.withTrimmedTop (14);
    }
    r.removeFromTop (8);
    transportArea = r.removeFromTop (54);
    {
        auto t = transportArea.reduced (10, 6);
        playBtn.setBounds (t.removeFromLeft (100).withSizeKeepingCentre (100, 34)); t.removeFromLeft (10);
        follow->setBounds (t.removeFromLeft (140).withSizeKeepingCentre (140, 26)); t.removeFromLeft (6);
        startBarCaption = t.removeFromLeft (90);
        startBar.setBounds (t.removeFromLeft (110).withSizeKeepingCentre (110, 28)); t.removeFromLeft (6);
        timeArea = t.removeFromLeft (150);
        auto rt = t.removeFromRight (520);
        folderBtn.setBounds (rt.removeFromRight (120).withSizeKeepingCentre (120, 30)); rt.removeFromRight (8);
        exportBtn.setBounds (rt.removeFromRight (110).withSizeKeepingCentre (110, 30)); rt.removeFromRight (8);
        dragAll.setBounds (rt.removeFromRight (170)); rt.removeFromRight (8);
        master.setBounds (rt.removeFromRight (150).withSizeKeepingCentre (150, 28));
        masterCaption = rt.removeFromRight (64);
    }
    r.removeFromTop (8);
    lanesArea = r;
    layoutLanes();
}

void GhostSplitEditor::layoutLanes()
{
    auto set = proc.lanes();
    std::vector<gspui::LaneRow*> vis;
    for (auto* row : rows)
    {
        const bool show = set != nullptr && set->has (row->lane);
        row->setVisible (show);
        if (show) vis.push_back (row);
    }
    if (vis.empty()) return;
    const int h = juce::jlimit (40, 96, lanesArea.getHeight() / (int) vis.size());
    auto a = lanesArea;
    for (auto* row : vis) row->setBounds (a.removeFromTop (h));
    exportBtn.setEnabled (set != nullptr); folderBtn.setEnabled (set != nullptr);
}
