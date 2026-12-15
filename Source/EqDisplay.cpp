/*
  ------------------------------------------------------------------------------
    EqDisplay.cpp

    See EqDisplay.h.

    Author: Olivier Doaré, github.com/odoare
    (c) 2026 Olivier Doaré
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ------------------------------------------------------------------------------
*/

#include "EqDisplay.h"
#include "ParamHelpers.h"
#include "Theme.h"

using namespace flyball;

namespace
{
    constexpr float specMinDb = -96.0f, specMaxDb = 0.0f;
    constexpr float nodeRadius = 8.0f;
    constexpr int fftOrders[] = { 11, 12, 13 };
    constexpr float averagingSeconds[] = { 0.0f, 0.1f, 0.3f, 1.0f };
    constexpr float tilts[] = { 0.0f, 3.0f, 4.5f };
    constexpr float eqRanges[] = { 12.0f, 24.0f, 36.0f };
    constexpr float holdFallDbPerSecond = 12.0f;

    const juce::Identifier vFft ("fft"), vAvg ("avg"), vTilt ("tilt"), vHold ("hold"),
                           vIn ("showIn"), vOut ("showOut"), vSc ("showSc"), vRange ("eqRange"),
                           vSelected ("selected");

    juce::String typeShort (BandType t)
    {
        switch (t)
        {
            case BandType::bell:      return "Bell";
            case BandType::lowShelf:  return "Low shelf";
            case BandType::highShelf: return "High shelf";
            case BandType::highPass:  return "High-pass";
            case BandType::lowPass:   return "Low-pass";
        }
        return {};
    }
}

//==============================================================================
EqDisplay::EqDisplay (FlyballAudioProcessor& p)
    : processor (p), apvts (p.getAPVTS())
{
    for (int i = 0; i < numCurvePoints; ++i)
        curveFreqs[(size_t) i] = minFreq * std::pow (maxFreq / minFreq, (float) i / (float) (numCurvePoints - 1));

    inDb.fill (-150.0f);
    outDb.fill (-150.0f);
    scDb.fill (-150.0f);
    inHold.fill (-150.0f);
    outHold.fill (-150.0f);

    loadViewSettings();
    setOpaque (true);
    setWantsKeyboardFocus (false);
    readBands();
    computeCurves();
    startTimerHz (30);
}

EqDisplay::~EqDisplay()
{
    stopTimer();
}

void EqDisplay::setSelectedBand (int band)
{
    band = juce::jlimit (0, numBands - 1, band);
    if (band == selected)
        return;
    selected = band;
    processor.getViewState().setProperty (vSelected, selected, nullptr);
    repaint();
}

//==============================================================================
void EqDisplay::loadViewSettings()
{
    auto v = processor.getViewState();
    fftIndex       = juce::jlimit (0, 2, (int) v.getProperty (vFft, fftIndex));
    averagingIndex = juce::jlimit (0, 3, (int) v.getProperty (vAvg, averagingIndex));
    tiltIndex      = juce::jlimit (0, 2, (int) v.getProperty (vTilt, tiltIndex));
    hold           = (bool) v.getProperty (vHold, hold);
    showIn         = (bool) v.getProperty (vIn, showIn);
    showOut        = (bool) v.getProperty (vOut, showOut);
    showSc         = (bool) v.getProperty (vSc, showSc);
    eqRangeIndex   = juce::jlimit (0, 2, (int) v.getProperty (vRange, eqRangeIndex));
    selected       = juce::jlimit (0, numBands - 1, (int) v.getProperty (vSelected, 0));
}

void EqDisplay::saveViewSettings()
{
    auto v = processor.getViewState();
    v.setProperty (vFft, fftIndex, nullptr);
    v.setProperty (vAvg, averagingIndex, nullptr);
    v.setProperty (vTilt, tiltIndex, nullptr);
    v.setProperty (vHold, hold, nullptr);
    v.setProperty (vIn, showIn, nullptr);
    v.setProperty (vOut, showOut, nullptr);
    v.setProperty (vSc, showSc, nullptr);
    v.setProperty (vRange, eqRangeIndex, nullptr);
}

//==============================================================================
void EqDisplay::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    const float seconds = lastFrameMs > 0.0 ? (float) juce::jlimit (0.001, 0.5, (now - lastFrameMs) * 0.001) : 1.0f / 30.0f;
    lastFrameMs = now;

    updateSpectra (seconds);
    readBands();
    computeCurves();
    repaint();
}

