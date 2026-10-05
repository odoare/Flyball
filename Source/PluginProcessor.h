/*
  ------------------------------------------------------------------------------
    PluginProcessor.h

    Dynette: a multi-band dynamic equalizer.

    numBands parametric bands in series, each static, dynamic or both, with a
    per-band level detector (peak / RMS, feedforward / feedback blend, L / R /
    M / S, internal or external sidechain). The bands are Regalia-Mitra
    sections (fxme::RegaliaMitraEq), whose gain is a scalar outside the
    recursion and so moves on every sample without zipper.

        input -> input gain -> [oversampling up]
              -> lookahead delay -> band 1 -> ... -> band N
              -> [oversampling down] -> output gain -> dry / wet -> bypass -> output

    The dry path (for the mix and the bypass crossfade) is the untouched input,
    delayed by the reported latency (lookahead + oversampling filters).

    This class owns the audio-thread side (the engine, the oversamplers, the
    cached parameter pointers), the APVTS, the preset manager and the A/B
    slots, and publishes what the editor draws: spectrum taps, meter levels,
    and each band's applied gain and detector level.

    Author: Olivier Doaré, github.com/odoare
    (c) 2026 Olivier Doaré
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#pragma once

#include <JuceHeader.h>
#include "ParamIDs.h"
#include "dsp/DynamicEqEngine.h"

#include <array>
#include <atomic>
#include <memory>
#include <utility>

//==============================================================================
class DynetteAudioProcessor : public juce::AudioProcessor,
                              private juce::Timer
{
public:
    DynetteAudioProcessor();
    ~DynetteAudioProcessor() override;

    //==========================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                          { return true; }

    const juce::String getName() const override              { return JucePlugin_Name; }
    bool acceptsMidi() const override                        { return false; }
    bool producesMidi() const override                       { return false; }
    bool isMidiEffect() const override                       { return false; }
    double getTailLengthSeconds() const override             { return 0.0; }

    int getNumPrograms() override                            { return 1; }
    int getCurrentProgram() override                         { return 0; }
    void setCurrentProgram (int) override                    {}
    const juce::String getProgramName (int) override         { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    /** A host bypassing the plugin without its parameter: the same
        latency-compensated crossfade to the dry signal. */
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==========================================================================
    juce::AudioProcessorValueTreeState& getAPVTS() noexcept  { return apvts; }
    fxme::PresetManager& getPresetManager() noexcept         { return presetManager; }
    fxme::AbComparison& getAbComparison() noexcept           { return abComparison; }

    /** True the first time it is asked, false after: the editor shows its
        timed splash once per plugin instance. Not saved. Message thread. */
    bool takeFirstSplash() noexcept                          { return ! std::exchange (splashShown, true); }

    /** The editor's view settings (spectrum options, selected band). Kept
        outside the APVTS state, so changing them never marks the preset as
        modified and presets do not carry them; saved with the session (a
        "View" child of the state XML). Message thread. */
    juce::ValueTree getViewState() { return viewState; }

    //==========================================================================
    // What the editor draws (any thread unless noted).

    fxme::SpectrumTap& getInputTap() noexcept                { return inputTap; }
    fxme::SpectrumTap& getOutputTap() noexcept               { return outputTap; }
    fxme::SpectrumTap& getSidechainTap() noexcept            { return sidechainTap; }

    /** The rate the taps run at (the host's, not the oversampled one). */
    double getTapSampleRate() const noexcept                 { return tapRate.load(); }

    /** Number of main channels (1 or 2). */
    int getNumMainChannels() const noexcept                  { return mainChannels.load(); }

    /** True when a sidechain bus is connected with at least one channel. */
    bool hasSidechainInput() const noexcept                  { return sidechainConnected.load(); }

    /** True when some enabled band detects from the external sidechain and it
        is connected: the sidechain spectrum is shown then. */
    bool isSidechainInUse() const noexcept                   { return sidechainUsed.load(); }

    float getBandAppliedGainDb (int band) const noexcept     { return engine.getBandConst (band).getAppliedGainDb(); }
    float getBandDynamicGainDb (int band) const noexcept     { return engine.getBandConst (band).getDynamicGainDb(); }

    /** The band's highest detector level since the previous call. From one
        reader (the band panel's timer). */
    float takeBandDetectorLevelDb (int band) noexcept        { return engine.getBand (band).takeDetectorLevelDb(); }

    /** RMS (100 ms) and peak-since-last-read levels of the input (after the
        input gain) and of the output, channel 0 or 1, in dBFS. */
    float getInputRmsDb (int ch) const noexcept              { return inMeter[(size_t) ch].rmsDb.load(); }
    float takeInputPeakDb (int ch) noexcept                  { return inMeter[(size_t) ch].takePeak(); }
    float getOutputRmsDb (int ch) const noexcept             { return outMeter[(size_t) ch].rmsDb.load(); }
    float takeOutputPeakDb (int ch) noexcept                 { return outMeter[(size_t) ch].takePeak(); }

