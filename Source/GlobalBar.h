/*
  ------------------------------------------------------------------------------
    GlobalBar.h

    The global controls, under the top bar: input gain and its meter, output
    gain and its meter, dry / wet, lookahead, oversampling, bypass, and the
    A/B comparison. (The preset selector is in the top bar.)

    Author: Olivier Doaré, github.com/odoare
    (c) 2026 Olivier Doaré
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"

class GlobalBar : public juce::Component,
                  private juce::Timer
{
public:
    explicit GlobalBar (DynetteAudioProcessor&);
    ~GlobalBar() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    DynetteAudioProcessor& processor;

    fxme::FxmeSlider inKnob, outKnob, mixKnob, lookaheadKnob;
    fxme::StereoLevelMeter inMeter, outMeter;
    juce::ComboBox osCombo;
    fxme::AccentToggle bypassToggle;
    fxme::AbCompareBar abBar;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::unique_ptr<SliderAttachment> inAtt, outAtt, mixAtt, lookaheadAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> osAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAtt;

    juce::Rectangle<int> osLabel, abLabel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GlobalBar)
};
