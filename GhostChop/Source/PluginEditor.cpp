#include "PluginEditor.h"

using namespace gchui;
using juce::String;

juce::Colour gchui::sliceColour (int i)
{
    static const juce::uint32 c[] = { 0xffa46bff, 0xff5ce1e6, 0xffff5cd6, 0xffffb547, 0xff7ee0a1, 0xffff5c7a, 0xff6b8cff, 0xffffd166 };
    return juce::Colour (c[(i % 8 + 8) % 8]);
}

static String flNote (int n) { return gch::keyNames[(n % 12 + 12) % 12] + String (n / 12); } // FL Studio naming (MIDI 60 = C5)

// ================================================================== param control / section
ParamControl::ParamControl (juce::AudioProcessorValueTreeState& s, const String& id, const String& lab, juce::Colour c, bool choiceAsKnob)
{
    auto* prm = s.getParameter (id);
    jassert (prm != nullptr);
    label = lab.isNotEmpty() ? lab : prm->getName (32);
    if (auto* chp = dynamic_cast<juce::AudioParameterChoice*> (prm); chp && ! choiceAsKnob)
    {
        kind = Kind::combo;
        combo.addItemList (chp->choices, 1);
        addAndMakeVisible (combo);
        cA = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (s, id, combo);
        return;
    }
    if (dynamic_cast<juce::AudioParameterBool*> (prm))
    {
        kind = Kind::toggle;
        toggle.setButtonText (label);
        addAndMakeVisible (toggle);
        bA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (s, id, toggle);
        return;
    }
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 15);
    slider.setColour (juce::Slider::thumbColourId, c);
    addAndMakeVisible (slider);
    sA = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, id, slider);
    if (auto* chp = dynamic_cast<juce::AudioParameterChoice*> (prm))
    {
        auto choices = chp->choices;
        slider.textFromValueFunction = [choices] (double v) { return choices[juce::jlimit (0, choices.size() - 1, (int) std::round (v))]; };
    }
    else if (auto* fp = dynamic_cast<juce::AudioParameterFloat*> (prm))
    {
        const auto unit = fp->getLabel();
        const auto r = fp->range;
        slider.textFromValueFunction = [unit, r] (double v)
        {
            if (unit == "Hz") return v >= 1000 ? String (v / 1000.0, 1) + " kHz" : String ((int) v) + " Hz";
            if (unit == "s") return v < 1 ? String ((int) std::round (v * 1000)) + " ms" : String (v, 2) + " s";
            if (unit == "ms") return String ((int) std::round (v)) + " ms";
            if (unit == "dB") return String (v, 1) + " dB";
            if (unit == "ct") return String ((int) std::round (v)) + " ct";
            if (unit == "bit") return String (v, 1) + " bit";
            if (r.end <= 2.0f && r.start >= 0) return String ((int) std::round (v * 100)) + " %";
            return String (v, 2);
        };
    }
    slider.updateText();
}

void ParamControl::paint (juce::Graphics& g)
{
    if (kind == Kind::toggle || label.isEmpty()) return;
    g.setColour (dimText); g.setFont (font (10.5f, true));
    g.drawFittedText (label, getLocalBounds().removeFromTop (14), juce::Justification::centred, 1, 0.7f);
}

void ParamControl::resized()
{
    auto r = getLocalBounds();
    if (kind == Kind::toggle) { toggle.setBounds (r.withSizeKeepingCentre (r.getWidth(), std::min (26, r.getHeight()))); return; }
    if (label.isNotEmpty()) r.removeFromTop (14);
    if (kind == Kind::combo) { combo.setBounds (r.withSizeKeepingCentre (r.getWidth() - 2, std::min (28, r.getHeight()))); return; }
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, r.getWidth(), 15);
    slider.setBounds (r);
}

ParamControl* Section::add (const String& id, const String& label, bool choiceAsKnob)
{
    owned.push_back (std::make_unique<ParamControl> (apvts, id, label, colour, choiceAsKnob));
    addComp (owned.back().get());
    return owned.back().get();
}

void Section::paint (juce::Graphics& g)
{
    panelBox (g, getLocalBounds(), 10);
    if (title.isNotEmpty())
    {
        g.setColour (colour); g.setFont (font (12.5f, true));
        g.drawText (title, getLocalBounds().reduced (10, 5).removeFromTop (18), juce::Justification::centredLeft);
    }
    if (note.isNotEmpty())
    {
        g.setColour (dimText); g.setFont (font (10.5f));
        g.drawFittedText (note, getLocalBounds().reduced (10, 6).removeFromBottom (14), juce::Justification::centredLeft, 1, 0.7f);
    }
}

void Section::resized()
{
    auto r = getLocalBounds().reduced (6, 5);
    if (title.isNotEmpty()) r.removeFromTop (20);
    if (note.isNotEmpty()) r.removeFromBottom (14);
    const int n = (int) comps.size();
    if (n == 0) return;
    const int cols = columns > 0 ? std::min (columns, n) : n;
    const int rows = (n + cols - 1) / cols;
    const int cw = r.getWidth() / cols, ch = std::min (r.getHeight() / rows, 110);
    const int top = r.getY() + std::max (0, (r.getHeight() - ch * rows) / 2);
    for (int i = 0; i < n; ++i)
    {
        auto cell = juce::Rectangle<int> (r.getX() + (i % cols) * cw, top + (i / cols) * ch, cw, ch).reduced (2, 1);
        if (auto* pc = dynamic_cast<ParamControl*> (comps[(size_t) i]); pc && pc->kind == ParamControl::Kind::knob)
            cell = cell.withSizeKeepingCentre (std::min (cell.getWidth(), 86), cell.getHeight());
        comps[(size_t) i]->setBounds (cell);
    }
}

// ================================================================== waveform
void Wave::buildPeaks (const gch::PlayData& d)
{
    peaksFor = d.audio.get();
    const int w = std::max (1, getWidth());
    peaks.assign ((size_t) w, { 0.0f, 0.0f });
    const auto& a = *d.audio;
    const int n = a.getNumSamples();
    for (int x = 0; x < w; ++x)
    {
        const int s0 = (int) ((juce::int64) x * n / w), s1 = std::max (s0 + 1, (int) ((juce::int64) (x + 1) * n / w));
        float lo = 0, hi = 0;
        for (int c = 0; c < a.getNumChannels(); ++c)
        {
            auto r = juce::FloatVectorOperations::findMinAndMax (a.getReadPointer (c) + s0, std::min (s1, n) - s0);
            lo = std::min (lo, r.getStart()); hi = std::max (hi, r.getEnd());
        }
        peaks[(size_t) x] = { lo, hi };
    }
}

