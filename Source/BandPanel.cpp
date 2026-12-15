/*
  ------------------------------------------------------------------------------
    BandPanel.cpp

    See BandPanel.h.

    Author: Olivier Doaré, github.com/odoare
    (c) 2026 Olivier Doaré
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ------------------------------------------------------------------------------
*/

#include "BandPanel.h"
#include "ParamHelpers.h"
#include "Theme.h"
#include "Tooltips.h"

using namespace flyball;

namespace
{
    constexpr int selectorHeight = 30;
    constexpr int titleHeight = 18;
    constexpr int rowHeight = 24;
    constexpr int meterWidth = 100;

    juce::String typeTabText (BandType t)
    {
        switch (t)
        {
            case BandType::bell:      return "Bell";
            case BandType::lowShelf:  return "LS";
            case BandType::highShelf: return "HS";
            case BandType::highPass:  return "HP";
            case BandType::lowPass:   return "LP";
        }
        return {};
    }
}

//==============================================================================
BandPanel::BandPanel (FlyballAudioProcessor& p)
    : processor (p), apvts (p.getAPVTS())
{
    addAndMakeVisible (selector);

    setUpToggle (onToggle, "On", tips::filter::on);
    setUpCombo (typeCombo, typeNames(), tips::filter::type);
    setUpCombo (slopeCombo, slopeNames(), tips::filter::slope);
    setUpKnob (freqKnob, "Freq", tips::filter::freq);
    setUpKnob (qKnob, "Q", tips::filter::q);
    setUpKnob (gainKnob, "Gain", tips::filter::gain);
    gainKnob.setCentralValue (0.0);

    setUpToggle (dynToggle, "Dynamic", tips::dynamics::on);
    // Compress and Expand first, the two common cases; the upward modes
    // under their own heading. The attachment works on item indices, which
    // headings and separators do not count.
    modeCombo.addItem (modeNames()[0], 1);
    modeCombo.addItem (modeNames()[1], 2);
    modeCombo.addSeparator();
    modeCombo.addSectionHeading ("Upward (boost)");
    modeCombo.addItem (modeNames()[2], 3);
    modeCombo.addItem (modeNames()[3], 4);
    modeCombo.setTooltip (tips::dynamics::mode);
    addAndMakeVisible (modeCombo);

    setUpKnob (thresholdKnob, "Threshold", tips::dynamics::threshold);
    setUpKnob (ratioKnob, "Ratio", tips::dynamics::ratio);
    setUpKnob (kneeKnob, "Knee", tips::dynamics::knee);
    setUpKnob (attackKnob, "Attack", tips::dynamics::attack);
    setUpKnob (releaseKnob, "Release", tips::dynamics::release);
    setUpKnob (rangeKnob, "Range", tips::dynamics::range);

    setUpCombo (detectionCombo, detectionNames(), tips::detection::mode);
    setUpCombo (sidechainCombo, sidechainNames(), tips::detection::sidechain);
    setUpCombo (detFilterCombo, detFilterNames(), tips::detection::filter);
    setUpCombo (channelsCombo, channelNames(), tips::detection::channels);
    setUpToggle (listenToggle, "Listen", tips::detection::listen);
    setUpKnob (rmsKnob, "RMS win", tips::detection::rmsWindow);
    setUpKnob (blendKnob, juce::String (juce::CharPointer_UTF8 ("FF \xe2\x86\x94 FB")), tips::detection::blend);
    setUpKnob (detFreqKnob, "Det freq", tips::detection::detFreq);
    setUpKnob (detQKnob, "Det Q", tips::detection::detQ);

    fxme::DynamicsMeter::Colours mc;
    mc.background = theme::plotBack;
    mc.outline = theme::panelLine;
    mc.text = theme::dimText;
    mc.cut = theme::cut;
    mc.boost = theme::boost;
    meter.setColours (mc);
    meter.setLevelRange (minThresholdDb, 0.0f);
    meter.setLabels ("Level", "Gain");
    meter.setTooltip (tips::dynamics::meter);
    meter.onThresholdDragStart = [this] { params::begin (apvts, bandParamId (band, ids::threshold)); };
    meter.onThresholdDrag = [this] (float db)
    {
        params::set (apvts, bandParamId (band, ids::threshold), juce::jlimit (minThresholdDb, 0.0f, db));
    };
    meter.onThresholdDragEnd = [this] { params::end (apvts, bandParamId (band, ids::threshold)); };
    addAndMakeVisible (meter);

    bindBand();
    updateEnablement();
    startTimerHz (15);
}