void EqDisplay::updateSpectra (float seconds)
{
    const int size = 1 << fftOrders[fftIndex];
    if (size != analyzerSize)
    {
        for (auto* a : { &inAnalyzer, &outAnalyzer, &scAnalyzer })
            a->setFftSize (size);
        analyzerSize = size;
        inHold.fill (-150.0f);
        outHold.fill (-150.0f);
    }

    const double sr = processor.getTapSampleRate();
    const float tau = averagingSeconds[averagingIndex];
    const float weight = tau <= 0.0f ? 1.0f : 1.0f - std::exp (-seconds / tau);
    using Mode = fxme::SpectrumAnalyzer::Mode;

    if (showIn)
        inAnalyzer.update (processor.getInputTap(), inDb, sr, Mode::average, weight);
    if (showOut)
        outAnalyzer.update (processor.getOutputTap(), outDb, sr, Mode::average, weight);
    if (showSc && processor.isSidechainInUse())
        scAnalyzer.update (processor.getSidechainTap(), scDb, sr, Mode::average, weight);

    if (hold)
    {
        const float fall = holdFallDbPerSecond * seconds;
        for (int i = 0; i < numSpec; ++i)
        {
            inHold[(size_t) i]  = juce::jmax (inDb[(size_t) i], inHold[(size_t) i] - fall);
            outHold[(size_t) i] = juce::jmax (outDb[(size_t) i], outHold[(size_t) i] - fall);
        }
    }
}

void EqDisplay::readBands()
{
    for (int b = 0; b < numBands; ++b)
    {
        auto& v = bands[(size_t) b];
        v.on        = params::getBand (apvts, b, ids::on) > 0.5f;
        v.type      = (BandType) juce::jlimit (0, 4, (int) params::getBand (apvts, b, ids::type));
        v.freq      = params::getBand (apvts, b, ids::freq);
        v.q         = params::getBand (apvts, b, ids::q);
        v.gainDb    = params::getBand (apvts, b, ids::gain);
        v.slope     = (int) params::getBand (apvts, b, ids::slope);
        v.dynamic   = params::getBand (apvts, b, ids::dyn) > 0.5f && hasDynamics (v.type);
        v.mode      = (fxme::DynamicsMode) juce::jlimit (0, 3, (int) params::getBand (apvts, b, ids::mode));
        v.rangeDb   = params::getBand (apvts, b, ids::range);
        v.thresholdDb = params::getBand (apvts, b, ids::threshold);
        v.channels  = processor.getNumMainChannels() > 1
                        ? (ChannelMode) juce::jlimit (0, 4, (int) params::getBand (apvts, b, ids::channels))
                        : ChannelMode::stereo;
        v.listening = params::getBand (apvts, b, ids::listen) > 0.5f && hasDynamics (v.type);
        v.dynDb     = hasDynamics (v.type) ? processor.getBandDynamicGainDb (b) : 0.0f;
        v.liveDb    = hasDynamics (v.type) ? processor.getBandAppliedGainDb (b) : v.gainDb;
    }
}

float EqDisplay::bandResponseDb (const BandView& b, float gainDb, int i) const
{
    const double f = curveFreqs[(size_t) i];
    const double rate = processor.getTapSampleRate() * (double) (1 << juce::jlimit (0, 2, (int) params::get (apvts, ids::oversampling)));

    switch (b.type)
    {
        case BandType::bell:
            return (float) fxme::RegaliaMitraEq::magnitudeDb (fxme::RegaliaMitraEq::Shape::bell, b.freq, b.q, gainDb, f, rate);
        case BandType::lowShelf:
            return (float) fxme::RegaliaMitraEq::magnitudeDb (fxme::RegaliaMitraEq::Shape::lowShelf, b.freq, b.q, gainDb, f, rate);
        case BandType::highShelf:
            return (float) fxme::RegaliaMitraEq::magnitudeDb (fxme::RegaliaMitraEq::Shape::highShelf, b.freq, b.q, gainDb, f, rate);
        case BandType::highPass:
        case BandType::lowPass:
        {
            const auto t = b.type == BandType::highPass ? fxme::SvfPassCascade::Type::highPass
                                                        : fxme::SvfPassCascade::Type::lowPass;
            const double m = fxme::SvfPassCascade::magnitude (t, fxme::SvfPassCascade::sectionsForSlope (b.slope),
                                                              b.freq, b.q / 0.70710678, f, rate);
            return (float) (20.0 * std::log10 (juce::jmax (1.0e-9, m)));
        }
    }
    return 0.0f;
}