void Wave::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (bg.brighter (0.035f)); g.fillRoundedRectangle (b, 10);
    auto d = proc.playData();
    if (! proc.hasSample() || ! d || ! d->audio)
    {
        g.setColour (dimText); g.setFont (font (18.0f, true));
        g.drawText (proc.hasSample() ? "Matching your project..." : "DROP A SAMPLE HERE", b, juce::Justification::centred);
        g.setFont (font (12.5f));
        if (! proc.hasSample()) g.drawText ("WAV  /  MP3  /  AIFF  /  FLAC  -  or click LOAD SAMPLE", b.translated (0, 26), juce::Justification::centred);
        return;
    }
    if (peaksFor != d->audio.get() || (int) peaks.size() != getWidth()) buildPeaks (*d);
    const int len = d->audio->getNumSamples();
    const float mid = b.getCentreY(), h = b.getHeight() * 0.44f;
    // slice regions
    for (int i = 0; i < d->numSlices(); ++i)
    {
        const float x0 = xOf (d->bounds[(size_t) i], len), x1 = xOf (d->bounds[(size_t) i + 1], len);
        const auto col = sliceColour (i);
        const bool sel = i == proc.selected;
        g.setColour (col.withAlpha (sel ? 0.22f : (i % 2 ? 0.05f : 0.09f)));
        g.fillRect (x0, b.getY(), x1 - x0, b.getHeight());
        const auto& s = d->slices[(size_t) i];
        g.setColour (sel ? textCol : dimText); g.setFont (font (10.5f, true));
        if (x1 - x0 > 14) g.drawText (String (i + 1), juce::Rectangle<float> (x0 + 3, b.getY() + 3, 30, 12), juce::Justification::left);
        juce::String tags;
        if (s.reverse) tags << "R ";
        if (s.pitch != 0) tags << (s.pitch > 0 ? "+" : "") << (int) s.pitch << " ";
        if (s.brakeMs > 0) tags << "STOP ";
        if (s.loop) tags << "LOOP";
        if (s.mute) tags = "MUTED";
        if (tags.isNotEmpty() && x1 - x0 > 30) { g.setColour (col.brighter (0.3f)); g.setFont (font (9.5f, true)); g.drawText (tags, juce::Rectangle<float> (x0 + 3, b.getBottom() - 15, x1 - x0 - 4, 12), juce::Justification::left); }
    }
    // waveform
    juce::Path wave;
    for (int x = 0; x < (int) peaks.size(); ++x) { const float y = mid - peaks[(size_t) x].second * h; if (x == 0) wave.startNewSubPath ((float) x, y); else wave.lineTo ((float) x, y); }
    for (int x = (int) peaks.size() - 1; x >= 0; --x) wave.lineTo ((float) x, mid - peaks[(size_t) x].first * h);
    wave.closeSubPath();
    g.setGradientFill (juce::ColourGradient (accent2.withAlpha (0.85f), 0, b.getY(), accent.withAlpha (0.85f), 0, b.getBottom(), false));
    g.fillPath (wave);
    // markers
    for (int i = 1; i < (int) d->bounds.size() - 1; ++i)
    {
        const float x = i == dragMarker ? dragX : xOf (d->bounds[(size_t) i], len);
        g.setColour (juce::Colours::white.withAlpha (i == dragMarker ? 1.0f : 0.55f));
        g.fillRect (x - 0.75f, b.getY(), 1.5f, b.getHeight());
        juce::Path tri; tri.addTriangle (x - 5, b.getY(), x + 5, b.getY(), x, b.getY() + 7);
        g.fillPath (tri);
    }
    // playheads
    float ph[4];
    const int n = proc.playheads (ph, 4);
    g.setColour (juce::Colours::white);
    for (int i = 0; i < n; ++i) g.fillRect (ph[i] * b.getWidth() - 1, b.getY(), 2.0f, b.getHeight());
    if (proc.isRendering())
    {
        g.setColour (bg.withAlpha (0.55f)); g.fillRoundedRectangle (b.removeFromTop (22).reduced (b.getWidth() * 0.35f, 2), 6);
        g.setColour (warm); g.setFont (font (11.5f, true));
        g.drawText ("re-matching tempo / pitch...", getLocalBounds().removeFromTop (22), juce::Justification::centred);
    }
}

int Wave::markerAt (float x) const
{
    auto d = proc.playData();
    if (! d || ! d->audio) return -1;
    const int len = d->audio->getNumSamples();
    for (int i = 1; i < (int) d->bounds.size() - 1; ++i) if (std::abs (xOf (d->bounds[(size_t) i], len) - x) < 5.0f) return i;
    return -1;
}

void Wave::mouseMove (const juce::MouseEvent& e) { setMouseCursor (markerAt (e.position.x) > 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::PointingHandCursor); }

void Wave::mouseDown (const juce::MouseEvent& e)
{
    auto d = proc.playData();
    if (! d || ! d->audio) return;
    const int m = markerAt (e.position.x);
    if (e.mods.isPopupMenu())
    {
        if (m > 0)
        {
            std::vector<float> keep;
            const int len = d->audio->getNumSamples();
            for (int i = 1; i < (int) d->bounds.size() - 1; ++i) if (i != m) keep.push_back ((float) d->bounds[(size_t) i] / (float) len);
            proc.setManualMarkers (keep);
            if (onHint) onHint ("Removed a chop (now in Manual mode).");
        }
        return;
    }
    if (m > 0) { dragMarker = m; dragX = e.position.x; return; }
    const int len = d->audio->getNumSamples();
    const int sample = (int) (e.position.x / (float) getWidth() * (float) len);
    for (int i = 0; i < d->numSlices(); ++i)
        if (sample >= d->bounds[(size_t) i] && sample < d->bounds[(size_t) i + 1])
        {
            playing = i;
            proc.trigger (i, true);
            if (onSelect) onSelect (i);
            break;
        }
}

void Wave::mouseDrag (const juce::MouseEvent& e)
{
    if (dragMarker > 0) { dragX = juce::jlimit (1.0f, (float) getWidth() - 1, e.position.x); repaint(); }
}

void Wave::mouseUp (const juce::MouseEvent&)
{
    if (playing >= 0) { proc.trigger (playing, false); playing = -1; }
    if (dragMarker > 0)
    {
        auto d = proc.playData();
        if (d && d->audio)
        {
            const int len = d->audio->getNumSamples();
            std::vector<float> m;
            for (int i = 1; i < (int) d->bounds.size() - 1; ++i) m.push_back (i == dragMarker ? dragX / (float) getWidth() : (float) d->bounds[(size_t) i] / (float) len);
            proc.setManualMarkers (m);
            if (onHint) onHint ("Moved the chop. Double-click to add one, right-click a marker to delete it.");
        }
        dragMarker = -1;
    }
}

void Wave::mouseDoubleClick (const juce::MouseEvent& e)
{
    auto d = proc.playData();
    if (! d || ! d->audio || markerAt (e.position.x) > 0) return;
    const int len = d->audio->getNumSamples();
    std::vector<float> m;
    for (int i = 1; i < (int) d->bounds.size() - 1; ++i) m.push_back ((float) d->bounds[(size_t) i] / (float) len);
    m.push_back (e.position.x / (float) getWidth());
    proc.setManualMarkers (m);
    if (onHint) onHint ("Added a chop (Manual mode). Drag the marker to fine-tune it.");
}

