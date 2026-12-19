/*
  ------------------------------------------------------------------------------
    PluginEditor.cpp

    See PluginEditor.h.

    Author: Olivier Doaré, github.com/odoare
    (c) 2026 Olivier Doaré
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ------------------------------------------------------------------------------
*/

#include "PluginEditor.h"
#include "Tooltips.h"

using namespace flyball;

namespace
{
    const char* const helpBody =
        "Flyball is a dynamic equalizer: eight bands in series, each a bell, a "
        "shelf or a high- / low-pass, whose gain can be static, dynamic, or both.\n\n"
        "On the spectrum:\n"
        "  drag a node: frequency (left / right) and static gain (up / down)\n"
        "  shift + drag: fine adjustment\n"
        "  mouse wheel on a node: Q\n"
        "  alt + vertical drag on a node: threshold\n"
        "  double-click on empty space: a new bell band there\n"
        "  double-click on a node: switch the band off\n"
        "  right-click on a node: type, mode, dynamic, channels, listen, reset\n"
        "  click a node to show its band below; hover it for a read-out\n\n"
        "What is drawn: the input spectrum (filled), the output spectrum (line), "
        "the sidechain spectrum when a band uses it, the static curve (grey), "
        "each dynamic band's range (shaded: how far it can move), and the live "
        "curve (bright), the gains the audio actually applied. A ghost node "
        "shows where a moving band is now. The badges at the bottom set the "
        "analyser (window, averaging, tilt, peak hold, layers) and the EQ scale.\n\n"
        "Band panel:\n"
        "  Filter: type, frequency, Q, static gain (always applied).\n"
        "  Dynamics: Compress cuts the band when it gets loud, Expand when it "
        "gets quiet; the upward modes boost. Threshold, ratio, knee, attack and "
        "release as on a compressor; Range is the most the gain may move.\n"
        "  Detection: peak or RMS; FF <-> FB blends what the detector hears "
        "from the input (feedforward) to the band's own output (feedback); "
        "internal or external sidechain; a band-matched or custom detector "
        "filter; Listen to hear the detector; the channels the band acts on "
        "(both linked, L, R, mid or side).\n"
        "  Meter: the detector's level against the threshold, on the same "
        "dBFS scale (drag the threshold there), and the gain change. The "
        "threshold is set here rather than on the spectrum: a spectrum bin's "
        "level is not the band-filtered level the detector measures.\n\n"
        "Global: input and output gain, dry / wet (the dry signal is delay "
        "compensated), lookahead (reported as latency; it makes every band "
        "detect feedforward), oversampling, bypass, and A/B comparison.";
}

//==============================================================================
FlyballAudioProcessorEditor::FlyballAudioProcessorEditor (FlyballAudioProcessor& p)
    : fxme::ScalableEditor (p, appProperties()), processor (p)
{
    laf.setAccentColour (theme::accent);
    setLookAndFeel (&laf);

    topBar.setAccentColour (theme::accent);
    topBar.setBackgroundColour (theme::topBarBg);
    addAndMakeVisible (topBar);

    presetBar.setAccentColour (theme::accent);
    presetBar.setBrowserButtonVisible (true);
    presetBar.setBrowserSize (320, 380);

    tooltipsButton.setButtonText ("?");
    tooltipsButton.setAccent (theme::accent, theme::dimText);
    tooltipsButton.setTooltip (tips::bar::tooltips);
    tooltipsButton.setToggleState (getUiTooltips(), juce::dontSendNotification);
    tooltipsButton.onClick = [this] { setUiTooltips (tooltipsButton.getToggleState()); };

    infoButton.setColours ({ theme::accent, theme::text, theme::panel, theme::panelLine });
    infoButton.setInfo (theme::displayName, helpBody);

    gearButton.setAccent (theme::accent);
    gearButton.setTooltip (tips::bar::gear);

    topBar.setRightControls ({ { &presetBar, 236 }, { &tooltipsButton, 22 }, { &gearButton, 24 },
                               { &infoButton, 22 } });

    addAndMakeVisible (globalBar);
    addAndMakeVisible (display);
    addAndMakeVisible (bandPanel);

    display.onBandSelected = [this] (int b) { selectBand (b); };
    bandPanel.onBandSelected = [this] (int b) { selectBand (b); };
    bandPanel.setBand (display.getSelectedBand());

    setResizable (true, true);
    setResizeLimits (theme::minEditorWidth, theme::minEditorHeight, 2400, 1600);
    setSize (theme::defaultWidth, theme::defaultHeight);

    // Flyball's icon in the top bar's free space; it and the company logo
    // open the splash, which then waits for a click (time to follow the link).
    topBar.setDecoration (assetImage ("icon_png"));
    topBar.onLogoClicked = [this] { splash.show (-1); };

    splash.setImage (assetImage ("splash_jpg"));
    splash.setBackdropColour (theme::splashBg);
    splash.setLink ("fx-mechanics.com", juce::URL ("https://fx-mechanics.com"), logoImage());
    splash.setLinkColour (theme::accent);
    addChildComponent (splash);
    splash.setBounds (getLocalBounds());
    if (processor.takeFirstSplash())
        splash.show (1000);
}

FlyballAudioProcessorEditor::~FlyballAudioProcessorEditor()
{
    setLookAndFeel (nullptr);
}

void FlyballAudioProcessorEditor::selectBand (int band)
{
    display.setSelectedBand (band);
    bandPanel.setBand (band);
}

//==============================================================================
juce::Image FlyballAudioProcessorEditor::assetImage (const char* resourceName)
{
   #if FLYBALL_HAS_BINARY_DATA
    int size = 0;
    if (const char* data = BinaryData::getNamedResource (resourceName, size))
        return juce::ImageCache::getFromMemory (data, size);
   #else
    juce::ignoreUnused (resourceName);
   #endif
    return {};
}

juce::Image FlyballAudioProcessorEditor::logoImage()
{
    return assetImage ("logo686_png");
}

//==============================================================================
void FlyballAudioProcessorEditor::paint (juce::Graphics& g)
{
    theme::paintBackground (g, getLocalBounds().toFloat());
}

void FlyballAudioProcessorEditor::resized()
{
    auto area = getLocalBounds();
    topBar.setBounds (area.removeFromTop (theme::topBarHeight));
    area.reduce (theme::margin, theme::margin);

    bandPanel.setBounds (area.removeFromBottom (theme::bandStripHeight));
    area.removeFromBottom (theme::margin);
    globalBar.setBounds (area.removeFromRight (theme::globalColumnWidth));
    area.removeFromRight (theme::margin);
    display.setBounds (area);

    splash.setBounds (getLocalBounds());
}
