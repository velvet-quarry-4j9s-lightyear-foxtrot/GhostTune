#pragma once
// Shared knob / combo / toggle bound to an APVTS parameter, plus a titled panel that lays them out.
#include "GhostUI.h"

namespace ghostui2
{
class ParamControl : public juce::Component
{
public:
    ParamControl (juce::AudioProcessorValueTreeState&, const juce::String& id, const juce::String& label = {}, juce::Colour c = accent, bool choiceAsKnob = false);
    void resized() override;
    void paint (juce::Graphics&) override;
    enum class Kind { knob, combo, toggle } kind = Kind::knob;
    void setTextFunction (std::function<juce::String (double)> f) { slider.textFromValueFunction = std::move (f); slider.updateText(); }
    void setLabel (const juce::String& l) { label = l; if (kind == Kind::toggle) toggle.setButtonText (l); repaint(); }
private:
    juce::String label;
    juce::Slider slider; juce::ComboBox combo; juce::ToggleButton toggle;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sA;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> cA;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bA;
};

class Section : public juce::Component
{
public:
    Section (juce::AudioProcessorValueTreeState& s, const juce::String& t, juce::Colour c) : apvts (s), title (t), colour (c) {}
    ParamControl* add (const juce::String& id, const juce::String& label = {}, bool choiceAsKnob = false);
    void addComp (juce::Component* c) { comps.push_back (c); addAndMakeVisible (c); }
    void paint (juce::Graphics&) override;
    void resized() override;
    int columns = 0;
    juce::String note;
    std::vector<juce::Component*> comps;
private:
    juce::AudioProcessorValueTreeState& apvts;
    juce::String title; juce::Colour colour;
    std::vector<std::unique_ptr<ParamControl>> owned;
};

// ================================================================== param control / section
inline ParamControl::ParamControl (juce::AudioProcessorValueTreeState& s, const juce::String& id, const juce::String& lab, juce::Colour c, bool choiceAsKnob)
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
            if (unit == "Hz") return v >= 1000 ? juce::String (v / 1000.0, 1) + " kHz" : juce::String ((int) v) + " Hz";
            if (unit == "s") return v < 1 ? juce::String ((int) std::round (v * 1000)) + " ms" : juce::String (v, 2) + " s";
            if (unit == "ms") return juce::String ((int) std::round (v)) + " ms";
            if (unit == "dB") return juce::String (v, 1) + " dB";
            if (unit == "ct") return juce::String ((int) std::round (v)) + " ct";
            if (unit == "bit") return juce::String (v, 1) + " bit";
            if (r.end <= 2.0f && r.start >= 0) return juce::String ((int) std::round (v * 100)) + " %";
            return juce::String (v, 2);
        };
    }
    slider.updateText();
}

inline void ParamControl::paint (juce::Graphics& g)
{
    if (kind == Kind::toggle || label.isEmpty()) return;
    g.setColour (dimText); g.setFont (font (10.5f, true));
    g.drawFittedText (label, getLocalBounds().removeFromTop (14), juce::Justification::centred, 1, 0.7f);
}

inline void ParamControl::resized()
{
    auto r = getLocalBounds();
    if (kind == Kind::toggle) { toggle.setBounds (r.withSizeKeepingCentre (r.getWidth(), std::min (26, r.getHeight()))); return; }
    if (label.isNotEmpty()) r.removeFromTop (14);
    if (kind == Kind::combo) { combo.setBounds (r.withSizeKeepingCentre (r.getWidth() - 2, std::min (28, r.getHeight()))); return; }
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, r.getWidth(), 15);
    slider.setBounds (r);
}

inline ParamControl* Section::add (const juce::String& id, const juce::String& label, bool choiceAsKnob)
{
    owned.push_back (std::make_unique<ParamControl> (apvts, id, label, colour, choiceAsKnob));
    addComp (owned.back().get());
    return owned.back().get();
}

inline void Section::paint (juce::Graphics& g)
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

inline void Section::resized()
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

} // namespace ghostui2