// ================================================================== pads
void Pad::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (3.0f);
    auto d = proc.playData();
    const int s = slice();
    const bool exists = d && s < d->numSlices();
    const bool sel = s == proc.selected;
    const auto col = sliceColour (s);
    g.setColour (exists ? panelHi.interpolatedWith (col, 0.12f + 0.5f * glow) : panel);
    g.fillRoundedRectangle (r, 8);
    g.setColour (sel ? col : (exists ? col.withAlpha (0.45f) : line));
    g.drawRoundedRectangle (r, 8, sel ? 2.2f : 1.0f);
    if (! exists) { g.setColour (dimText.withAlpha (0.4f)); g.setFont (font (11.0f, true)); g.drawText (String (s + 1), r, juce::Justification::centred); return; }
    // mini waveform
    const auto& a = *d->audio;
    const int s0 = d->bounds[(size_t) s], s1 = d->bounds[(size_t) s + 1];
    const auto& ss = d->slices[(size_t) s];
    auto wv = r.reduced (8, 0).withTrimmedTop (r.getHeight() * 0.35f).withTrimmedBottom (r.getHeight() * 0.22f);
    juce::Path p;
    const int cols = std::max (1, (int) wv.getWidth());
    for (int x = 0; x < cols; ++x)
    {
        const int a0 = s0 + (s1 - s0) * x / cols, a1 = std::max (a0 + 1, s0 + (s1 - s0) * (x + 1) / cols);
        float pk = 0;
        for (int k = a0; k < a1; k += std::max (1, (a1 - a0) / 16)) pk = std::max (pk, std::abs (a.getSample (0, juce::jlimit (0, a.getNumSamples() - 1, k))));
        const float xx = wv.getX() + (float) (ss.reverse ? cols - 1 - x : x);
        p.addRectangle (xx, wv.getCentreY() - pk * wv.getHeight() * 0.5f, 1.0f, std::max (1.0f, pk * wv.getHeight()));
    }
    g.setColour (col.withAlpha (ss.mute ? 0.25f : 0.8f)); g.fillPath (p);
    g.setColour (textCol); g.setFont (font (13.0f, true));
    g.drawText (String (s + 1), r.reduced (8, 5), juce::Justification::topLeft);
    g.setColour (dimText); g.setFont (font (10.0f, true));
    g.drawText (flNote ((int) proc.p ("root") + s), r.reduced (8, 5), juce::Justification::topRight);
    juce::String tags;
    if (ss.reverse) tags << "R ";
    if (ss.pitch != 0) tags << (ss.pitch > 0 ? "+" : "") << (int) ss.pitch << " ";
    if (ss.brakeMs > 0) tags << "STOP ";
    if (ss.loop) tags << "LOOP";
    if (ss.mute) tags = "MUTE";
    g.setColour (col.brighter (0.3f)); g.setFont (font (9.5f, true));
    g.drawText (tags, r.reduced (8, 4), juce::Justification::bottomLeft);
}

void Pad::mouseDown (const juce::MouseEvent& e)
{
    dragged = false;
    if (slice() >= proc.numSlices()) return;
    const float vel = juce::jlimit (0.3f, 1.0f, 1.15f - e.position.y / (float) getHeight() * 0.6f); // top of the pad = harder
    proc.trigger (slice(), true, vel);
    if (onSelect) onSelect (slice());
}

void Pad::mouseDrag (const juce::MouseEvent& e)
{
    if (dragged || e.getDistanceFromDragStart() < 8 || slice() >= proc.numSlices()) return;
    dragged = true;
    proc.trigger (slice(), false);
    const auto f = proc.exportSliceWav (slice());
    if (onHint) onHint ("Drop chop " + String (slice() + 1) + " into FL's playlist / a sampler: " + f.getFileName());
    juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
}

void Pad::mouseUp (const juce::MouseEvent&) { if (! dragged) proc.trigger (slice(), false); }

// ================================================================== platter
float Platter::angleAt (juce::Point<float> p) const { const auto c = getLocalBounds().toFloat().getCentre(); return std::atan2 (p.y - c.y, p.x - c.x); }

void Platter::tick (double dt)
{
    if (! held) angle += proc.globalSpeed() * dt * juce::MathConstants<double>::twoPi * 0.55; // 33 rpm
    repaint();
}

void Platter::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    const float r = std::min (b.getWidth(), b.getHeight()) * 0.5f - 4;
    const auto c = b.getCentre();
    g.setColour (juce::Colour (0xff0b0a0f)); g.fillEllipse (c.x - r - 3, c.y - r - 3, (r + 3) * 2, (r + 3) * 2);
    g.setColour (juce::Colour (0xff15131c)); g.fillEllipse (c.x - r, c.y - r, r * 2, r * 2);
    for (float k = 0.45f; k < 0.97f; k += 0.06f) { g.setColour (juce::Colours::white.withAlpha (0.04f)); g.drawEllipse (c.x - r * k, c.y - r * k, r * k * 2, r * k * 2, 1.0f); }
    const float lr = r * 0.36f;
    g.setGradientFill (juce::ColourGradient (accent, c.x - lr, c.y - lr, pink, c.x + lr, c.y + lr, false));
    g.fillEllipse (c.x - lr, c.y - lr, lr * 2, lr * 2);
    // rotating marks so you can see it spin
    for (int k = 0; k < 3; ++k)
    {
        const double a = angle + k * juce::MathConstants<double>::twoPi / 3;
        g.setColour (juce::Colours::white.withAlpha (k == 0 ? 0.9f : 0.35f));
        g.drawLine (c.x + (float) std::cos (a) * lr * 1.15f, c.y + (float) std::sin (a) * lr * 1.15f, c.x + (float) std::cos (a) * r * 0.93f, c.y + (float) std::sin (a) * r * 0.93f, k == 0 ? 2.5f : 1.2f);
    }
    g.setColour (bg); g.fillEllipse (c.x - 4, c.y - 4, 8, 8);
    if (lr > 34) { g.setColour (textCol); g.setFont (font (10.0f, true)); g.drawText (held ? "SCRATCH" : "GHOST", juce::Rectangle<float> (c.x - lr, c.y + 6, lr * 2, 12), juce::Justification::centred); }
    g.setColour (dimText); g.setFont (font (10.5f, true));
    g.drawText (String (proc.globalSpeed(), 2) + "x", b.removeFromBottom (14), juce::Justification::centredRight);
}

void Platter::mouseDown (const juce::MouseEvent& e)
{
    held = true;
    lastAngle = angleAt (e.position);
    lastTime = juce::Time::getMillisecondCounterHiRes();
    proc.scratchSpeed = 0;
    proc.scratching = true;
}

void Platter::mouseDrag (const juce::MouseEvent& e)
{
    const double a = angleAt (e.position);
    double da = a - lastAngle;
    if (da > juce::MathConstants<double>::pi) da -= juce::MathConstants<double>::twoPi;
    if (da < -juce::MathConstants<double>::pi) da += juce::MathConstants<double>::twoPi;
    const double now = juce::Time::getMillisecondCounterHiRes();
    const double dt = std::max (1.0, now - lastTime) / 1000.0;
    angle += da;
    // one turn per 1.8 s = normal speed (33 rpm)
    proc.scratchSpeed = (float) juce::jlimit (-6.0, 6.0, (da / dt) / (juce::MathConstants<double>::twoPi * 0.55));
    lastAngle = a; lastTime = now;
}

void Platter::mouseUp (const juce::MouseEvent&) { held = false; proc.scratching = false; proc.scratchSpeed = 0; }