void EqDisplay::computeCurves()
{
    staticCurve.fill (0.0f);
    liveCurve.fill (0.0f);

    for (int b = 0; b < numBands; ++b)
    {
        const auto& v = bands[(size_t) b];
        if (! v.on)
            continue;

        const bool zone = v.dynamic && v.rangeDb > 0.0f;
        const float dir = fxme::isUpwardMode (v.mode) ? 1.0f : -1.0f;

        for (int i = 0; i < numCurvePoints; ++i)
        {
            const float s = bandResponseDb (v, v.gainDb, i);
            staticCurve[(size_t) i] += s;
            liveCurve[(size_t) i] += std::abs (v.liveDb - v.gainDb) < 0.01f ? s : bandResponseDb (v, v.liveDb, i);

            if (zone)
            {
                const float e = bandResponseDb (v, v.gainDb + dir * v.rangeDb, i);
                zoneLo[(size_t) b][(size_t) i] = juce::jmin (s, e);
                zoneHi[(size_t) b][(size_t) i] = juce::jmax (s, e);
            }
        }
    }
}

//==============================================================================
// Geometry

juce::Rectangle<float> EqDisplay::plotArea() const
{
    return getLocalBounds().toFloat().withTrimmedLeft (34.0f).withTrimmedRight (34.0f)
               .withTrimmedTop (6.0f).withTrimmedBottom (18.0f);
}

float EqDisplay::freqToX (float f, juce::Rectangle<float> r) const
{
    return r.getX() + r.getWidth() * std::log (juce::jmax (1.0f, f) / minFreq) / std::log (maxFreq / minFreq);
}

float EqDisplay::xToFreq (float x, juce::Rectangle<float> r) const
{
    const float rel = juce::jlimit (0.0f, 1.0f, (x - r.getX()) / juce::jmax (1.0f, r.getWidth()));
    return minFreq * std::pow (maxFreq / minFreq, rel);
}

float EqDisplay::eqToY (float db, juce::Rectangle<float> r) const
{
    const float range = eqRanges[eqRangeIndex];
    return juce::jmap (db, -range, range, r.getBottom(), r.getY());
}

float EqDisplay::yToEq (float y, juce::Rectangle<float> r) const
{
    const float range = eqRanges[eqRangeIndex];
    return juce::jmap (y, r.getBottom(), r.getY(), -range, range);
}

float EqDisplay::specToY (float db, juce::Rectangle<float> r) const
{
    return juce::jmap (db, specMinDb, specMaxDb, r.getBottom(), r.getY());
}

juce::Point<float> EqDisplay::nodePosition (int band, bool live) const
{
    const auto r = plotArea();
    const auto& v = bands[(size_t) band];
    const float db = hasDynamics (v.type) ? (live ? v.liveDb : v.gainDb) : 0.0f;
    return { freqToX (v.freq, r), juce::jlimit (r.getY(), r.getBottom(), eqToY (db, r)) };
}

int EqDisplay::nodeAt (juce::Point<float> p) const
{
    // The selected band first, so it stays grabbable when nodes overlap.
    if (bands[(size_t) selected].on && nodePosition (selected, false).getDistanceFrom (p) <= nodeRadius + 3.0f)
        return selected;

    int best = -1;
    float bestDist = nodeRadius + 3.0f;
    for (int b = 0; b < numBands; ++b)
    {
        if (! bands[(size_t) b].on)
            continue;
        const float d = nodePosition (b, false).getDistanceFrom (p);
        if (d <= bestDist)
        {
            best = b;
            bestDist = d;
        }
    }
    return best;
}

void EqDisplay::resized() {}

//==============================================================================
// Painting

void EqDisplay::paint (juce::Graphics& g)
{
    g.fillAll (theme::background);
    const auto r = plotArea();

    g.setColour (theme::plotBack);
    g.fillRoundedRectangle (r, 4.0f);

    paintGrid (g, r);

    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (r.toNearestInt());

        // 1-3. Spectra.
        if (showIn)
        {
            paintSpectrum (g, r, inDb, theme::spectrumIn, true, 1.0f);
            if (hold)
                paintSpectrum (g, r, inHold, theme::spectrumIn.withAlpha (0.6f), false, 0.8f);
        }
        if (showOut)
        {
            paintSpectrum (g, r, outDb, theme::spectrumOut.withAlpha (0.75f), false, 1.2f);
            if (hold)
                paintSpectrum (g, r, outHold, theme::spectrumOut.withAlpha (0.35f), false, 0.8f);
        }
        if (showSc && processor.isSidechainInUse())
            paintSpectrum (g, r, scDb, theme::spectrumSc.withAlpha (0.7f), false, 1.0f);

        // 4. Static curve.
        paintCurve (g, r, staticCurve, theme::staticCurve, 1.2f);

        // 5. Dynamic range zones.
        paintZones (g, r);

        // 6. Live curve: a soft glow, then the line.
        paintCurve (g, r, liveCurve, theme::liveCurve.withAlpha (0.18f), 5.0f);
        paintCurve (g, r, liveCurve, theme::liveCurve, 2.0f);

        // 7. Nodes.
        paintNodes (g, r);
        paintReadout (g, r);
    }

    g.setColour (theme::panelLine);
    g.drawRoundedRectangle (r, 4.0f, 1.0f);

    paintBadges (g);
}