private:
    //==========================================================================
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    /** Cached raw parameter pointers of one band (resolved once, so the audio
        thread never looks a parameter up by name). */
    struct BandParams
    {
        std::atomic<float>* on = nullptr, *type = nullptr, *freq = nullptr, *q = nullptr,
                          *gain = nullptr, *slope = nullptr, *dyn = nullptr, *mode = nullptr,
                          *threshold = nullptr, *ratio = nullptr, *knee = nullptr, *attack = nullptr,
                          *release = nullptr, *range = nullptr, *detection = nullptr,
                          *rmsWindow = nullptr, *blend = nullptr, *sidechain = nullptr,
                          *detFilter = nullptr, *detFreq = nullptr, *detQ = nullptr,
                          *listen = nullptr, *channels = nullptr;
    };

    dynette::BandSettings readBand (int band) const noexcept;

    /** Follows the oversampling and lookahead parameters (audio thread):
        re-rates the engine, moves the delays, and posts the new latency. */
    void updateConfiguration() noexcept;

    /** Processes one chunk (at most the prepared block size). */
    void processChunk (juce::AudioBuffer<float>& buffer, int start, int numSamples,
                       const float* const* sidechain, int scChannels);

    /** Message thread: reports a latency the audio thread asked for. */
    void timerCallback() override;

    void resetParametersToDefaults();

    //==========================================================================
    struct Meter
    {
        std::atomic<float> rmsDb { -150.0f }, peakDb { -150.0f };
        float meanSquare = 0.0f;

        float takePeak() noexcept { return peakDb.exchange (-150.0f); }

        void push (const float* x, int n, float coef) noexcept
        {
            float peak = 0.0f, sum = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                peak = juce::jmax (peak, std::abs (x[i]));
                sum += x[i] * x[i];
            }
            meanSquare += coef * (sum / (float) juce::jmax (1, n) - meanSquare);
            rmsDb.store (juce::Decibels::gainToDecibels (std::sqrt (meanSquare), -150.0f));
            const float p = juce::Decibels::gainToDecibels (peak, -150.0f);
            float cur = peakDb.load();
            while (p > cur && ! peakDb.compare_exchange_weak (cur, p)) {}
        }
    };

    //==========================================================================
    juce::AudioProcessorValueTreeState apvts;
    fxme::PresetManager presetManager;
    fxme::AbComparison abComparison { apvts };
    juce::ValueTree viewState { "View" };
    std::atomic<bool> hostBypassed { false };
    bool splashShown = false;

    std::array<BandParams, dynette::numBands> bandParams;
    std::atomic<float>* inGainParam = nullptr, *outGainParam = nullptr, *mixParam = nullptr,
                      *lookaheadParam = nullptr, *osParam = nullptr, *bypassValue = nullptr;
    juce::AudioParameterBool* bypassParam = nullptr;

    // Audio thread
    dynette::DynamicEqEngine engine;
    std::array<std::unique_ptr<juce::dsp::Oversampling<float>>, 2> oversamplers, scOversamplers;
    double baseRate = 48000.0;
    int preparedBlock = 512;
    int activeOs = -1, activeLookahead = -1;
    int dryDelaySamples = 0;

    juce::AudioBuffer<float> dryLine;      // circular, the delayed dry path
    int dryWritePos = 0;
    juce::AudioBuffer<float> dryChunk;     // one chunk of delayed dry
    juce::AudioBuffer<float> monoScratch;  // a mono sum for the taps

    juce::SmoothedValue<float> inGain, outGain, mixAmount, bypassFade;

    std::atomic<int> pendingLatency { 0 };

    // Shared with the editor
    fxme::SpectrumTap inputTap, outputTap, sidechainTap;
    std::atomic<double> tapRate { 48000.0 };
    std::atomic<int> mainChannels { 2 };
    std::atomic<bool> sidechainConnected { false }, sidechainUsed { false };
    std::array<Meter, 2> inMeter, outMeter;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DynetteAudioProcessor)
};
