/*
  ------------------------------------------------------------------------------
    GlobalBar.h

    The global controls, a column on the right of the spectrum: input and
    output gain side by side, each over its vertical meter, then dry / wet and
    lookahead, oversampling, bypass, and the A/B comparison. (The preset
    selector is in the top bar.)

    Author: Olivier Doaré, github.com/odoare
    (c) 2026 Olivier Doaré
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ------------------------------------------------------------------------------
*/

#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"

class GlobalBar : public juce::Component,
                  private juce::Timer
{
public:
    explicit GlobalBar (FlyballAudioProcessor&);
    ~GlobalBar() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    FlyballAudioProcessor& processor;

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
