/*
  ------------------------------------------------------------------------------
    GlobalBar.cpp

    See GlobalBar.h.

    Author: Olivier Doaré, github.com/odoare
    (c) 2026 Olivier Doaré
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#include "GlobalBar.h"
#include "Theme.h"
#include "Tooltips.h"

using namespace dynette;

GlobalBar::GlobalBar (DynetteAudioProcessor& p)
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
    g.drawText ("Oversampling", osLabel, juce::Justification::centredLeft);
    g.drawText ("Compare", abLabel, juce::Justification::centredLeft);
}

void GlobalBar::resized()
{
    auto r = getLocalBounds().reduced (10, 6);
    const int knobW = 78, meterW = 16;

    auto gainGroup = [&] (fxme::FxmeSlider& k, fxme::StereoLevelMeter& m)
    {
        k.setBounds (r.removeFromLeft (knobW));
        r.removeFromLeft (2);
        m.setBounds (r.removeFromLeft (meterW).reduced (0, 6));
        r.removeFromLeft (14);
    };

    gainGroup (inKnob, inMeter);
    mixKnob.setBounds (r.removeFromLeft (knobW));
    lookaheadKnob.setBounds (r.removeFromLeft (knobW));
    r.removeFromLeft (14);

    // Right side: A/B, bypass, oversampling.
    auto right = r.removeFromRight (420);
    gainGroup (outKnob, outMeter);

    auto column = [&right] (int w)
    {
        auto c = right.removeFromLeft (w);
        right.removeFromLeft (14);
        return c.withSizeKeepingCentre (w, 46);
    };

    auto os = column (110);
    osLabel = os.removeFromTop (18);
    osCombo.setBounds (os.removeFromTop (24));

    auto byp = column (90);
    byp.removeFromTop (18);
    bypassToggle.setBounds (byp.removeFromTop (24));

    auto ab = column (150);
    abLabel = ab.removeFromTop (18);
    abBar.setBounds (ab.removeFromTop (24));
}
