/*
  ------------------------------------------------------------------------------
    ParamIDs.h

    Every APVTS parameter of Flyball: identifiers, ranges, defaults, choice
    lists and the text they display, in one place.

    Band parameters are "b<n>_<suffix>" with n from 1 to numBands (b1_freq,
    b8_thr, ...). They are generated, but the scheme is part of the saved
    state: never renumber a band, rename a suffix, or reorder a choice list
    (choices are stored as indices; extend them at the tail only).

    The band count itself is flyball::numBands (dsp/DynamicEqEngine.h).

    Author: Olivier Doaré, github.com/odoare
    (c) 2026 Olivier Doaré
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ------------------------------------------------------------------------------
*/

#pragma once

#include <JuceHeader.h>
#include "dsp/DynamicEqEngine.h"

namespace flyball
{

namespace ids
{
    inline constexpr const char* inGain    = "inGain";      // dB
    inline constexpr const char* outGain   = "outGain";     // dB
    inline constexpr const char* mix       = "mix";         // %
    inline constexpr const char* lookahead = "lookahead";   // ms
    inline constexpr const char* oversampling = "os";       // choice
    inline constexpr const char* bypass    = "bypass";      // bool

    // Band suffixes
    inline constexpr const char* on        = "on";
    inline constexpr const char* type      = "type";
    inline constexpr const char* freq      = "freq";
    inline constexpr const char* q         = "q";
    inline constexpr const char* gain      = "gain";
    inline constexpr const char* slope     = "slope";
    inline constexpr const char* dyn       = "dyn";
    inline constexpr const char* mode      = "mode";
    inline constexpr const char* threshold = "thr";
    inline constexpr const char* ratio     = "ratio";
    inline constexpr const char* knee      = "knee";
    inline constexpr const char* attack    = "att";
    inline constexpr const char* release   = "rel";
    inline constexpr const char* range     = "range";
    inline constexpr const char* detection = "det";
    inline constexpr const char* rmsWindow = "rmsw";
    inline constexpr const char* blend     = "blend";
    inline constexpr const char* sidechain = "sc";
    inline constexpr const char* detFilter = "dfilt";
    inline constexpr const char* detFreq   = "dfreq";
    inline constexpr const char* detQ      = "dq";
    inline constexpr const char* listen    = "listen";
    inline constexpr const char* channels  = "chan";
}

/** "b<band + 1>_<suffix>", band from 0. */
inline juce::String bandParamId (int band, const char* suffix)
{
    return "b" + juce::String (band + 1) + "_" + suffix;
}

//==============================================================================
// Ranges

inline constexpr float minFreq = 20.0f, maxFreq = 20000.0f;
inline constexpr float minQ = 0.1f, maxQ = 18.0f;
inline constexpr float maxGainDb = 24.0f;
inline constexpr float minThresholdDb = -60.0f;
inline constexpr float maxRangeDb = 24.0f;
inline constexpr float maxKneeDb = 24.0f;
inline constexpr float maxLookaheadMs = 10.0f;

/** The ratio's top end stands for infinity ("inf:1"). Stored as this value;
    anything at or above ratioInfinityFrom reads as infinite. */
inline constexpr float ratioInfinity = 30.0f;
inline constexpr float ratioInfinityFrom = 25.0f;
inline constexpr float maxFiniteRatio = 20.0f;

/** Default frequencies of the bands, spread over the spectrum. */
inline float defaultBandFreq (int band)
{
    static constexpr float f[] = { 50.0f, 120.0f, 300.0f, 700.0f, 1500.0f, 3500.0f, 7000.0f, 14000.0f };
    return band < (int) std::size (f) ? f[band]
                                      : minFreq * std::pow (maxFreq / minFreq, (band + 0.5f) / (float) numBands);
}

//==============================================================================
// Choice lists (stored as indices: extend at the tail only)

inline const juce::StringArray& typeNames()
{
    static const juce::StringArray a { "Bell", "Low shelf", "High shelf", "High-pass", "Low-pass" };
    return a;
}

inline const juce::StringArray& slopeNames()
{
    static const juce::StringArray a { "12 dB/oct", "24 dB/oct", "48 dB/oct" };
    return a;
}

inline const juce::StringArray& modeNames()
{
    static const juce::StringArray a { "Compress", "Expand", "Upward compress", "Upward expand" };
    return a;
}

inline const juce::StringArray& detectionNames()
{
    static const juce::StringArray a { "Peak", "RMS" };
    return a;
}

inline const juce::StringArray& sidechainNames()
{
    static const juce::StringArray a { "Internal", "External" };
    return a;
}

inline const juce::StringArray& detFilterNames()
{
    static const juce::StringArray a { "Band-matched", "Custom" };
    return a;
}

inline const juce::StringArray& channelNames()
{
    static const juce::StringArray a { "Stereo", "Left", "Right", "Mid", "Side" };
    return a;
}

/** Short badge of a channel mode, drawn on the band's node. */
inline const char* channelBadge (ChannelMode m)
{
    switch (m)
    {
        case ChannelMode::left:  return "L";
        case ChannelMode::right: return "R";
        case ChannelMode::mid:   return "M";
        case ChannelMode::side:  return "S";
        case ChannelMode::stereo: break;
    }
    return "";
}

inline const juce::StringArray& oversamplingNames()
{
    static const juce::StringArray a { "Off", "2x", "4x" };
    return a;
}

//==============================================================================
// Display text

inline juce::String freqText (float hz)
{
    return hz >= 1000.0f ? juce::String (hz / 1000.0f, hz >= 10000.0f ? 1 : 2) + " kHz"
                         : juce::String (juce::roundToInt (hz)) + " Hz";
}

inline juce::String dbText (float db, int decimals = 1)
{
    return (db > 0.0f ? "+" : "") + juce::String (db, decimals) + " dB";
}

inline juce::String msText (float ms)
{
    return ms < 1.0f ? juce::String (ms, 2) + " ms"
                     : (ms < 100.0f ? juce::String (ms, 1) + " ms" : juce::String (juce::roundToInt (ms)) + " ms");
}

inline juce::String ratioText (float r)
{
    return r >= ratioInfinityFrom ? juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x9e:1"))
                                  : juce::String (r, r < 10.0f ? 1 : 0) + ":1";
}

} // namespace flyball