// ================================================================== pattern view
void PatternView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (bg.brighter (0.035f)); g.fillRoundedRectangle (b, 8);
    const auto ev = proc.pattern();
    const int n = std::max (1, proc.numSlices());
    const double total = proc.patternBars * 4.0;
    auto plot = b.reduced (8, 6);
    for (int beat = 0; beat <= (int) total; ++beat)
    {
        g.setColour (beat % 4 == 0 ? line.brighter (0.2f) : line.withAlpha (0.5f));
        g.drawVerticalLine ((int) (plot.getX() + beat / total * plot.getWidth()), plot.getY(), plot.getBottom());
    }
    int top = 7; for (auto& e : ev) top = std::max (top, e.slice % 32);
    juce::ignoreUnused (n);
    const float rowH = plot.getHeight() / (float) (top + 1);
    for (auto& e : ev)
    {
        const float x = plot.getX() + (float) (e.start / total) * plot.getWidth(), w = std::max (3.0f, (float) (e.len / total) * plot.getWidth() - 1);
        const float y = plot.getBottom() - (float) ((e.slice % 32) + 1) * rowH;
        g.setColour (sliceColour (e.slice).withAlpha (0.85f));
        g.fillRoundedRectangle (x, y, w, std::max (3.0f, rowH - 1), 2);
    }
    const double ph = proc.playheadBeat();
    if (ph >= 0) { g.setColour (juce::Colours::white); g.fillRect (plot.getX() + (float) (ph / total) * plot.getWidth(), plot.getY(), 2.0f, plot.getHeight()); }
    if (ev.empty()) { g.setColour (dimText); g.setFont (font (12.0f)); g.drawText ("Load a sample to make a flip", b, juce::Justification::centred); }
}

// ================================================================== editor
juce::Slider& GhostChopEditor::sliceKnob (juce::Slider& s, double lo, double hi, double step, const String& suffix, std::function<void (gch::SliceSet&, double)> fn)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 15);
    s.setRange (lo, hi, step);
    s.setTextValueSuffix (suffix);
    s.setColour (juce::Slider::thumbColourId, gchui::pink);
    s.onValueChange = [this, &s, fn] { const double v = s.getValue(); proc.editSlice (proc.selected, [&] (gch::SliceSet& x) { fn (x, v); }); };
    slicePanel.addAndMakeVisible (s);
    sliceKnobs.push_back (&s);
    return s;
}