BandPanel::~BandPanel()
{
    stopTimer();
}

void BandPanel::setUpKnob (fxme::FxmeSlider& k, const juce::String& name, const char* tip)
{
    k.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k.setName (name);
    k.setShowLabel (true);
    k.setTooltip (tip);
    addAndMakeVisible (k);
}

void BandPanel::setUpCombo (juce::ComboBox& c, const juce::StringArray& items, const char* tip)
{
    c.addItemList (items, 1);
    c.setTooltip (tip);
    addAndMakeVisible (c);
}

void BandPanel::setUpToggle (fxme::AccentToggle& t, const juce::String& text, const char* tip)
{
    t.setButtonText (text);
    t.setTooltip (tip);
    addAndMakeVisible (t);
}

//==============================================================================
void BandPanel::setBand (int newBand)
{
    newBand = juce::jlimit (0, numBands - 1, newBand);
    if (newBand == band)
        return;
    band = newBand;
    bindBand();
    updateEnablement();
    repaint();
}

void BandPanel::bindBand()
{
    sliderAttachments.clear();
    comboAttachments.clear();
    buttonAttachments.clear();

    auto id = [this] (const char* suffix) { return bandParamId (band, suffix); };
    auto slider = [this, &id] (fxme::FxmeSlider& s, const char* suffix)
    {
        sliderAttachments.push_back (std::make_unique<SliderAttachment> (apvts, id (suffix), s));
    };
    auto combo = [this, &id] (juce::ComboBox& c, const char* suffix)
    {
        comboAttachments.push_back (std::make_unique<ComboAttachment> (apvts, id (suffix), c));
    };
    auto button = [this, &id] (juce::Button& b, const char* suffix)
    {
        buttonAttachments.push_back (std::make_unique<ButtonAttachment> (apvts, id (suffix), b));
    };

    button (onToggle, ids::on);
    combo (typeCombo, ids::type);
    combo (slopeCombo, ids::slope);
    slider (freqKnob, ids::freq);
    slider (qKnob, ids::q);
    slider (gainKnob, ids::gain);

    button (dynToggle, ids::dyn);
    combo (modeCombo, ids::mode);
    slider (thresholdKnob, ids::threshold);
    slider (ratioKnob, ids::ratio);
    slider (kneeKnob, ids::knee);
    slider (attackKnob, ids::attack);
    slider (releaseKnob, ids::release);
    slider (rangeKnob, ids::range);

    combo (detectionCombo, ids::detection);
    combo (sidechainCombo, ids::sidechain);
    combo (detFilterCombo, ids::detFilter);
    combo (channelsCombo, ids::channels);
    button (listenToggle, ids::listen);
    slider (rmsKnob, ids::rmsWindow);
    slider (blendKnob, ids::blend);
    slider (detFreqKnob, ids::detFreq);
    slider (detQKnob, ids::detQ);

    // The band's colour on everything that belongs to it.
    const auto c = theme::bandColour (band);
    for (auto* k : { &freqKnob, &qKnob, &gainKnob, &thresholdKnob, &ratioKnob, &kneeKnob, &attackKnob,
                     &releaseKnob, &rangeKnob, &rmsKnob, &blendKnob, &detFreqKnob, &detQKnob })
        theme::styleKnob (*k, c);
    for (auto* cb : { &typeCombo, &slopeCombo, &modeCombo, &detectionCombo, &sidechainCombo,
                      &detFilterCombo, &channelsCombo })
        theme::styleCombo (*cb, c);
    for (auto* t : { &onToggle, &dynToggle })
        theme::styleToggle (*t, c);
    theme::styleToggle (listenToggle, theme::warning);

    auto mc = meter.getColours();
    mc.level = c.withMultipliedSaturation (0.7f);
    mc.threshold = c.brighter (0.3f);
    meter.setColours (mc);
}

//==============================================================================
void BandPanel::timerCallback()
{
    updateEnablement();
    selector.repaint();

    const float level = processor.takeBandDetectorLevelDb (band);
    const float thr = params::getBand (apvts, band, ids::threshold);
    const float dynDb = processor.getBandDynamicGainDb (band);
    const bool dynOn = params::getBand (apvts, band, ids::dyn) > 0.5f;
    meter.setGainRange (juce::jmax (6.0f, params::getBand (apvts, band, ids::range)));
    meter.update (level, thr, dynDb, dynOn);
}

