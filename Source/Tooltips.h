/*
  ------------------------------------------------------------------------------
    Tooltips.h

    Every hover-help string in the plugin, in one place.

    Sub-namespace per pane. The "?" button in the top bar turns them all on
    and off (see AppSettings.h: uiTooltips). The spectrum display has no
    tooltip of its own (it would get in the way of dragging the nodes): it
    draws a read-out by the hovered node instead.

    Author: Olivier Doaré, github.com/odoare
    (c) 2026 Olivier Doaré
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ------------------------------------------------------------------------------
*/

#pragma once

namespace flyball::tips
{

//==============================================================================
/** Top bar. */
namespace bar
{
    inline constexpr auto tooltips = "Hover help on the controls: on or off.";
    inline constexpr auto gear     = "Settings: the size of the window and everything in it, "
                                     "from 50 to 200 % (for every instance).";
}

//==============================================================================
/** The global controls right of the spectrum (GlobalBar). */
namespace global
{
    inline constexpr auto inGain    = "Input gain, before the bands (and their detectors).";
    inline constexpr auto outGain   = "Output gain, after the bands.";
    inline constexpr auto inMeter   = "Input level after the input gain: RMS bars, peaks held for a second.";
    inline constexpr auto outMeter  = "Output level: RMS bars, peaks held for a second, red over 0 dBFS.";
    inline constexpr auto mix       = "Dry / wet. The dry signal is delayed to stay aligned with the "
                                      "processed one.";
    inline constexpr auto lookahead = "Lookahead: the detectors hear the signal this much before the bands "
                                      "act on it, so fast attacks catch transients. Reported to the host as "
                                      "latency. While it is on, every band detects feedforward (FF <-> FB "
                                      "is forced to FF).";
    inline constexpr auto oversampling = "Oversampling of the bands: keeps the curves accurate for bands "
                                         "near Nyquist. Adds a little latency (reported) and CPU.";
    inline constexpr auto bypass    = "Bypass, with a short crossfade to the delay-compensated dry signal.";
    inline constexpr auto abA       = "Settings A. Switching keeps each side's edits.";
    inline constexpr auto abB       = "Settings B (a copy of A the first time). Switching keeps each side's edits.";
    inline constexpr auto abCopy    = "Copy the side in use onto the other one.";
}

//==============================================================================
/** The band selector over the band panel. */
namespace selector
{
    inline constexpr auto bandFmt = "Band %d: click to show it below. Lit when the band is on.";
    inline constexpr auto onFmt   = "Band %d on / off.";
    inline constexpr auto dynFmt  = "Band %d dynamics on / off.";
}

//==============================================================================
/** The band panel: filter section. */
namespace filter
{
    inline constexpr auto on    = "This band on or off (crossfaded, no click).";
    inline constexpr auto type  = "Bell, low or high shelf (these can be dynamic), or a static high- / "
                                  "low-pass.";
    inline constexpr auto freq  = "The band's frequency (centre of a bell, corner of a shelf or pass).";
    inline constexpr auto q     = "Bandwidth of a bell; slope and resonance of a shelf or pass "
                                  "(0.71 is flat).";
    inline constexpr auto gain  = "Static gain, always applied. The dynamic gain adds to it.";
    inline constexpr auto slope = "Steepness of the high- / low-pass.";
}

//==============================================================================
/** The band panel: dynamic section. */
namespace dynamics
{
    inline constexpr auto on        = "Dynamic: the band's gain follows its detector. Off: a plain static EQ "
                                      "band.";
    inline constexpr auto mode      = "Compress cuts the band when it gets loud, Expand when it gets quiet. "
                                      "The upward modes boost instead.";
    inline constexpr auto threshold = "Threshold, in dBFS of the detector's filtered level (shown on the "
                                      "meter on the right, where it can also be dragged).";
    inline constexpr auto ratio     = "How strongly the gain follows the level past the threshold.";
    inline constexpr auto knee      = "Width of the soft transition around the threshold.";
    inline constexpr auto attack    = "How fast the gain moves away from 0 dB.";
    inline constexpr auto release   = "How fast the gain comes back to 0 dB.";
    inline constexpr auto range     = "The most the dynamic gain may change, in the mode's direction.";
    inline constexpr auto meter     = "Left: the detector's level, with the threshold (drag it). Right: the "
                                      "dynamic gain change.";
}

//==============================================================================
/** The band panel: detection section. */
namespace detection
{
    inline constexpr auto mode      = "Peak follows every sample; RMS averages the power over the RMS window.";
    inline constexpr auto rmsWindow = "Averaging time of RMS detection.";
    inline constexpr auto blend     = "FF <-> FB: what the detector hears. Feedforward, the input; feedback, "
                                      "this band's own output. Forced to FF with an external sidechain or a "
                                      "lookahead.";
    inline constexpr auto blendWarning = "An upward mode fed back from its own output is a positive loop: "
                                         "the range is what keeps it bounded.";
    inline constexpr auto sidechain = "Internal: the plugin's input. External: the sidechain bus.";
    inline constexpr auto filter    = "Band-matched: the detector hears the band's own frequency range. "
                                      "Custom: its own frequency and Q.";
    inline constexpr auto detFreq   = "Centre of the custom detector filter.";
    inline constexpr auto detQ      = "Bandwidth of the custom detector filter.";
    inline constexpr auto listen    = "Listen: hear what the detector hears (the filtered detector signal), "
                                      "to tune it.";
    inline constexpr auto channels  = "What the band acts on: both channels linked, left or right alone, "
                                      "the mid or the side (stereo only).";
}

} // namespace flyball::tips