void EqDisplay::paintGrid (juce::Graphics& g, juce::Rectangle<float> r) const
{
    g.setFont (juce::FontOptions (10.0f));

    static constexpr int freqs[] = { 20, 30, 40, 50, 60, 70, 80, 90, 100, 200, 300, 400, 500, 600, 700, 800,
                                     900, 1000, 2000, 3000, 4000, 5000, 6000, 7000, 8000, 9000, 10000, 20000 };
    for (int f : freqs)
    {
        const float x = freqToX ((float) f, r);
        const bool major = f == 100 || f == 1000 || f == 10000;
        g.setColour (major ? theme::grid.brighter (0.3f) : theme::grid.withMultipliedAlpha (0.6f));
        g.drawVerticalLine ((int) x, r.getY(), r.getBottom());

        const int lead = f >= 10000 ? f / 10000 : (f >= 1000 ? f / 1000 : (f >= 100 ? f / 100 : f / 10));
        if (lead == 1 || lead == 2 || lead == 5)
        {
            g.setColour (theme::dimText);
            const auto label = f >= 1000 ? juce::String (f / 1000) + "k" : juce::String (f);
            g.drawText (label, juce::Rectangle<float> (x - 20.0f, r.getBottom() + 2.0f, 40.0f, 14.0f),
                        juce::Justification::centred);
        }
    }

    const int range = (int) eqRanges[eqRangeIndex];
    const int step = range <= 12 ? 3 : (range <= 24 ? 6 : 12);
    for (int db = -range; db <= range; db += step)
    {
        const float y = eqToY ((float) db, r);
        g.setColour (db == 0 ? theme::gridZero : theme::grid);
        g.drawHorizontalLine ((int) y, r.getX(), r.getRight());
        g.setColour (theme::dimText);
        g.drawText ((db > 0 ? "+" : "") + juce::String (db),
                    juce::Rectangle<float> (r.getX() - 32.0f, y - 7.0f, 28.0f, 14.0f), juce::Justification::centredRight);
    }

    // The spectrum's own dBFS scale, on the right.
    g.setColour (theme::dimText.withMultipliedAlpha (0.7f));
    for (float db = specMaxDb; db >= specMinDb; db -= 24.0f)
    {
        const float y = specToY (db, r);
        g.drawText (juce::String ((int) db), juce::Rectangle<float> (r.getRight() + 4.0f, y - 7.0f, 30.0f, 14.0f),
                    juce::Justification::centredLeft);
    }
}

void EqDisplay::paintSpectrum (juce::Graphics& g, juce::Rectangle<float> r, const SpecArray& db,
                               juce::Colour colour, bool fill, float thickness) const
{
    const float tilt = tilts[tiltIndex];
    juce::Path p;
    for (int i = 0; i < numSpec; ++i)
    {
        const float f = fxme::SpectrumAnalyzer::pointFreq (i);
        const float level = db[(size_t) i] + tilt * std::log2 (f / 1000.0f);
        const float x = freqToX (f, r);
        const float y = juce::jlimit (r.getY() - 2.0f, r.getBottom() + 2.0f, specToY (level, r));
        if (i == 0)
            p.startNewSubPath (x, y);
        else
            p.lineTo (x, y);
    }

    if (fill)
    {
        juce::Path area (p);
        area.lineTo (r.getRight(), r.getBottom() + 2.0f);
        area.lineTo (r.getX(), r.getBottom() + 2.0f);
        area.closeSubPath();
        g.setGradientFill (juce::ColourGradient (colour.withAlpha (0.35f), 0.0f, r.getY(),
                                                 colour.withAlpha (0.08f), 0.0f, r.getBottom(), false));
        g.fillPath (area);
        g.setColour (colour.withAlpha (0.5f));
        g.strokePath (p, juce::PathStrokeType (thickness));
    }
    else
    {
        g.setColour (colour);
        g.strokePath (p, juce::PathStrokeType (thickness));
    }
}