void BandPanel::updateEnablement()
{
    const auto type = (BandType) juce::jlimit (0, 4, (int) params::getBand (apvts, band, ids::type));
    const bool pass = ! hasDynamics (type);
    const bool dynOn = params::getBand (apvts, band, ids::dyn) > 0.5f;
    const bool rms = params::getBand (apvts, band, ids::detection) > 0.5f;
    const bool external = params::getBand (apvts, band, ids::sidechain) > 0.5f;
    const bool custom = params::getBand (apvts, band, ids::detFilter) > 0.5f;
    const bool lookahead = params::get (apvts, ids::lookahead) > 0.0f;
    const bool stereo = processor.getNumMainChannels() > 1;
    const auto mode = (fxme::DynamicsMode) juce::jlimit (0, 3, (int) params::getBand (apvts, band, ids::mode));
    const float blend = params::getBand (apvts, band, ids::blend);

    if ((int) pass != passState)
    {
        passState = (int) pass;
        passBand = pass;
        for (juce::Component* c : { (juce::Component*) &dynToggle, (juce::Component*) &modeCombo,
                                    (juce::Component*) &thresholdKnob, (juce::Component*) &ratioKnob,
                                    (juce::Component*) &kneeKnob, (juce::Component*) &attackKnob,
                                    (juce::Component*) &releaseKnob, (juce::Component*) &rangeKnob,
                                    (juce::Component*) &detectionCombo, (juce::Component*) &sidechainCombo,
                                    (juce::Component*) &detFilterCombo, (juce::Component*) &channelsCombo,
                                    (juce::Component*) &listenToggle, (juce::Component*) &rmsKnob,
                                    (juce::Component*) &blendKnob, (juce::Component*) &detFreqKnob,
                                    (juce::Component*) &detQKnob, (juce::Component*) &meter })
            c->setVisible (! pass);
        slopeCombo.setVisible (pass);
        repaint();
    }

    gainKnob.setEnabled (! pass);

    for (juce::Component* c : { (juce::Component*) &modeCombo, (juce::Component*) &thresholdKnob,
                                (juce::Component*) &ratioKnob, (juce::Component*) &kneeKnob,
                                (juce::Component*) &attackKnob, (juce::Component*) &releaseKnob,
                                (juce::Component*) &rangeKnob })
        c->setEnabled (dynOn);

    rmsKnob.setEnabled (rms);
    detFreqKnob.setEnabled (custom);
    detQKnob.setEnabled (custom);

    const bool blendForced = lookahead || external;
    blendKnob.setEnabled (! blendForced);
    blendKnob.setTooltip (! blendForced ? tips::detection::blend
                          : (lookahead ? "FF <-> FB is forced to FF while the lookahead is on."
                                       : "FF <-> FB is forced to FF with an external sidechain."));

    for (int i = 1; i < channelNames().size(); ++i)
        channelsCombo.setItemEnabled (i + 1, stereo);

    const bool warn = ! pass && ! blendForced && fxme::isUpwardMode (mode) && blend > 50.0f;
    if (warn != feedbackWarning)
    {
        feedbackWarning = warn;
        repaint (warningArea);
    }
}

//==============================================================================
void BandPanel::paint (juce::Graphics& g)
{
    const auto c = theme::bandColour (band);

    auto section = [&] (juce::Rectangle<int> area, const juce::String& title)
    {
        auto r = area.toFloat();
        g.setColour (theme::panel);
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (theme::panelLine);
        g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, 1.0f);
        g.setColour (c.withAlpha (0.9f));
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawText (title, area.reduced (10, 0).removeFromTop (titleHeight + 2), juce::Justification::centredLeft);
    };

    const auto bandName = "BAND " + juce::String (band + 1);
    section (filterArea, bandName + "  FILTER");
    section (dynamicsArea, "DYNAMICS");
    section (detectionArea, "DETECTION");
    section (meterArea, "METER");

    if (passBand)
    {
        g.setColour (theme::dimText);
        g.setFont (juce::FontOptions (13.0f));
        g.drawFittedText ("High- and low-pass bands are static: no dynamics, no detection.",
                          dynamicsArea.getUnion (detectionArea).getUnion (meterArea).reduced (20),
                          juce::Justification::centred, 2);
    }

    if (feedbackWarning)
    {
        g.setColour (theme::warning);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        g.drawFittedText (juce::String (juce::CharPointer_UTF8 ("\xe2\x9a\xa0 positive feedback")),
                          warningArea, juce::Justification::centredLeft, 1);
    }
}

