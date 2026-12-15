/*
  ------------------------------------------------------------------------------
    EqDisplay.h

    The main view: the real-time spectrum and the EQ curves on a log-frequency
    axis, with the bands' nodes to drag. Back to front:

      1. the input spectrum, a faint filled area;
      2. the output spectrum, a brighter line;
      3. the sidechain spectrum, when an external sidechain is in use;
      4. the static EQ curve, the bands' summed response with every dynamic
         gain at 0;
      5. for each dynamic band, its range: the band's response shaded between
         its static gain and static gain +/- range, how far it can move;
      6. the live EQ curve, the summed response at the gains the audio thread
         actually applied last (the bands publish them), so it shows the
         ballistics as they happen;
      7. the nodes, at each band's static position, with a ghost at the live
         one, linked by a line while the band moves; a channel badge (L, R,
         M, S) and the band number.

    The spectra use their own dBFS scale on the right axis; the curves the EQ
    scale on the left. The spectrum is not where a threshold is set (a bin's
    level is not the detector's band-filtered level): the band meter is.

    Mouse, on a node: drag for frequency and static gain (shift: fine), wheel
    for Q, alt + vertical drag for the threshold, double-click to switch the
    band off, right-click for its menu, click to select it, hover for a
    read-out. Double-click on empty space switches on a free band as a bell
    there. The badges along the bottom set the spectrum (window size,
    averaging, tilt, peak hold, which layers) and the EQ scale.

    Author: Olivier Doaré, github.com/odoare
    (c) 2026 Olivier Doaré
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ------------------------------------------------------------------------------
*/

#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"

//==============================================================================
class EqDisplay : public juce::Component,
                  private juce::Timer
{
public:
    explicit EqDisplay (FlyballAudioProcessor&);
    ~EqDisplay() override;

    /** The band whose node is highlighted (and whose panel is shown). */
    void setSelectedBand (int band);
    int getSelectedBand() const noexcept { return selected; }

    /** Called when a node is clicked (or a band created). */
    std::function<void (int)> onBandSelected;

    void paint (juce::Graphics&) override;
    void resized() override;

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    static constexpr int numCurvePoints = 320;
    static constexpr int numSpec = fxme::SpectrumAnalyzer::numPoints;
    using SpecArray = std::array<float, (size_t) numSpec>;
    using CurveArray = std::array<float, (size_t) numCurvePoints>;

    /** What the display reads of one band, refreshed each frame. */
    struct BandView
    {
        bool on = false, dynamic = false;
        flyball::BandType type = flyball::BandType::bell;
        flyball::ChannelMode channels = flyball::ChannelMode::stereo;
        fxme::DynamicsMode mode = fxme::DynamicsMode::compress;
        float freq = 1000.0f, q = 1.0f, gainDb = 0.0f, rangeDb = 0.0f, thresholdDb = 0.0f;
        int slope = 0;
        float liveDb = 0.0f, dynDb = 0.0f;
        bool listening = false;
    };

    void timerCallback() override;
    void readBands();
    void computeCurves();
    void updateSpectra (float seconds);

    /** Response of band `b` in dB at curve point `i`, with total gain `gainDb`. */
    float bandResponseDb (const BandView& b, float gainDb, int i) const;

    // Geometry
    juce::Rectangle<float> plotArea() const;
    float freqToX (float f, juce::Rectangle<float> r) const;
    float xToFreq (float x, juce::Rectangle<float> r) const;
    float eqToY (float db, juce::Rectangle<float> r) const;
    float yToEq (float y, juce::Rectangle<float> r) const;
    float specToY (float db, juce::Rectangle<float> r) const;
    juce::Point<float> nodePosition (int band, bool live) const;
    int nodeAt (juce::Point<float> p) const;

    // Painting
    void paintGrid (juce::Graphics&, juce::Rectangle<float>) const;
    void paintSpectrum (juce::Graphics&, juce::Rectangle<float>, const SpecArray&, juce::Colour, bool fill,
                        float thickness) const;
    void paintCurve (juce::Graphics&, juce::Rectangle<float>, const CurveArray&, juce::Colour, float thickness) const;
    void paintZones (juce::Graphics&, juce::Rectangle<float>) const;
    void paintNodes (juce::Graphics&, juce::Rectangle<float>) const;
    void paintReadout (juce::Graphics&, juce::Rectangle<float>) const;
    void paintBadges (juce::Graphics&) const;

    // Badges (spectrum and scale settings)
    enum class Badge { fft, averaging, tilt, hold, showIn, showOut, showSc, eqRange };
    struct BadgeHit { Badge badge; juce::Rectangle<int> bounds; };
    std::vector<BadgeHit> badgeLayout() const;
    juce::String badgeText (Badge) const;
    bool badgeActive (Badge) const;
    void clickBadge (Badge);

    void loadViewSettings();
    void saveViewSettings();

    // Editing
    void showBandMenu (int band);
    void createBandAt (juce::Point<float>);
    juce::String bandId (int band, const char* suffix) const { return flyball::bandParamId (band, suffix); }

    FlyballAudioProcessor& processor;
    juce::AudioProcessorValueTreeState& apvts;

    std::array<BandView, flyball::numBands> bands;
    std::array<float, (size_t) numCurvePoints> curveFreqs {};
    CurveArray staticCurve {}, liveCurve {};
    std::array<CurveArray, flyball::numBands> zoneLo {}, zoneHi {};

    fxme::SpectrumAnalyzer inAnalyzer, outAnalyzer, scAnalyzer;
    SpecArray inDb {}, outDb {}, scDb {}, inHold {}, outHold {};
    int analyzerSize = 0;
    double lastFrameMs = 0.0;

    // View settings (saved in the processor's View tree)
    int fftIndex = 1;                // 2048, 4096, 8192
    int averagingIndex = 2;          // off, 0.1, 0.3, 1 s
    int tiltIndex = 2;               // 0, 3, 4.5 dB/oct
    bool hold = false, showIn = true, showOut = true, showSc = true;
    int eqRangeIndex = 1;            // +/- 12, 24, 36 dB

    int selected = 0, hovered = -1;

    // Dragging a node
    struct Drag
    {
        int band = -1;
        bool threshold = false, moved = false;
        juce::Point<float> start;
        float startFreq = 0.0f, startGain = 0.0f, startThreshold = 0.0f;
    };
    Drag drag;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EqDisplay)
};