GhostChopEditor::GhostChopEditor (GhostChopProcessor& p)
    : AudioProcessorEditor (&p), proc (p), wave (p), patView (p), platter (p)
{
    setLookAndFeel (&lnf);
    juce::LookAndFeel::setDefaultLookAndFeel (&lnf);
    auto& s = proc.apvts;

    // ---- header
    loadBtn.setColour (juce::TextButton::buttonColourId, gchui::accent.darker (0.3f));
    loadBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Load a sample", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.mp3;*.aif;*.aiff;*.flac;*.ogg");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) load (fc.getResult()); });
    };
    addAndMakeVisible (loadBtn);
    for (int i = 0; i < (int) gch::chopPresets().size(); ++i) presetBox.addItem (gch::chopPresets()[(size_t) i].name, i + 1);
    presetBox.onChange = [this]
    {
        const int i = presetBox.getSelectedId() - 1;
        if (i >= 0 && i != proc.presetIndex) { proc.loadPreset (i); hint (String (gch::chopPresets()[(size_t) i].name) + ": " + gch::chopPresets()[(size_t) i].blurb); }
    };
    prevPreset.onClick = [this] { const int n = (int) gch::chopPresets().size(); presetBox.setSelectedId ((proc.presetIndex - 1 + n) % n + 1); };
    nextPreset.onClick = [this] { const int n = (int) gch::chopPresets().size(); presetBox.setSelectedId ((proc.presetIndex + 1) % n + 1); };
    for (auto* c : { (juce::Component*) &presetBox, (juce::Component*) &prevPreset, (juce::Component*) &nextPreset }) addAndMakeVisible (c);

    // ---- tempo + key strip
    bpmLabel.setEditable (true);
    bpmLabel.setJustificationType (juce::Justification::centred);
    bpmLabel.setFont (gchui::font (17.0f, true));
    bpmLabel.setColour (juce::Label::backgroundColourId, gchui::panelHi);
    bpmLabel.setColour (juce::Label::outlineColourId, gchui::line);
    bpmLabel.setTooltip ("The sample's tempo. Wrong? Click to type it, or use /2 and x2.");
    bpmLabel.onTextChange = [this] { const double v = bpmLabel.getText().retainCharacters ("0123456789.").getDoubleValue(); if (v > 20) proc.setSampleBpm (v); };
    halfBtn.onClick = [this] { proc.setSampleBpm (proc.sampleBpm / 2); };
    dblBtn.onClick = [this] { proc.setSampleBpm (proc.sampleBpm * 2); };
    for (auto* c : { (juce::Component*) &bpmLabel, (juce::Component*) &halfBtn, (juce::Component*) &dblBtn }) addAndMakeVisible (c);
    matchBpm = std::make_unique<ParamControl> (s, "match_bpm", "MATCH PROJECT BPM", gchui::accent2);
    mode = std::make_unique<ParamControl> (s, "mode", "MODE");
    speed = std::make_unique<ParamControl> (s, "speed", "SPEED");
    for (auto* c : { matchBpm.get(), mode.get(), speed.get() }) addAndMakeVisible (c);
    pitchS.setSliderStyle (juce::Slider::IncDecButtons);
    pitchS.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 56, 28);
    pitchA = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, "pitch", pitchS);
    pitchS.textFromValueFunction = [] (double v) { return (v > 0 ? "+" : "") + String ((int) std::round (v)) + " st"; };
    pitchS.updateText();
    fineS.setSliderStyle (juce::Slider::LinearBar);
    fineS.setColour (juce::Slider::thumbColourId, gchui::warm);
    fineA = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, "fine", fineS);
    fineS.textFromValueFunction = [] (double v) { return (v > 0 ? "+" : "") + String ((int) std::round (v)) + " ct"; };
    fineS.updateText();
    addAndMakeVisible (pitchS); addAndMakeVisible (fineS);
    targetBox.addItem ("Follow GhostChords", 1);
    for (int m = 0; m < 2; ++m) for (int k = 0; k < 12; ++k) targetBox.addItem (GhostChopProcessor::keyLabel (k, m == 1), 2 + m * 12 + k);
    targetBox.onChange = [this] { proc.targetKey = targetBox.getSelectedId() - 2; refresh(); };
    addAndMakeVisible (targetBox);
    matchKeyBtn.setColour (juce::TextButton::buttonColourId, gchui::warm.darker (0.5f));
    matchKeyBtn.onClick = [this] { String msg; proc.matchKey (msg); hint (msg); };
    addAndMakeVisible (matchKeyBtn);

    // ---- chop row
    chopRow = std::make_unique<Section> (s, "", gchui::accent2);
    chopRow->add ("chop_mode", "CHOP BY");
    chopRow->add ("grid", "GRID", true);
    chopRow->add ("sens", "SENSITIVITY");
    chopRow->add ("slices", "SLICES");
    chopRow->add ("offset", "GRID OFFSET");
    chopRow->add ("min_len", "MIN LENGTH");
    chopRow->add ("trim_start", "TRIM START");
    chopRow->add ("trim_end", "TRIM END");
    chopRow->add ("snap", "Snap to zero");
    chopRow->add ("reverse_all", "Reverse all");
    addAndMakeVisible (*chopRow);

    // ---- waveform + pads
    wave.onSelect = [this] (int i) { select (i); };
    wave.onHint = [this] (const String& t) { hint (t); };
    addAndMakeVisible (wave);
    for (int i = 0; i < 16; ++i)
    {
        auto* pad = pads.add (new Pad (proc, i));
        pad->onSelect = [this] (int sl) { select (sl); };
        pad->onHint = [this] (const String& t) { hint (t); };
        addAndMakeVisible (pad);
    }
    for (int b2 = 0; b2 < 4; ++b2)
    {
        auto* btn = bankBtns.add (new juce::TextButton (String::charToString ((juce::juce_wchar) ('A' + b2)) + "  " + String (b2 * 16 + 1) + "-" + String (b2 * 16 + 16)));
        btn->onClick = [this, b2] { bank = b2; for (auto* pd : pads) { pd->bank = b2; pd->repaint(); } for (int k = 0; k < 4; ++k) bankBtns[k]->setToggleState (k == b2, juce::dontSendNotification); };
        addAndMakeVisible (btn);
    }
    bankBtns[0]->setToggleState (true, juce::dontSendNotification);

    // ---- tabs
    const char* tabNames[] = { "CHOP SETTINGS", "FX RACK", "FLIP + EXPORT" };
    for (int t = 0; t < 3; ++t)
    {
        auto* b2 = tabBtns.add (new juce::TextButton (tabNames[t]));
        b2->onClick = [this, t] { showTab (t); };
        addAndMakeVisible (b2);
    }

    // slice panel
    sliceLabels = { "PITCH", "FINE", "GAIN", "PAN", "FADE IN", "FADE OUT", "TURNTABLE STOP", "SPIN-UP", "TONE" };
    sliceKnob (sPitch, -24, 24, 1, " st", [] (gch::SliceSet& x, double v) { x.pitch = (float) v; });
    sliceKnob (sFine, -100, 100, 1, " ct", [] (gch::SliceSet& x, double v) { x.fine = (float) v; });
    sliceKnob (sGain, -24, 12, 0.1, " dB", [] (gch::SliceSet& x, double v) { x.gainDb = (float) v; });
    sliceKnob (sPan, -1, 1, 0.01, "", [] (gch::SliceSet& x, double v) { x.pan = (float) v; });
    sliceKnob (sAttack, 0, 500, 1, " ms", [] (gch::SliceSet& x, double v) { x.attackMs = (float) v; });
    sliceKnob (sRelease, 1, 1000, 1, " ms", [] (gch::SliceSet& x, double v) { x.releaseMs = (float) v; });
    sliceKnob (sBrake, 0, 2000, 1, " ms", [] (gch::SliceSet& x, double v) { x.brakeMs = (float) v; });
    sliceKnob (sSpin, 0, 1000, 1, " ms", [] (gch::SliceSet& x, double v) { x.spinMs = (float) v; });
    sliceKnob (sTone, 0, 1, 0.01, "", [] (gch::SliceSet& x, double v) { x.tone = (float) v; });
    sPan.textFromValueFunction = [] (double v) { return std::abs (v) < 0.01 ? String ("C") : (v < 0 ? "L " : "R ") + String ((int) std::round (std::abs (v) * 100)); };
    sTone.textFromValueFunction = [] (double v) { return v > 0.995 ? String ("open") : String ((int) (200 * std::pow (100.0, v))) + " Hz"; };
    sBrake.textFromValueFunction = [] (double v) { return v < 1 ? String ("off") : String ((int) v) + " ms"; };
    sSpin.textFromValueFunction = [] (double v) { return v < 1 ? String ("off") : String ((int) v) + " ms"; };
    sRelease.setSkewFactorFromMidPoint (80); sBrake.setSkewFactorFromMidPoint (400); sAttack.setSkewFactorFromMidPoint (40); sSpin.setSkewFactorFromMidPoint (200);
    sReverse.onClick = [this] { const bool v = sReverse.getToggleState(); proc.editSlice (proc.selected, [v] (gch::SliceSet& x) { x.reverse = v; }); };
    sLoop.onClick = [this] { const bool v = sLoop.getToggleState(); proc.editSlice (proc.selected, [v] (gch::SliceSet& x) { x.loop = v; }); };
    sMute.onClick = [this] { const bool v = sMute.getToggleState(); proc.editSlice (proc.selected, [v] (gch::SliceSet& x) { x.mute = v; }); };
    copyAll.onClick = [this] { proc.applyToAll (proc.slices[(size_t) proc.selected]); hint ("Every chop now has chop " + String (proc.selected + 1) + "'s settings."); };
    resetSlice.onClick = [this] { proc.editSlice (proc.selected, [] (gch::SliceSet& x) { x = gch::SliceSet(); }); };
    revOther.onClick = [this] { proc.applySliceOp (gch::opReverseEveryOther); hint ("Every other chop reversed."); };
    randFlip.onClick = [this] { proc.applySliceOp (gch::opRandomFlips); hint ("Random reverses + octave jumps. Click again for another roll."); };
    resetAll.onClick = [this] { proc.applySliceOp (gch::opNone); };
    for (juce::Component* c : { (juce::Component*) &sReverse, (juce::Component*) &sLoop, (juce::Component*) &sMute, (juce::Component*) &copyAll, (juce::Component*) &resetSlice,
                                (juce::Component*) &revOther, (juce::Component*) &randFlip, (juce::Component*) &resetAll })
        slicePanel.addAndMakeVisible (c);
    addAndMakeVisible (slicePanel);

    // fx panel
    auto fx = [&] (const String& t, juce::Colour c, std::vector<std::pair<const char*, const char*>> ids, const String& note = {})
    {
        auto* sec = fxSections.add (new Section (s, t, c));
        for (auto& id : ids) sec->add (id.first, id.second);
        sec->note = note;
        fxPanel.addAndMakeVisible (sec);
        return sec;
    };
    fx ("FILTER", gchui::warm, { { "flt_type", "Type" }, { "flt_cutoff", "Cutoff" }, { "flt_res", "Resonance" } })->columns = 2;
    fx ("LO-FI", gchui::green, { { "lofi_bits", "Bits" }, { "lofi_down", "Downsample" }, { "lofi_mix", "Mix" } });
    fx ("VINYL + TAPE", gchui::pink, { { "crackle", "Crackle" }, { "wow", "Wow" }, { "hiss", "Hiss" }, { "tape", "Tape sat" } })->columns = 2;
    fx ("DELAY (synced)", gchui::accent, { { "delay_div", "Time" }, { "delay_fb", "Feedback" }, { "delay_mix", "Mix" }, { "delay_ping", "Ping-pong" } })->columns = 2;
    fx ("REVERB", gchui::accent2, { { "rev_mix", "Mix" }, { "rev_size", "Size" }, { "rev_damp", "Damping" } });
    fx ("OUTPUT", gchui::textCol, { { "width", "Width" }, { "eq_low", "Low" }, { "eq_high", "High" }, { "out_gain", "Gain" } })->columns = 2;
    addChildComponent (fxPanel);

    // pattern panel
    patStyle.addItemList (gch::patternNames(), 1);
    patStyle.onChange = [this] { proc.patternStyle = patStyle.getSelectedId() - 1; proc.rebuildPattern(); patView.repaint(); };
    patBars.addItem ("1 bar", 1); patBars.addItem ("2 bars", 2); patBars.addItem ("4 bars", 4);
    patBars.onChange = [this] { proc.patternBars = std::max (1, patBars.getSelectedId()); proc.rebuildPattern(); patView.repaint(); };
    patSwing.setSliderStyle (juce::Slider::LinearBar);
    patSwing.setRange (0, 100, 1);
    patSwing.setTextValueSuffix (" % swing");
    patSwing.setColour (juce::Slider::thumbColourId, gchui::green);
    patSwing.onValueChange = [this] { proc.swing = (float) patSwing.getValue() / 100.0f; proc.rebuildPattern(); patView.repaint(); };
    newPat.setColour (juce::TextButton::buttonColourId, gchui::accent.darker (0.3f));
    newPat.onClick = [this] { proc.patternSeed = (juce::uint32) juce::Random::getSystemRandom().nextInt (1 << 30); proc.rebuildPattern(); patView.repaint(); hint ("New flip. Keep clicking until one hits."); };
    play.onClick = [this] { proc.setPlaying (! proc.isPlaying()); play.playing = proc.isPlaying(); play.repaint(); };
    followBtn.onClick = [this] { proc.followHost = followBtn.getToggleState(); };
    followBtn.setVisible (proc.wrapperType != juce::AudioProcessor::wrapperType_Standalone);
    dragMidi = std::make_unique<gchui::DragOut> ("FLIP  (MIDI)", gchui::accent);
    dragMidi->sub = "plays these pads from FL";
    dragMidi->makeFile = [this] { return proc.exportPatternMidi(); };
    dragAudio = std::make_unique<gchui::DragOut> ("FLIP  (AUDIO)", gchui::green);
    dragAudio->sub = "rendered with all FX";
    dragAudio->makeFile = [this] { return proc.exportPatternWav(); };
    dragFull = std::make_unique<gchui::DragOut> ("WHOLE SAMPLE", gchui::accent2);
    dragFull->sub = "matched BPM + key + FX";
    dragFull->makeFile = [this] { return proc.exportFullWav(); };
    for (auto* dd : { dragMidi.get(), dragAudio.get(), dragFull.get() }) { dd->isEnabled = [this] { return proc.numSlices() > 0; }; dd->onHint = [this] (const String& t) { hint (t); }; patPanel.addAndMakeVisible (dd); }
    saveAll.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Folder for the chops", juce::File::getSpecialLocation (juce::File::userMusicDirectory));
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& fc)
        {
            if (! fc.getResult().isDirectory()) return;
            const int n = proc.saveAllSlices (fc.getResult());
            hint ("Saved " + String (n) + " chops to " + fc.getResult().getFullPathName());
        });
    };
    for (juce::Component* c : { (juce::Component*) &patStyle, (juce::Component*) &patBars, (juce::Component*) &patSwing, (juce::Component*) &newPat, (juce::Component*) &play,
                                (juce::Component*) &followBtn, (juce::Component*) &patView, (juce::Component*) &saveAll })
        patPanel.addAndMakeVisible (c);
    addChildComponent (patPanel);

    // ---- perform column
    addAndMakeVisible (platter);
    tapeBtn = std::make_unique<gchui::HoldButton> ("TAPE STOP", proc, "tape_stop");
    spinBtn = std::make_unique<gchui::HoldButton> ("SPIN BACK", proc, "spin_back");
    stutBtn = std::make_unique<gchui::HoldButton> ("STUTTER", proc, "stutter");
    tapeBtn->setTooltip ("Hold: the record slows to a stop. Let go: it spins back up.");
    spinBtn->setTooltip ("DJ backspin: rewinds and stops");
    stutBtn->setTooltip ("Hold: repeats the current bit at the stutter rate");
    tapeBtn->setColour (juce::TextButton::buttonColourId, gchui::pink.darker (0.55f));
    spinBtn->setColour (juce::TextButton::buttonColourId, gchui::accent.darker (0.45f));
    stutBtn->setColour (juce::TextButton::buttonColourId, gchui::warm.darker (0.55f));
    for (auto* b2 : { tapeBtn.get(), spinBtn.get(), stutBtn.get() }) addAndMakeVisible (b2);
    perfSection = std::make_unique<Section> (s, "", gchui::pink);
    perfSection->add ("stutter_rate", "Stutter rate");
    perfSection->add ("brake_time", "Stop time");
    perfSection->add ("spinup_time", "Spin-up");
    perfSection->note = "Automate these in FL to hit them anywhere";
    addAndMakeVisible (*perfSection);
    playSection = std::make_unique<Section> (s, "PLAYBACK", gchui::green);
    playSection->add ("poly", "Voices");
    playSection->add ("trigger", "Trigger");
    playSection->add ("vel", "Velocity");
    playSection->add ("root", "First pad note")->setTextFunction ([] (double v) { return flNote ((int) std::round (v)); });
    playSection->columns = 2;
    addAndMakeVisible (*playSection);

    hintText = "Load a sample, then click the waveform or pads. Drag a pad or the FLIP / WHOLE SAMPLE chips into FL.";
    proc.addChangeListener (this);
    setResizable (true, true);
    setResizeLimits (1180, 820, 1900, 1300);
    setSize (1320, 900);
    showTab (0);
    refresh();
    lastTime = juce::Time::getMillisecondCounterHiRes();
    startTimerHz (30);
}

