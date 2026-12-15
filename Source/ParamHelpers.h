/*
  ------------------------------------------------------------------------------
    ParamHelpers.h

    Reading and writing parameters from the editor by ID, always through the
    host (setValueNotifyingHost, inside a change gesture), so a gesture on the
    spectrum display or the band meter is recorded as automation exactly like
    a knob turn. Message thread.

    Author: Olivier Doaré, github.com/odoare
    (c) 2026 Olivier Doaré
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ------------------------------------------------------------------------------
*/

#pragma once

#include <JuceHeader.h>
#include "ParamIDs.h"

namespace flyball::params
{

/** The suffixes of every band parameter, in declaration order. */
inline const std::array<const char*, 23>& bandSuffixes()
{
    static const std::array<const char*, 23> s {
        ids::on, ids::type, ids::freq, ids::q, ids::gain, ids::slope, ids::dyn, ids::mode,
        ids::threshold, ids::ratio, ids::knee, ids::attack, ids::release, ids::range,
        ids::detection, ids::rmsWindow, ids::blend, ids::sidechain, ids::detFilter,
        ids::detFreq, ids::detQ, ids::listen, ids::channels };
    return s;
}

inline float get (juce::AudioProcessorValueTreeState& apvts, const juce::String& id)
{
    if (auto* v = apvts.getRawParameterValue (id))
        return v->load();
    return 0.0f;
}

inline float getBand (juce::AudioProcessorValueTreeState& apvts, int band, const char* suffix)
{
    return get (apvts, bandParamId (band, suffix));
}

/** Sets a parameter (in its own units); call between begin() and end(). */
inline void set (juce::AudioProcessorValueTreeState& apvts, const juce::String& id, float value)
{
    if (auto* p = apvts.getParameter (id))
        p->setValueNotifyingHost (p->convertTo0to1 (value));
}

inline void begin (juce::AudioProcessorValueTreeState& apvts, const juce::String& id)
{
    if (auto* p = apvts.getParameter (id))
        p->beginChangeGesture();
}

inline void end (juce::AudioProcessorValueTreeState& apvts, const juce::String& id)
{
    if (auto* p = apvts.getParameter (id))
        p->endChangeGesture();
}

/** A one-off change, its own gesture. */
inline void setOnce (juce::AudioProcessorValueTreeState& apvts, const juce::String& id, float value)
{
    begin (apvts, id);
    set (apvts, id, value);
    end (apvts, id);
}

inline void setBandOnce (juce::AudioProcessorValueTreeState& apvts, int band, const char* suffix, float value)
{
    setOnce (apvts, bandParamId (band, suffix), value);
}

/** Every parameter of `band` back to its default (on included). */
inline void resetBand (juce::AudioProcessorValueTreeState& apvts, int band)
{
    for (auto* suffix : bandSuffixes())
        if (auto* p = apvts.getParameter (bandParamId (band, suffix)))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->getDefaultValue());
            p->endChangeGesture();
        }
}

} // namespace flyball::params
