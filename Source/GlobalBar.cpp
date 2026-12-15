/*
  ------------------------------------------------------------------------------
    GlobalBar.cpp

    See GlobalBar.h.

    Author: Olivier Doaré, github.com/odoare
    (c) 2026 Olivier Doaré
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ------------------------------------------------------------------------------
*/

#include "GlobalBar.h"
#include "Theme.h"
#include "Tooltips.h"

using namespace flyball;

GlobalBar::GlobalBar (FlyballAudioProcessor& p)
    : processor (p), abBar (p.getAbComparison())
{
    auto& apvts = p.getAPVTS();

    auto knob = [this] (fxme::FxmeSlider& k, const juce::String& name, const char* tip)
    {
        k.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.setName (name);
        k.setShowLabel (true);
        k.setTooltip (tip);
        theme::styleKnob (k, theme::accent);
        addAndMakeVisible (k);
    };

    knob (inKnob, "Input", tips::global::inGain);
    knob (outKnob, "Output", tips::global::outGain);
    knob (mixKnob, "Mix", tips::global::mix);
    knob (lookaheadKnob, "Lookahead", tips::global::lookahead);
    inKnob.setCentralValue (0.0);
    outKnob.setCentralValue (0.0);

    inAtt        = std::make_unique<SliderAttachment> (apvts, ids::inGain, inKnob);
    outAtt       = std::make_unique<SliderAttachment> (apvts, ids::outGain, outKnob);
    mixAtt       = std::make_unique<SliderAttachment> (apvts, ids::mix, mixKnob);
    lookaheadAtt = std::make_unique<SliderAttachment> (apvts, ids::lookahead, lookaheadKnob);

    fxme::StereoLevelMeter::Colours mc;
    mc.background = theme::plotBack;
    mc.outline = theme::panelLine;
    mc.bar = theme::accent.withMultipliedSaturation (0.8f);
    for (auto* m : { &inMeter, &outMeter })
    {
        m->setColours (mc);
        addAndMakeVisible (*m);
    }
    inMeter.setTooltip (tips::global::inMeter);
    outMeter.setTooltip (tips::global::outMeter);

    osCombo.addItemList (oversamplingNames(), 1);
    osCombo.setTooltip (tips::global::oversampling);
    theme::styleCombo (osCombo, theme::accent);
    addAndMakeVisible (osCombo);
    osAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (apvts, ids::oversampling, osCombo);

    bypassToggle.setButtonText ("Bypass");
    bypassToggle.setTooltip (tips::global::bypass);
    theme::styleToggle (bypassToggle, theme::warning);
    addAndMakeVisible (bypassToggle);
    bypassAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (apvts, ids::bypass, bypassToggle);

    abBar.setAccentColour (theme::accent, theme::knobBody, theme::text);
    abBar.setTooltips (tips::global::abA, tips::global::abB, tips::global::abCopy);
    addAndMakeVisible (abBar);

    startTimerHz (30);
}

GlobalBar::~GlobalBar()
{
    stopTimer();
}

void GlobalBar::timerCallback()
{
    const int n = processor.getNumMainChannels();
    inMeter.setNumChannels (n);
    outMeter.setNumChannels (n);
    for (int c = 0; c < n; ++c)
    {
        inMeter.update (c, processor.getInputRmsDb (c), processor.takeInputPeakDb (c));
        outMeter.update (c, processor.getOutputRmsDb (c), processor.takeOutputPeakDb (c));
    }
}

void GlobalBar::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (theme::panel);
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (theme::panelLine);
    g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);

    g.setColour (theme::dimText);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText ("Oversampling", osLabel, juce::Justification::centred);
    g.drawText ("Compare", abLabel, juce::Justification::centred);
}

void GlobalBar::resized()
{
    auto r = getLocalBounds().reduced (6);
    const int knobH = 84, labelH = 16, controlH = 22, gap = 8;
    const int half = r.getWidth() / 2, meterW = 18;

    // From the bottom: A/B, bypass, oversampling, then mix and lookahead.
    abBar.setBounds (r.removeFromBottom (controlH));
    abLabel = r.removeFromBottom (labelH);
    r.removeFromBottom (gap);
    bypassToggle.setBounds (r.removeFromBottom (controlH).reduced (12, 0));
    r.removeFromBottom (gap);
    osCombo.setBounds (r.removeFromBottom (controlH).reduced (12, 0));
    osLabel = r.removeFromBottom (labelH);
    r.removeFromBottom (gap);

    auto knobs = r.removeFromBottom (knobH);
    mixKnob.setBounds (knobs.removeFromLeft (half));
    lookaheadKnob.setBounds (knobs);
    r.removeFromBottom (gap);

    // The two gains: knob on top, its meter takes the height left.
    auto gainColumn = [&] (juce::Rectangle<int> column, fxme::FxmeSlider& k, fxme::StereoLevelMeter& m)
    {
        k.setBounds (column.removeFromTop (knobH));
        column.removeFromTop (4);
        m.setBounds (column.withSizeKeepingCentre (meterW, column.getHeight()));
    };
    gainColumn (r.removeFromLeft (half), inKnob, inMeter);
    gainColumn (r, outKnob, outMeter);
}