GhostChopEditor::~GhostChopEditor()
{
    proc.removeChangeListener (this);
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    setLookAndFeel (nullptr);
}

void GhostChopEditor::load (const juce::File& f)
{
    String err;
    if (! proc.loadFile (f, err)) hint (err);
    else hint ("Loaded. Detected " + String (proc.sampleBpm, 1) + " BPM, " + proc.sampleKeyName() + ". Hit MATCH KEY to move it into your key.");
}

bool GhostChopEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files) if (f.endsWithIgnoreCase (".wav") || f.endsWithIgnoreCase (".mp3") || f.endsWithIgnoreCase (".aif") || f.endsWithIgnoreCase (".aiff")
                              || f.endsWithIgnoreCase (".flac") || f.endsWithIgnoreCase (".ogg")) return true;
    return false;
}

void GhostChopEditor::filesDropped (const juce::StringArray& files, int, int) { if (! files.isEmpty()) load (juce::File (files[0])); }

void GhostChopEditor::showTab (int t)
{
    tab = t;
    slicePanel.setVisible (t == 0); fxPanel.setVisible (t == 1); patPanel.setVisible (t == 2);
    for (int i = 0; i < tabBtns.size(); ++i) tabBtns[i]->setToggleState (i == t, juce::dontSendNotification);
}

void GhostChopEditor::select (int slice)
{
    proc.selected = juce::jlimit (0, gch::kMaxSlices - 1, slice);
    if (proc.selected / 16 != bank) bankBtns[proc.selected / 16]->triggerClick();
    refreshSlicePanel();
    wave.repaint();
    for (auto* pd : pads) pd->repaint();
}

void GhostChopEditor::refreshSlicePanel()
{
    const auto& x = proc.slices[(size_t) proc.selected];
    const double vals[] = { x.pitch, x.fine, x.gainDb, x.pan, x.attackMs, x.releaseMs, x.brakeMs, x.spinMs, x.tone };
    for (size_t i = 0; i < sliceKnobs.size(); ++i) sliceKnobs[i]->setValue (vals[i], juce::dontSendNotification);
    sReverse.setToggleState (x.reverse, juce::dontSendNotification);
    sLoop.setToggleState (x.loop, juce::dontSendNotification);
    sMute.setToggleState (x.mute, juce::dontSendNotification);
    slicePanel.repaint();
    repaint (centreArea);
}

