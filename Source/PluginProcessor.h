/*
  ------------------------------------------------------------------------------
    PluginProcessor.h

    Flyball: a multi-band dynamic equalizer.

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

    FxmeNet-aware (fxme::net::NetBridge): under FxmeNet the DSP runs in a
    source instance on a server and the editor in a mirror in the DAW.
    Everything the editor reads that is not a parameter is registered as
    telemetry in the constructor; the getters below return the received
    values in a mirror. The view settings and the A/B slots are the mirror's
    own (the DAW saves its state), and everything else is a parameter, so no
    state change or event needs reporting.

    Author: Olivier Doaré, github.com/odoare
    (c) 2026 Olivier Doaré
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ------------------------------------------------------------------------------
*/

#pragma once

#include <JuceHeader.h>
#include "ParamIDs.h"
#include "dsp/DynamicEqEngine.h"

#include <FxmeTools/net/NetBridge.h>   // FxmeNet (not in the umbrella header)

#include <array>
#include <atomic>
#include <memory>
#include <utility>

//==============================================================================
class FlyballAudioProcessor : public juce::AudioProcessor,
                              private juce::Timer
{
public:
    FlyballAudioProcessor();
    ~FlyballAudioProcessor() override;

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

    /** FxmeNet: the bridge answers the host's queries for its interface. */
    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return &net; }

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
    // What the editor draws (any thread unless noted). In an FxmeNet mirror
    // they return the source's values, received as telemetry; before the
    // first frame, neutral ones (no level, stereo, 48 kHz).

    fxme::SpectrumTap& getInputTap() noexcept                { return inputTap; }
    fxme::SpectrumTap& getOutputTap() noexcept               { return outputTap; }
    fxme::SpectrumTap& getSidechainTap() noexcept            { return sidechainTap; }

    /** The rate the taps run at (the host's, not the oversampled one). */
    double getTapSampleRate() const noexcept
    {
        if (net.isMirror())
            return netAlive.load() > 0.5f ? (double) net.telemetry().scalar (netTapRate) : 48000.0;
        return tapRate.load();
    }

    /** Number of main channels (1 or 2). */
    int getNumMainChannels() const noexcept
    {
        if (net.isMirror())
            return netAlive.load() > 0.5f ? juce::jlimit (1, 2, (int) net.telemetry().scalar (netChannels)) : 2;
        return mainChannels.load();
    }

    /** True when a sidechain bus is connected with at least one channel. */
    bool hasSidechainInput() const noexcept                  { return sidechainConnected.load(); }

    /** True when some enabled band detects from the external sidechain and it
        is connected: the sidechain spectrum is shown then. */
    bool isSidechainInUse() const noexcept
    {
        if (net.isMirror())
            return net.telemetry().scalar (netScUsed) > 0.5f;
        return sidechainUsed.load();
    }

    float getBandAppliedGainDb (int band) const noexcept
    {
        if (net.isMirror())
            return net.telemetry().scalar (netNames[(size_t) band].applied);
        return engine.getBandConst (band).getAppliedGainDb();
    }

    float getBandDynamicGainDb (int band) const noexcept
    {
        if (net.isMirror())
            return net.telemetry().scalar (netNames[(size_t) band].dynamic);
        return engine.getBandConst (band).getDynamicGainDb();
    }

    /** The band's highest detector level since the previous call. From one
        reader (the band panel's timer). */
    float takeBandDetectorLevelDb (int band) noexcept
    {
        if (net.isMirror())
            return takeNetPeak (netNames[(size_t) band].level);
        return engine.getBand (band).takeDetectorLevelDb();
    }

    /** RMS (100 ms) and peak-since-last-read levels of the input (after the
        input gain) and of the output, channel 0 or 1, in dBFS. The RMS
        atomics are telemetry values: a mirror receives into them. */
    float getInputRmsDb (int ch) const noexcept              { return inMeter[(size_t) ch].rmsDb.load(); }
    float getOutputRmsDb (int ch) const noexcept             { return outMeter[(size_t) ch].rmsDb.load(); }

    float takeInputPeakDb (int ch) noexcept
    {
        return net.isMirror() ? takeNetPeak (netInPeak[(size_t) ch]) : inMeter[(size_t) ch].takePeak();
    }

    float takeOutputPeakDb (int ch) noexcept
    {
        return net.isMirror() ? takeNetPeak (netOutPeak[(size_t) ch]) : outMeter[(size_t) ch].takePeak();
    }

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

    flyball::BandSettings readBand (int band) const noexcept;

    /** Follows the oversampling and lookahead parameters (audio thread):
        re-rates the engine, moves the delays, and posts the new latency. */
    void updateConfiguration() noexcept;

    /** Processes one chunk (at most the prepared block size). */
    void processChunk (juce::AudioBuffer<float>& buffer, int numCh, int start, int numSamples,
                       const float* const* sidechain, int scChannels);

    /** Message thread: reports a latency the audio thread asked for. */
    void timerCallback() override;

    void resetParametersToDefaults();

    /** FxmeNet: registers the telemetry channels (constructor). */
    void registerTelemetry();

    /** A received peak, or the floor while no frame has arrived (takePeak()
        would answer 0 dBFS: a full meter). Mirror only. */
    float takeNetPeak (const juce::String& name) noexcept
    {
        return netAlive.load() > 0.5f ? net.telemetry().takePeak (name) : -150.0f;
    }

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

    std::array<BandParams, flyball::numBands> bandParams;
    std::atomic<float>* inGainParam = nullptr, *outGainParam = nullptr, *mixParam = nullptr,
                      *lookaheadParam = nullptr, *osParam = nullptr, *bypassValue = nullptr;
    juce::AudioParameterBool* bypassParam = nullptr;

    // Audio thread
    flyball::DynamicEqEngine engine;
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

    // FxmeNet telemetry channel names (stable: the mirror skips unknown
    // ones, so renaming one breaks only that channel).
    struct BandNetNames { juce::String applied, dynamic, level; };
    std::array<BandNetNames, flyball::numBands> netNames;
    const std::array<juce::String, 2> netInPeak { "inPeak1", "inPeak2" }, netOutPeak { "outPeak1", "outPeak2" };
    const juce::String netTapRate { "tapRate" }, netChannels { "channels" }, netScUsed { "scUsed" };

    /** 1 on a source once prepared; a mirror receives it with the first
        frame, which tells its getters that the values are real. */
    std::atomic<float> netAlive { 0.0f };

    // FxmeNet. The LAST member: it holds references to what it registers.
    fxme::net::NetBridge net;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FlyballAudioProcessor)
};
