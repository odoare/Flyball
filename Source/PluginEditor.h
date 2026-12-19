/*
  ------------------------------------------------------------------------------
    PluginEditor.h

    Flyball's window, top to bottom: the FX-Mechanics top bar (logo, name,
    the plugin's icon, the preset bar and its browser, the "?" switch for the
    hover help, the info button); the spectrum display
    with the bands' curves and nodes (the whole point of the plugin), with the
    global controls in a column on its right; the
    band panel of the selected band. The splash covers everything when shown.

    Author: Olivier Doaré, github.com/odoare
    (c) 2026 Olivier Doaré
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ------------------------------------------------------------------------------
*/

#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "AppSettings.h"
#include "BandPanel.h"
#include "EqDisplay.h"
#include "GlobalBar.h"
#include "Theme.h"
#include "FlyballVersion.h"   // generated: FLYBALL_VERSION_DISPLAY

//==============================================================================
class FlyballAudioProcessorEditor : public fxme::ScalableEditor   // the GUI size, behind the gear
{
public:
    explicit FlyballAudioProcessorEditor (FlyballAudioProcessor&);
    ~FlyballAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    /** The FX-Mechanics logo, from the binary data (empty without it). */
    static juce::Image logoImage();

    /** An embedded image by its binary-data name ("splash_jpg"); invalid
        when the assets are not built in. */
    static juce::Image assetImage (const char* resourceName);

    void selectBand (int band);

    FlyballAudioProcessor& processor;
    fxme::FxmeLookAndFeel laf;

    fxme::TopBar topBar { flyball::theme::displayName, "Dynamic EQ",
                          FLYBALL_VERSION_DISPLAY, logoImage() };
    fxme::PresetBarComponent presetBar { processor.getPresetManager() };
    fxme::AccentToggle tooltipsButton;
    fxme::GuiScaleGearButton gearButton { flyball::appProperties() };   // the GUI size
    fxme::InfoButton infoButton;

    GlobalBar globalBar { processor };
    EqDisplay display { processor };
    BandPanel bandPanel { processor };

    /** The about / splash screen, over every other child. */
    fxme::SplashOverlay splash;

    // The hover help, with an off switch (the "?" in the top bar, saved
    // machine-wide in AppSettings). Asking per tip covers every component
    // under the editor, callouts included.
    struct ToggleableTooltipWindow : public juce::TooltipWindow
    {
        using juce::TooltipWindow::TooltipWindow;
        juce::String getTipFor (juce::Component& c) override
        {
            return flyball::getUiTooltips() ? juce::TooltipWindow::getTipFor (c) : juce::String();
        }
    };
    ToggleableTooltipWindow tooltipWindow { this, 700 };

    // Exactly one per editor, declared after the child components.
    fxme::TextEntryFocusFixer textEntryFixer { *this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FlyballAudioProcessorEditor)
};