void BandPanel::resized()
{
    auto r = getLocalBounds();
    selector.setBounds (r.removeFromTop (selectorHeight));
    r.removeFromTop (6);

    meterArea = r.removeFromRight (meterWidth);
    r.removeFromRight (6);
    // The sections are sized from their knob rows (3, 5 and 4 knobs, plus
    // each section's padding), so every knob gets the same width. Detection
    // takes the few pixels the division leaves.
    const int padding = 16;
    const int knobW = (r.getWidth() - 2 * 6 - 3 * padding) / 12;
    filterArea = r.removeFromLeft (3 * knobW + padding);
    r.removeFromLeft (6);
    dynamicsArea = r.removeFromLeft (5 * knobW + padding);
    r.removeFromLeft (6);
    detectionArea = r;

    auto inner = [] (juce::Rectangle<int> a) { return a.reduced (8, 6).withTrimmedTop (titleHeight); };

    auto knobRow = [knobW] (juce::Rectangle<int> area, std::initializer_list<juce::Component*> knobs)
    {
        for (auto* k : knobs)
            k->setBounds (area.removeFromLeft (knobW).reduced (2, 0));
    };

    // Filter
    {
        auto a = inner (filterArea);
        auto row = a.removeFromTop (rowHeight);
        onToggle.setBounds (row.removeFromLeft (42));
        row.removeFromLeft (6);
        typeCombo.setBounds (row);
        a.removeFromTop (4);
        auto row2 = a.removeFromTop (rowHeight);
        slopeCombo.setBounds (row2.removeFromRight (juce::jmin (row2.getWidth(), 120)));
        a.removeFromTop (4);
        knobRow (a, { &freqKnob, &qKnob, &gainKnob });
    }

    // Dynamics
    {
        auto a = inner (dynamicsArea);

        // Range sits at the right of the two header rows (it reaches up into
        // the title's line), so the row below holds five knobs, not six.
        auto header = dynamicsArea.reduced (8, 4).withBottom (a.getY() + 2 * rowHeight + 4);
        rangeKnob.setBounds (header.removeFromRight (knobW).reduced (2, 0));

        auto row = a.removeFromTop (rowHeight);
        row.setRight (rangeKnob.getX() - 2);
        dynToggle.setBounds (row.removeFromLeft (76));
        row.removeFromLeft (6);
        modeCombo.setBounds (row.removeFromLeft (juce::jmin (row.getWidth(), 170)));
        a.removeFromTop (4 + rowHeight + 4);
        knobRow (a, { &thresholdKnob, &ratioKnob, &kneeKnob, &attackKnob, &releaseKnob });
    }

    // Detection
    {
        auto a = inner (detectionArea);
        auto row = a.removeFromTop (rowHeight);
        const int third = (row.getWidth() - 8) / 3;
        detectionCombo.setBounds (row.removeFromLeft (third));
        row.removeFromLeft (4);
        sidechainCombo.setBounds (row.removeFromLeft (third));
        row.removeFromLeft (4);
        channelsCombo.setBounds (row);
        a.removeFromTop (4);
        auto row2 = a.removeFromTop (rowHeight);
        detFilterCombo.setBounds (row2.removeFromLeft (third + 20));
        row2.removeFromLeft (4);
        listenToggle.setBounds (row2.removeFromLeft (56));
        row2.removeFromLeft (8);
        warningArea = row2;
        a.removeFromTop (4);
        knobRow (a, { &rmsKnob, &blendKnob, &detFreqKnob, &detQKnob });
    }

    meter.setBounds (meterArea.reduced (4, 6).withTrimmedTop (titleHeight - 4));
}

//==============================================================================
// Selector

juce::Rectangle<int> BandPanel::Selector::tabBounds (int b) const
{
    const int w = getWidth() / numBands;
    return { b * w, 0, (b == numBands - 1 ? getWidth() - b * w : w), getHeight() };
}