void EqDisplay::paintCurve (juce::Graphics& g, juce::Rectangle<float> r, const CurveArray& curve,
                            juce::Colour colour, float thickness) const
{
    juce::Path p;
    for (int i = 0; i < numCurvePoints; ++i)
    {
        const float x = freqToX (curveFreqs[(size_t) i], r);
        const float y = juce::jlimit (r.getY() - 4.0f, r.getBottom() + 4.0f, eqToY (curve[(size_t) i], r));
        if (i == 0)
            p.startNewSubPath (x, y);
        else
            p.lineTo (x, y);
    }
    g.setColour (colour);
    g.strokePath (p, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void EqDisplay::paintZones (juce::Graphics& g, juce::Rectangle<float> r) const
{
    for (int b = 0; b < numBands; ++b)
    {
        const auto& v = bands[(size_t) b];
        if (! v.on || ! v.dynamic || v.rangeDb <= 0.0f)
            continue;

        juce::Path p;
        for (int i = 0; i < numCurvePoints; ++i)
        {
            const float x = freqToX (curveFreqs[(size_t) i], r);
            const float y = eqToY (zoneHi[(size_t) b][(size_t) i], r);
            if (i == 0)
                p.startNewSubPath (x, y);
            else
                p.lineTo (x, y);
        }
        for (int i = numCurvePoints - 1; i >= 0; --i)
            p.lineTo (freqToX (curveFreqs[(size_t) i], r), eqToY (zoneLo[(size_t) b][(size_t) i], r));
        p.closeSubPath();

        const auto c = theme::bandColour (b);
        g.setColour (c.withAlpha (b == selected ? 0.22f : 0.12f));
        g.fillPath (p);
        g.setColour (c.withAlpha (0.35f));
        g.strokePath (p, juce::PathStrokeType (0.8f));
    }
}

void EqDisplay::paintNodes (juce::Graphics& g, juce::Rectangle<float> r) const
{
    juce::ignoreUnused (r);
    g.setFont (juce::FontOptions (10.0f, juce::Font::bold));

    auto drawOne = [&] (int b)
    {
        const auto& v = bands[(size_t) b];
        if (! v.on)
            return;

        const auto c = theme::bandColour (b);
        const auto pos = nodePosition (b, false);
        const auto live = nodePosition (b, true);
        const bool isSel = b == selected, isHover = b == hovered;

        // Ghost at the live position, linked while the band moves.
        if (hasDynamics (v.type) && pos.getDistanceFrom (live) > 1.5f)
        {
            g.setColour (c.withAlpha (0.7f));
            g.drawLine ({ pos, live }, 1.5f);
            g.setColour (c.withAlpha (0.35f));
            g.fillEllipse (juce::Rectangle<float> (10.0f, 10.0f).withCentre (live));
            g.setColour (c);
            g.drawEllipse (juce::Rectangle<float> (10.0f, 10.0f).withCentre (live), 1.2f);
        }

        const float rad = nodeRadius + (isSel ? 1.5f : 0.0f) + (isHover ? 1.0f : 0.0f);
        auto circle = juce::Rectangle<float> (2.0f * rad, 2.0f * rad).withCentre (pos);
        if (isSel)
        {
            g.setColour (c.withAlpha (0.25f));
            g.fillEllipse (circle.expanded (5.0f));
        }
        g.setColour (isSel ? c : c.darker (0.5f).withAlpha (0.9f));
        g.fillEllipse (circle);
        g.setColour (isSel ? juce::Colours::white : c.brighter (0.4f));
        g.drawEllipse (circle, isSel ? 1.8f : 1.2f);

        g.setColour (isSel ? juce::Colours::black : juce::Colours::white);
        g.drawText (juce::String (b + 1), circle, juce::Justification::centred);

        // Channel badge.
        if (v.channels != ChannelMode::stereo)
        {
            auto badge = juce::Rectangle<float> (12.0f, 12.0f).withCentre (pos.translated (rad + 3.0f, -rad - 3.0f));
            g.setColour (theme::plotBack);
            g.fillRoundedRectangle (badge, 3.0f);
            g.setColour (c);
            g.drawRoundedRectangle (badge, 3.0f, 1.0f);
            g.drawText (channelBadge (v.channels), badge, juce::Justification::centred);
        }

        // Listening: a ring.
        if (v.listening)
        {
            g.setColour (theme::warning);
            g.drawEllipse (circle.expanded (4.0f), 1.5f);
        }
    };

    for (int b = 0; b < numBands; ++b)
        if (b != selected)
            drawOne (b);
    drawOne (selected);
}

void EqDisplay::paintReadout (juce::Graphics& g, juce::Rectangle<float> r) const
{
    const int b = drag.band >= 0 ? drag.band : hovered;
    if (b < 0 || ! bands[(size_t) b].on)
        return;

    const auto& v = bands[(size_t) b];
    juce::StringArray lines;
    lines.add ("Band " + juce::String (b + 1) + "  " + typeShort (v.type)
               + (v.channels != ChannelMode::stereo ? juce::String ("  (") + channelNames()[(int) v.channels] + ")" : ""));
    lines.add (freqText (v.freq) + "   Q " + juce::String (v.q, 2)
               + (hasDynamics (v.type) ? "   " + dbText (v.gainDb) : juce::String()));
    if (v.dynamic)
    {
        lines.add (juce::String ("Dynamic ") + dbText (v.dynDb) + "   thr " + juce::String (v.thresholdDb, 1) + " dBFS");
    }
    if (drag.band >= 0 && drag.threshold)
        lines.add ("alt-drag: threshold");

    const float w = 210.0f, h = 6.0f + 14.0f * (float) lines.size();
    auto pos = nodePosition (b, false);
    auto box = juce::Rectangle<float> (w, h).withPosition (pos.x + 14.0f, pos.y - h - 10.0f);
    if (box.getRight() > r.getRight() - 4.0f)
        box.setX (pos.x - w - 14.0f);
    if (box.getY() < r.getY() + 4.0f)
        box.setY (pos.y + 14.0f);

    g.setColour (theme::panel.withAlpha (0.92f));
    g.fillRoundedRectangle (box, 4.0f);
    g.setColour (theme::bandColour (b).withAlpha (0.8f));
    g.drawRoundedRectangle (box, 4.0f, 1.0f);
    g.setColour (theme::text);
    g.setFont (juce::FontOptions (11.0f));
    auto t = box.reduced (7.0f, 3.0f);
    for (auto& line : lines)
        g.drawText (line, t.removeFromTop (14.0f), juce::Justification::centredLeft);
}

//==============================================================================
// Badges

std::vector<EqDisplay::BadgeHit> EqDisplay::badgeLayout() const
{
    const auto r = plotArea();
    std::vector<BadgeHit> hits;
    int x = (int) r.getX() + 6;
    const int y = (int) r.getBottom() - 20, h = 15;
    static const std::pair<Badge, int> items[] = { { Badge::fft, 64 }, { Badge::averaging, 66 }, { Badge::tilt, 60 },
                                                   { Badge::hold, 40 }, { Badge::showIn, 30 }, { Badge::showOut, 34 },
                                                   { Badge::showSc, 30 } };
    for (const auto& [badge, w] : items)
    {
        hits.push_back ({ badge, { x, y, w, h } });
        x += w + 4;
    }
    hits.push_back ({ Badge::eqRange, { (int) r.getRight() - 64, y, 58, h } });
    return hits;
}

juce::String EqDisplay::badgeText (Badge b) const
{
    switch (b)
    {
        case Badge::fft:       return "FFT " + juce::String (1 << fftOrders[fftIndex]);
        case Badge::averaging: return averagingIndex == 0 ? juce::String ("Avg off")
                                                          : "Avg " + juce::String (averagingSeconds[averagingIndex], 1) + " s";
        case Badge::tilt:      return "Tilt " + juce::String (tilts[tiltIndex], tiltIndex == 2 ? 1 : 0);
        case Badge::hold:      return "Hold";
        case Badge::showIn:    return "In";
        case Badge::showOut:   return "Out";
        case Badge::showSc:    return "SC";
        case Badge::eqRange:   return juce::String (juce::CharPointer_UTF8 ("\xc2\xb1")) + juce::String ((int) eqRanges[eqRangeIndex]) + " dB";
    }
    return {};
}

bool EqDisplay::badgeActive (Badge b) const
{
    switch (b)
    {
        case Badge::hold:    return hold;
        case Badge::showIn:  return showIn;
        case Badge::showOut: return showOut;
        case Badge::showSc:  return showSc;
        case Badge::fft: case Badge::averaging: case Badge::tilt: case Badge::eqRange: return true;
    }
    return true;
}

void EqDisplay::clickBadge (Badge b)
{
    switch (b)
    {
        case Badge::fft:       fftIndex = (fftIndex + 1) % 3; break;
        case Badge::averaging: averagingIndex = (averagingIndex + 1) % 4; break;
        case Badge::tilt:      tiltIndex = (tiltIndex + 1) % 3; break;
        case Badge::hold:      hold = ! hold; inHold = inDb; outHold = outDb; break;
        case Badge::showIn:    showIn = ! showIn; break;
        case Badge::showOut:   showOut = ! showOut; break;
        case Badge::showSc:    showSc = ! showSc; break;
        case Badge::eqRange:   eqRangeIndex = (eqRangeIndex + 1) % 3; break;
    }
    saveViewSettings();
    repaint();
}

void EqDisplay::paintBadges (juce::Graphics& g) const
{
    g.setFont (juce::FontOptions (10.0f));
    for (const auto& hit : badgeLayout())
    {
        const bool active = badgeActive (hit.badge);
        const bool scMissing = hit.badge == Badge::showSc && ! processor.isSidechainInUse();
        auto r = hit.bounds.toFloat();
        g.setColour (theme::plotBack.withAlpha (0.85f));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (active ? theme::accent.withAlpha (scMissing ? 0.35f : 0.8f) : theme::panelLine);
        g.drawRoundedRectangle (r, 3.0f, 1.0f);
        g.setColour (active && ! scMissing ? theme::text : theme::dimText.withMultipliedAlpha (0.7f));
        g.drawText (badgeText (hit.badge), r, juce::Justification::centred);
    }
}

//==============================================================================
// Mouse

void EqDisplay::mouseDown (const juce::MouseEvent& e)
{
    for (const auto& hit : badgeLayout())
        if (hit.bounds.contains (e.getPosition()))
        {
            clickBadge (hit.badge);
            return;
        }

    const int b = nodeAt (e.position);
    if (b < 0)
        return;

    if (selected != b)
    {
        setSelectedBand (b);
        if (onBandSelected)
            onBandSelected (b);
    }

    if (e.mods.isPopupMenu())
    {
        showBandMenu (b);
        return;
    }

    drag = {};
    drag.band = b;
    drag.threshold = e.mods.isAltDown() && hasDynamics (bands[(size_t) b].type);
    drag.start = e.position;
    drag.startFreq = bands[(size_t) b].freq;
    drag.startGain = bands[(size_t) b].gainDb;
    drag.startThreshold = bands[(size_t) b].thresholdDb;

    if (drag.threshold)
        params::begin (apvts, bandId (b, ids::threshold));
    else
    {
        params::begin (apvts, bandId (b, ids::freq));
        params::begin (apvts, bandId (b, ids::gain));
    }
}

void EqDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (drag.band < 0)
        return;

    const auto r = plotArea();
    const float fine = e.mods.isShiftDown() ? 0.1f : 1.0f;
    const auto delta = e.position - drag.start;
    drag.moved = drag.moved || delta.getDistanceFromOrigin() > 2.0f;
    if (! drag.moved)
        return;

    const int b = drag.band;
    if (drag.threshold)
    {
        // 0.25 dB per pixel (0.025 with shift), up raises it.
        const float thr = juce::jlimit (minThresholdDb, 0.0f, drag.startThreshold - delta.y * 0.25f * fine);
        params::set (apvts, bandId (b, ids::threshold), thr);
        return;
    }

    const float octavesPerPixel = std::log (maxFreq / minFreq) / juce::jmax (1.0f, r.getWidth());
    const float freq = juce::jlimit (minFreq, maxFreq, drag.startFreq * std::exp (delta.x * octavesPerPixel * fine));
    params::set (apvts, bandId (b, ids::freq), freq);

    if (hasDynamics (bands[(size_t) b].type))
    {
        const float dbPerPixel = 2.0f * eqRanges[eqRangeIndex] / juce::jmax (1.0f, r.getHeight());
        const float gain = juce::jlimit (-maxGainDb, maxGainDb, drag.startGain - delta.y * dbPerPixel * fine);
        params::set (apvts, bandId (b, ids::gain), gain);
    }
}

void EqDisplay::mouseUp (const juce::MouseEvent&)
{
    if (drag.band < 0)
        return;

    if (drag.threshold)
        params::end (apvts, bandId (drag.band, ids::threshold));
    else
    {
        params::end (apvts, bandId (drag.band, ids::freq));
        params::end (apvts, bandId (drag.band, ids::gain));
    }
    drag = {};
    repaint();
}

void EqDisplay::mouseMove (const juce::MouseEvent& e)
{
    const int b = nodeAt (e.position);
    if (b != hovered)
    {
        hovered = b;
        setMouseCursor (b >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void EqDisplay::mouseExit (const juce::MouseEvent&)
{
    hovered = -1;
    repaint();
}

void EqDisplay::mouseDoubleClick (const juce::MouseEvent& e)
{
    for (const auto& hit : badgeLayout())
        if (hit.bounds.contains (e.getPosition()))
            return;

    const int b = nodeAt (e.position);
    if (b >= 0)
    {
        params::setBandOnce (apvts, b, ids::on, 0.0f);
        hovered = -1;
        return;
    }

    if (plotArea().contains (e.position))
        createBandAt (e.position);
}

void EqDisplay::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int b = nodeAt (e.position);
    if (b < 0)
        return;

    const float fine = e.mods.isShiftDown() ? 0.15f : 1.0f;
    const float q = juce::jlimit (minQ, maxQ, bands[(size_t) b].q * std::exp ((w.deltaY + w.deltaX) * 1.2f * fine));
    params::setBandOnce (apvts, b, ids::q, q);
}

//==============================================================================
// Editing

void EqDisplay::createBandAt (juce::Point<float> p)
{
    int free = -1;
    for (int b = 0; b < numBands && free < 0; ++b)
        if (! bands[(size_t) b].on)
            free = b;
    if (free < 0)
        return;     // every band is in use

    const auto r = plotArea();
    params::resetBand (apvts, free);
    params::setBandOnce (apvts, free, ids::type, (float) BandType::bell);
    params::setBandOnce (apvts, free, ids::freq, juce::jlimit (minFreq, maxFreq, xToFreq (p.x, r)));
    params::setBandOnce (apvts, free, ids::detFreq, juce::jlimit (minFreq, maxFreq, xToFreq (p.x, r)));
    params::setBandOnce (apvts, free, ids::gain, juce::jlimit (-maxGainDb, maxGainDb, yToEq (p.y, r)));
    params::setBandOnce (apvts, free, ids::on, 1.0f);

    readBands();
    setSelectedBand (free);
    if (onBandSelected)
        onBandSelected (free);
}

void EqDisplay::showBandMenu (int b)
{
    const auto& v = bands[(size_t) b];
    const bool stereo = processor.getNumMainChannels() > 1;
    const int chan = (int) params::getBand (apvts, b, ids::channels);

    juce::PopupMenu typeMenu, modeMenu, chanMenu;
    for (int i = 0; i < typeNames().size(); ++i)
        typeMenu.addItem (100 + i, typeNames()[i], true, (int) v.type == i);
    for (int i = 0; i < modeNames().size(); ++i)
    {
        if (i == 2)
        {
            modeMenu.addSeparator();
            modeMenu.addSectionHeader ("Upward (boost)");
        }
        modeMenu.addItem (200 + i, modeNames()[i], hasDynamics (v.type), (int) v.mode == i);
    }
    for (int i = 0; i < channelNames().size(); ++i)
        chanMenu.addItem (300 + i, channelNames()[i], i == 0 || stereo, chan == i);

    juce::PopupMenu m;
    m.addSectionHeader ("Band " + juce::String (b + 1));
    m.addSubMenu ("Type", typeMenu);
    m.addSubMenu ("Mode", modeMenu, hasDynamics (v.type));
    m.addItem (1, "Dynamic", hasDynamics (v.type), v.dynamic);
    m.addSubMenu ("Channels", chanMenu);
    m.addItem (2, "Detector listen", hasDynamics (v.type), v.listening);
    m.addSeparator();
    m.addItem (3, "Reset band");
    m.addItem (4, "Switch off");

    juce::Component::SafePointer<EqDisplay> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this)
                                               .withMousePosition(),
                     [safe, b] (int result)
    {
        if (safe == nullptr || result == 0)
            return;
        auto& a = safe->apvts;
        if (result >= 300)      params::setBandOnce (a, b, ids::channels, (float) (result - 300));
        else if (result >= 200) params::setBandOnce (a, b, ids::mode, (float) (result - 200));
        else if (result >= 100) params::setBandOnce (a, b, ids::type, (float) (result - 100));
        else if (result == 1)   params::setBandOnce (a, b, ids::dyn, params::getBand (a, b, ids::dyn) > 0.5f ? 0.0f : 1.0f);
        else if (result == 2)   params::setBandOnce (a, b, ids::listen, params::getBand (a, b, ids::listen) > 0.5f ? 0.0f : 1.0f);
        else if (result == 3)
        {
            const float freq = params::getBand (a, b, ids::freq);
            params::resetBand (a, b);
            params::setBandOnce (a, b, ids::freq, freq);
            params::setBandOnce (a, b, ids::on, 1.0f);
        }
        else if (result == 4)   params::setBandOnce (a, b, ids::on, 0.0f);
    });
}