void GhostChopEditor::refresh()
{
    bpmLabel.setText (proc.hasSample() ? String (proc.sampleBpm, proc.sampleBpm == std::round (proc.sampleBpm) ? 0 : 1) : String ("--"), juce::dontSendNotification);
    presetBox.setSelectedId (proc.presetIndex + 1, juce::dontSendNotification);
    targetBox.setSelectedId (proc.targetKey + 2, juce::dontSendNotification);
    patStyle.setSelectedId (proc.patternStyle + 1, juce::dontSendNotification);
    patBars.setSelectedId (proc.patternBars, juce::dontSendNotification);
    patSwing.setValue (proc.swing * 100, juce::dontSendNotification);
    followBtn.setToggleState (proc.followHost, juce::dontSendNotification);
    refreshSlicePanel();
    wave.repaint(); patView.repaint();
    for (auto* pd : pads) pd->repaint();
    repaint();
}

void GhostChopEditor::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    platter.tick ((now - lastTime) / 1000.0);
    lastTime = now;
    const int last = proc.lastSlicePlayed();
    for (auto* pd : pads)
    {
        const float target = pd->slice() == last && proc.globalSpeed() > 0.01f ? 1.0f : 0.0f;
        const float g = pd->glow;
        pd->glow = target > g ? target : g * 0.85f;
        if (std::abs (pd->glow - g) > 0.01f) pd->repaint();
    }
    if (play.playing != proc.isPlaying()) { play.playing = proc.isPlaying(); play.repaint(); }
    wave.repaint();
    if (proc.isPlaying() || proc.playheadBeat() >= 0) patView.repaint();
    repaint (stripArea);
}

void GhostChopEditor::paint (juce::Graphics& g)
{
    using namespace gchui;
    g.fillAll (bg);
    g.setFont (font (24.0f, true));
    g.setColour (textCol);
    const float gw = juce::GlyphArrangement::getStringWidth (font (24.0f, true), "GHOST");
    g.drawText ("GHOST", logoArea, juce::Justification::centredLeft);
    g.setColour (warm);
    g.drawText ("CHOP", logoArea.withTrimmedLeft ((int) gw + 2), juce::Justification::centredLeft);
    g.setColour (dimText); g.setFont (font (10.5f, true));
    g.drawText ("by ptwn.ghst.", logoArea.translated (0, 19), juce::Justification::centredLeft);

    // sample name + status
    g.setColour (textCol); g.setFont (font (14.0f, true));
    g.drawFittedText (proc.hasSample() ? proc.sampleName : String ("No sample loaded"), nameArea.removeFromTop (nameArea.getHeight() / 2), juce::Justification::bottomLeft, 1, 0.8f);
    g.setColour (dimText); g.setFont (font (11.5f));
    g.drawFittedText (proc.hasSample() ? String (proc.numSlices()) + " chops  |  " + String (proc.hostBpm(), 0) + " BPM project" + (proc.isRendering() ? "  |  rendering..." : "") : proc.status,
                      nameArea, juce::Justification::topLeft, 1, 0.8f);

    // strip
    panelBox (g, stripArea, 10);
    g.setColour (dimText); g.setFont (font (10.5f, true));
    g.drawText ("SAMPLE BPM", bpmLabel.getBounds().translated (0, -15).withHeight (14), juce::Justification::left);
    g.drawText ("PROJECT", bpmArea.withHeight (14), juce::Justification::left);
    g.setColour (textCol); g.setFont (font (17.0f, true));
    g.drawText (String (proc.hostBpm(), 0), bpmArea.withTrimmedTop (15), juce::Justification::centredLeft);
    auto k = keyArea;
    g.setColour (dimText); g.setFont (font (10.5f, true));
    g.drawText ("SAMPLE KEY", k.removeFromTop (14), juce::Justification::left);
    g.setColour (textCol); g.setFont (font (15.0f, true));
    g.drawText (proc.sampleKeyName() + (proc.hasSample() ? "  (" + String ((int) std::round (proc.key.confidence * 100)) + "%)" : String()), k.removeFromTop (20), juce::Justification::left);
    g.setColour (accent2); g.setFont (font (11.5f, true));
    g.drawText ("now: " + proc.resultingKeyName(), k, juce::Justification::left);
    g.setColour (dimText); g.setFont (font (10.5f, true));
    g.drawText ("TARGET KEY", targetBox.getBounds().translated (0, -15).withHeight (14), juce::Justification::left);
    g.drawText ("PITCH", pitchS.getBounds().translated (0, -15).withHeight (14), juce::Justification::left);
    g.drawText ("FINE", fineS.getBounds().translated (0, -15).withHeight (14), juce::Justification::left);

    // pads + centre + perform frames
    panelBox (g, padsArea, 12);
    panelBox (g, centreArea, 12);
    panelBox (g, perfArea, 12);
    g.setColour (warm); g.setFont (font (13.0f, true));
    g.drawText ("PADS", padsArea.reduced (12, 8).removeFromTop (16), juce::Justification::left);
    g.setColour (pink);
    g.drawText ("TURNTABLE", perfArea.reduced (12, 8).removeFromTop (16), juce::Justification::left);
    if (tab == 0)
    {
        auto t = slicePanel.getBounds().removeFromTop (22);
        g.setColour (sliceColour (proc.selected)); g.setFont (font (15.0f, true));
        g.drawText ("CHOP " + String (proc.selected + 1), t, juce::Justification::left);
        auto d = proc.playData();
        if (d && proc.selected < d->numSlices())
        {
            const double secs = (d->bounds[(size_t) proc.selected + 1] - d->bounds[(size_t) proc.selected]) / d->sr;
            g.setColour (dimText); g.setFont (font (11.5f));
            g.drawText (String (secs * 1000, 0) + " ms  |  " + String (secs * proc.hostBpm() / 60.0, 2) + " beats  |  pad note " + flNote ((int) proc.p ("root") + proc.selected),
                        t.withTrimmedLeft (90), juce::Justification::left);
        }
        g.setColour (dimText); g.setFont (font (10.5f, true));
        for (size_t i = 0; i < sliceKnobs.size(); ++i)
            g.drawFittedText (sliceLabels[(int) i], sliceKnobs[i]->getBounds().translated (slicePanel.getX(), slicePanel.getY() - 14).withHeight (14), juce::Justification::centred, 1, 0.7f);
    }
    g.setColour (accent2.withAlpha (0.9f)); g.setFont (font (12.0f));
    g.drawFittedText (hintText, hintArea, juce::Justification::centredLeft, 2, 0.85f);
}

