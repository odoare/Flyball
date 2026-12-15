/*
  ------------------------------------------------------------------------------
    Theme.h

    Flyball's colour scheme and control styling: everything that decides how
    the plugin looks lives here, not as literals scattered through the
    components.

    The identity is the band colours: eight hues around the wheel, from coral
    through amber, lime, teal and sky to violet and rose, so neighbouring
    bands stay told apart on the curve, on their nodes, on the band selector
    and on the band panel's knobs. The house accent (the top-bar hairline,
    the preset chrome, the global controls) is a warm amber, distinct from
    every band.

    Author: Olivier Doaré, github.com/odoare
    (c) 2026 Olivier Doaré
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ------------------------------------------------------------------------------
*/

#pragma once

#include <JuceHeader.h>
#include "ParamIDs.h"

namespace flyball::theme
{
    inline const juce::String displayName { "Flyball" };

    inline const juce::Colour accent     { 0xffffb347 };   // warm amber

    inline const juce::Colour background { 0xff15131a };
    inline const juce::Colour panel      { 0xff1f1c26 };
    inline const juce::Colour panelLine  { 0xff3a3546 };
    inline const juce::Colour plotBack   { 0xff0c0b10 };
    inline const juce::Colour grid       { 0x40686078 };
    inline const juce::Colour gridZero   { 0x90787090 };
    inline const juce::Colour text       { 0xffe6e2ec };
    inline const juce::Colour dimText    { 0xff9c96aa };
    inline const juce::Colour splashBg   { 0xff131219 };   // splash.jpg's own background
    inline const juce::Colour topBarBg   { 0xff0e0c12 };
    inline const juce::Colour knobBody   { 0xff2a2733 };

    inline const juce::Colour spectrumIn  { 0xff5a6a8c };   // faint fill
    inline const juce::Colour spectrumOut { 0xffb8c4e0 };   // brighter line
    inline const juce::Colour spectrumSc  { 0xffd07ad0 };
    inline const juce::Colour staticCurve { 0xff8a8496 };
    inline const juce::Colour liveCurve   { 0xffffe0a8 };
    inline const juce::Colour warning     { 0xffff6a4a };

    inline const juce::Colour cut   { 0xffff6a5a };
    inline const juce::Colour boost { 0xff5ad68a };

    /** The colour of band `band` (0-based). */
    inline juce::Colour bandColour (int band) noexcept
    {
        static const juce::Colour c[] = {
            juce::Colour (0xffff7a6b), juce::Colour (0xffffa94d), juce::Colour (0xffe6d84a),
            juce::Colour (0xff8ce05a), juce::Colour (0xff3fd6b0), juce::Colour (0xff4cb4ff),
            juce::Colour (0xff9b86ff), juce::Colour (0xffff74c0) };
        return c[(size_t) band % std::size (c)];
    }

    inline void paintBackground (juce::Graphics& g, juce::Rectangle<float> b)
    {
        juce::ColourGradient grad (background.brighter (0.06f), b.getTopLeft(),
                                   background.darker (0.3f), b.getBottomRight(), false);
        g.setGradientFill (grad);
        g.fillRect (b);
    }

    /** The house knob styling: dark disc body, accent on the value arc, the
        outline and the pointer (see the fxme-juce-controls skill). */
    inline void styleKnob (juce::Slider& s, juce::Colour a)
    {
        s.setColour (juce::Slider::rotarySliderFillColourId,    knobBody);
        s.setColour (juce::Slider::rotarySliderOutlineColourId, a.darker (1.6f));
        s.setColour (juce::Slider::trackColourId,               a);
        s.setColour (juce::Slider::thumbColourId,               a.brighter (0.4f));
        s.setColour (juce::Slider::textBoxTextColourId,         text);
    }

    inline void styleCombo (juce::ComboBox& c, juce::Colour a)
    {
        c.setColour (juce::ComboBox::backgroundColourId, panel);
        c.setColour (juce::ComboBox::outlineColourId,    a.darker (1.2f));
        c.setColour (juce::ComboBox::textColourId,       text);
        c.setColour (juce::ComboBox::arrowColourId,      a);
    }

    inline void styleToggle (fxme::AccentToggle& t, juce::Colour a)
    {
        t.setAccent (a, text, knobBody);
    }

    // Geometry
    inline constexpr int topBarHeight    = 54;
    inline constexpr int globalColumnWidth = 156;
    inline constexpr int bandStripHeight = 236;
    inline constexpr int margin          = 8;

    inline constexpr int minEditorWidth  = 1060;
    inline constexpr int minEditorHeight = 720;
    inline constexpr int defaultWidth    = 1200;
    inline constexpr int defaultHeight   = 800;

} // namespace flyball::theme