juce::Rectangle<int> BandPanel::Selector::powerBounds (int b) const
{
    auto t = tabBounds (b).reduced (4, 4);
    return t.removeFromRight (t.getHeight());
}

juce::Rectangle<int> BandPanel::Selector::dynBounds (int b) const
{
    const auto p = powerBounds (b);
    return p.translated (-p.getWidth(), 0);
}

bool BandPanel::Selector::bandHasDynamics (int b) const
{
    return hasDynamics ((BandType) juce::jlimit (0, 4, (int) params::getBand (owner.apvts, b, ids::type)));
}

void BandPanel::Selector::paint (juce::Graphics& g)
{
    auto& apvts = owner.apvts;
    for (int b = 0; b < numBands; ++b)
    {
        const auto c = theme::bandColour (b);
        const bool on = params::getBand (apvts, b, ids::on) > 0.5f;
        const bool sel = b == owner.band;
        const auto type = (BandType) juce::jlimit (0, 4, (int) params::getBand (apvts, b, ids::type));
        const bool dyn = params::getBand (apvts, b, ids::dyn) > 0.5f;

        auto r = tabBounds (b).reduced (2, 2).toFloat();
        g.setColour (sel ? theme::panel.brighter (0.15f) : theme::panel);
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (sel ? c : c.withAlpha (on ? 0.6f : 0.25f));
        g.drawRoundedRectangle (r, 4.0f, sel ? 1.8f : 1.0f);
        g.fillRect (r.withHeight (3.0f).reduced (4.0f, 0.0f).withY (r.getBottom() - 3.0f));

        auto text = r.reduced (8.0f, 0.0f);
        text.removeFromRight (r.getHeight() * 2.0f - 4.0f);
        g.setColour (on ? theme::text : theme::dimText.withMultipliedAlpha (0.7f));
        g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText (juce::String (b + 1), text.removeFromLeft (14.0f), juce::Justification::centredLeft);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (typeTabText (type), text, juce::Justification::centredLeft);

        // On switch: a lit dot.
        auto p = powerBounds (b).toFloat().reduced (3.0f);
        g.setColour (on ? c : theme::knobBody);
        g.fillEllipse (p);
        g.setColour (c.withAlpha (on ? 1.0f : 0.5f));
        g.drawEllipse (p, 1.2f);

        // Dynamics switch: a second dot marked "D", dimmed while the band is
        // off. High- and low-pass bands have none.
        if (hasDynamics (type))
        {
            auto d = dynBounds (b).toFloat().reduced (3.0f);
            const auto lit = c.withAlpha (on ? 1.0f : 0.45f);
            g.setColour (dyn ? lit : theme::knobBody);
            g.fillEllipse (d);
            g.setColour (c.withAlpha (on ? 1.0f : 0.5f));
            g.drawEllipse (d, 1.2f);
            g.setColour (dyn ? theme::plotBack : theme::dimText);
            g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
            g.drawText ("D", d, juce::Justification::centred);
        }
    }
}

void BandPanel::Selector::mouseUp (const juce::MouseEvent& e)
{
    for (int b = 0; b < numBands; ++b)
    {
        if (! tabBounds (b).contains (e.getPosition()))
            continue;

        if (powerBounds (b).contains (e.getPosition()))
        {
            const bool on = params::getBand (owner.apvts, b, ids::on) > 0.5f;
            params::setBandOnce (owner.apvts, b, ids::on, on ? 0.0f : 1.0f);
        }
        else if (bandHasDynamics (b) && dynBounds (b).contains (e.getPosition()))
        {
            const bool dyn = params::getBand (owner.apvts, b, ids::dyn) > 0.5f;
            params::setBandOnce (owner.apvts, b, ids::dyn, dyn ? 0.0f : 1.0f);
        }

        owner.setBand (b);
        if (owner.onBandSelected)
            owner.onBandSelected (b);
        repaint();
        return;
    }
}

juce::String BandPanel::Selector::getTooltipFor (juce::Point<int> p) const
{
    for (int b = 0; b < numBands; ++b)
        if (tabBounds (b).contains (p))
        {
            const auto* format = powerBounds (b).contains (p) ? tips::selector::onFmt
                               : (bandHasDynamics (b) && dynBounds (b).contains (p)) ? tips::selector::dynFmt
                               : tips::selector::bandFmt;
            return juce::String::formatted (format, b + 1);
        }
    return {};
}
