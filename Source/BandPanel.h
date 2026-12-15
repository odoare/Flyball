/*
  ------------------------------------------------------------------------------
    BandPanel.h

    Under the spectrum: a selector with one tab per band (its colour, its
    type, on and dynamics switches), and every parameter of the selected band in
    three sections plus its meter:

      Filter      on, type, slope (high- / low-pass only), freq, Q, gain
      Dynamics    dynamic on, mode, threshold, ratio, knee, attack, release,
                  range
      Detection   peak / RMS, RMS window, FF <-> FB blend, sidechain source,
                  detector filter (band-matched or custom, with its freq and
                  Q), listen, channels
      Meter       fxme::DynamicsMeter: the detector's level against the
                  threshold, on the same dBFS scale (the threshold can be
                  dragged there), and the dynamic gain change

    One set of controls serves every band: selecting a band rebinds their
    attachments and recolours them. What applies and what does not (a
    high-pass has no dynamics, RMS window in peak mode, the blend under a
    lookahead or an external sidechain, M/S in mono) is polled from the
    parameters at 15 Hz, so automation and preset loads show up too.

    Author: Olivier Doaré, github.com/odoare
    (c) 2026 Olivier Doaré
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ------------------------------------------------------------------------------
*/

#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"

//==============================================================================
class BandPanel : public juce::Component,
                  private juce::Timer
{
public:
    explicit BandPanel (FlyballAudioProcessor&);
    ~BandPanel() override;

    void setBand (int band);
    int getBand() const noexcept { return band; }

    /** Called when a band tab is clicked. */
    std::function<void (int)> onBandSelected;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    //==========================================================================
    /** The row of band tabs. */
    class Selector : public juce::Component,
                     public juce::TooltipClient
    {
    public:
        explicit Selector (BandPanel& o) : owner (o) {}
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;
        juce::String getTooltipFor (juce::Point<int>) const;
        juce::String getTooltip() override { return getTooltipFor (getMouseXYRelative()); }

    private:
        juce::Rectangle<int> tabBounds (int b) const;
        juce::Rectangle<int> powerBounds (int b) const;
        juce::Rectangle<int> dynBounds (int b) const;
        bool bandHasDynamics (int b) const;
        BandPanel& owner;
    };

    void timerCallback() override;
    void bindBand();
    void updateEnablement();

    void setUpKnob (fxme::FxmeSlider&, const juce::String& name, const char* tip);
    void setUpCombo (juce::ComboBox&, const juce::StringArray& items, const char* tip);
    void setUpToggle (fxme::AccentToggle&, const juce::String& text, const char* tip);

    FlyballAudioProcessor& processor;
    juce::AudioProcessorValueTreeState& apvts;
    int band = 0;

    Selector selector { *this };

    // Filter
    fxme::AccentToggle onToggle;
    juce::ComboBox typeCombo, slopeCombo;
    fxme::FxmeSlider freqKnob, qKnob, gainKnob;

    // Dynamics
    fxme::AccentToggle dynToggle;
    juce::ComboBox modeCombo;
    fxme::FxmeSlider thresholdKnob, ratioKnob, kneeKnob, attackKnob, releaseKnob, rangeKnob;

    // Detection
    juce::ComboBox detectionCombo, sidechainCombo, detFilterCombo, channelsCombo;
    fxme::AccentToggle listenToggle;
    fxme::FxmeSlider rmsKnob, blendKnob, detFreqKnob, detQKnob;

    fxme::DynamicsMeter meter;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAttachment  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::vector<std::unique_ptr<SliderAttachment>> sliderAttachments;
    std::vector<std::unique_ptr<ComboAttachment>> comboAttachments;
    std::vector<std::unique_ptr<ButtonAttachment>> buttonAttachments;

    // Layout, kept for paint
    juce::Rectangle<int> filterArea, dynamicsArea, detectionArea, meterArea;
    bool passBand = false;        // the selected band is a high- or low-pass
    int passState = -1;           // passBand as last applied (-1: not yet)
    bool feedbackWarning = false; // upward mode fed back more than half
    juce::Rectangle<int> warningArea;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BandPanel)
};