void GhostChopEditor::resized()
{
    auto r = getLocalBounds().reduced (14, 10);
    // header
    auto h = r.removeFromTop (50);
    logoArea = h.removeFromLeft (180).withTrimmedBottom (12);
    loadBtn.setBounds (h.removeFromLeft (130).withSizeKeepingCentre (130, 34)); h.removeFromLeft (14);
    auto pr = h.removeFromRight (340).withSizeKeepingCentre (340, 32);
    prevPreset.setBounds (pr.removeFromLeft (32)); pr.removeFromLeft (6);
    nextPreset.setBounds (pr.removeFromRight (32)); pr.removeFromRight (6);
    presetBox.setBounds (pr);
    h.removeFromRight (14);
    nameArea = h.withSizeKeepingCentre (h.getWidth(), 40);
    r.removeFromTop (6);

    // tempo + key strip
    stripArea = r.removeFromTop (62);
    {
        auto a = stripArea.reduced (12, 8);
        auto cell = [&] (int w) { auto c = a.removeFromLeft (w); a.removeFromLeft (10); return c; };
        auto bpmCell = cell (150).withTrimmedTop (15);
        bpmLabel.setBounds (bpmCell.removeFromLeft (70).withHeight (30));
        bpmCell.removeFromLeft (4);
        halfBtn.setBounds (bpmCell.removeFromLeft (34).withHeight (30)); bpmCell.removeFromLeft (4);
        dblBtn.setBounds (bpmCell.removeFromLeft (34).withHeight (30));
        bpmArea = cell (70);
        matchBpm->setBounds (cell (170).withTrimmedTop (10));
        mode->setBounds (cell (150));
        speed->setBounds (cell (130));
        a.removeFromLeft (10);
        keyArea = cell (160);
        targetBox.setBounds (cell (170).withTrimmedTop (15).withHeight (30));
        matchKeyBtn.setBounds (cell (110).withTrimmedTop (13).withHeight (34));
        pitchS.setBounds (cell (120).withTrimmedTop (15).withHeight (30));
        fineS.setBounds (a.removeFromLeft (std::min (90, a.getWidth())).withTrimmedTop (15).withHeight (30));
    }
    r.removeFromTop (8);
    wave.setBounds (r.removeFromTop (176));
    r.removeFromTop (8);
    chopRow->setBounds (r.removeFromTop (90));
    r.removeFromTop (8);
    hintArea = r.removeFromBottom (20);
    r.removeFromBottom (6);

    // bottom: pads | centre | perform
    padsArea = r.removeFromLeft (380);
    r.removeFromLeft (10);
    perfArea = r.removeFromRight (270);
    r.removeFromRight (10);
    centreArea = r;
    {
        auto a = padsArea.reduced (10, 8);
        a.removeFromTop (20);
        auto banks = a.removeFromBottom (28);
        const int bw = (banks.getWidth() - 18) / 4;
        for (int i = 0; i < 4; ++i) { bankBtns[i]->setBounds (banks.removeFromLeft (bw)); banks.removeFromLeft (6); }
        a.removeFromBottom (6);
        const int pw = a.getWidth() / 4, ph = a.getHeight() / 4;
        for (int i = 0; i < 16; ++i) pads[i]->setBounds (a.getX() + (i % 4) * pw, a.getY() + (3 - i / 4) * ph, pw, ph); // pad 1 bottom-left like an MPC
    }
    {
        auto a = centreArea.reduced (10, 8);
        auto tabs = a.removeFromTop (30);
        const int tw = tabs.getWidth() / 3;
        for (auto* b : tabBtns) { b->setBounds (tabs.removeFromLeft (tw).reduced (3, 0)); }
        a.removeFromTop (8);
        slicePanel.setBounds (a); fxPanel.setBounds (a); patPanel.setBounds (a);
        // slice panel layout
        auto s = slicePanel.getLocalBounds();
        s.removeFromTop (26);
        auto knobs = s.removeFromTop (std::min (s.getHeight() - 90, 200));
        const int kw = knobs.getWidth() / 5, kh = knobs.getHeight() / 2;
        for (size_t i = 0; i < sliceKnobs.size(); ++i)
            sliceKnobs[i]->setBounds (juce::Rectangle<int> (knobs.getX() + (int) (i % 5) * kw, knobs.getY() + (int) (i / 5) * kh + 14, kw, kh - 14).reduced (6, 0));
        // toggles in the last cell of row 2
        auto tcell = juce::Rectangle<int> (knobs.getX() + 4 * kw, knobs.getY() + kh + 6, kw, kh - 6);
        const int th = tcell.getHeight() / 3;
        sReverse.setBounds (tcell.removeFromTop (th)); sLoop.setBounds (tcell.removeFromTop (th)); sMute.setBounds (tcell);
        s.removeFromTop (8);
        auto row1 = s.removeFromTop (30);
        const int bw = (row1.getWidth() - 16) / 3;
        copyAll.setBounds (row1.removeFromLeft (bw)); row1.removeFromLeft (8);
        resetSlice.setBounds (row1.removeFromLeft (bw)); row1.removeFromLeft (8);
        resetAll.setBounds (row1);
        s.removeFromTop (8);
        auto row2 = s.removeFromTop (30);
        revOther.setBounds (row2.removeFromLeft (row2.getWidth() / 2 - 4)); row2.removeFromLeft (8);
        randFlip.setBounds (row2);
        // fx panel: 3 x 2
        auto f = fxPanel.getLocalBounds();
        const int fw = (f.getWidth() - 16) / 3, fh = (f.getHeight() - 8) / 2;
        for (int i = 0; i < fxSections.size(); ++i)
            fxSections[i]->setBounds (f.getX() + (i % 3) * (fw + 8), f.getY() + (i / 3) * (fh + 8), fw, fh);
        // pattern panel
        auto pp = patPanel.getLocalBounds();
        auto top = pp.removeFromTop (32);
        play.setBounds (top.removeFromLeft (110)); top.removeFromLeft (8);
        patStyle.setBounds (top.removeFromLeft (150)); top.removeFromLeft (8);
        patBars.setBounds (top.removeFromLeft (90)); top.removeFromLeft (8);
        newPat.setBounds (top.removeFromLeft (120)); top.removeFromLeft (8);
        patSwing.setBounds (top.removeFromLeft (std::min (130, top.getWidth())));
        pp.removeFromTop (6);
        auto bottomRow = pp.removeFromBottom (46);
        pp.removeFromBottom (8);
        auto followRow = pp.removeFromBottom (24);
        followBtn.setBounds (followRow.removeFromLeft (140));
        saveAll.setBounds (followRow.removeFromRight (190));
        pp.removeFromBottom (6);
        patView.setBounds (pp);
        const int dw = (bottomRow.getWidth() - 16) / 3;
        dragMidi->setBounds (bottomRow.removeFromLeft (dw)); bottomRow.removeFromLeft (8);
        dragAudio->setBounds (bottomRow.removeFromLeft (dw)); bottomRow.removeFromLeft (8);
        dragFull->setBounds (bottomRow);
    }
    {
        auto a = perfArea.reduced (10, 8);
        a.removeFromTop (20);
        playSection->setBounds (a.removeFromBottom (176)); a.removeFromBottom (8);
        perfSection->setBounds (a.removeFromBottom (96)); a.removeFromBottom (8);
        auto btns = a.removeFromBottom (34); a.removeFromBottom (8);
        const int bw = (btns.getWidth() - 12) / 3;
        tapeBtn->setBounds (btns.removeFromLeft (bw)); btns.removeFromLeft (6);
        spinBtn->setBounds (btns.removeFromLeft (bw)); btns.removeFromLeft (6);
        stutBtn->setBounds (btns);
        platter.setBounds (a.withSizeKeepingCentre (std::min (a.getWidth(), a.getHeight()), std::min (a.getWidth(), a.getHeight())));
    }
}
