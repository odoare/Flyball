/*
  ------------------------------------------------------------------------------
    PluginProcessor.cpp

    See PluginProcessor.h.

    Author: Olivier Doaré, github.com/odoare
    (c) 2026 Olivier Doaré
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ------------------------------------------------------------------------------
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace flyball;

namespace
{
    constexpr int stateVersion = 1;

    /** A logarithmic range from `lo` to `hi`. */
    juce::NormalisableRange<float> logRange (float lo, float hi)
    {
        return { lo, hi,
                 [] (float s, float e, float p) { return s * std::pow (e / s, p); },
                 [] (float s, float e, float v) { return std::log (juce::jmax (s, v) / s) / std::log (e / s); },
                 [] (float s, float e, float v) { return juce::jlimit (s, e, v); } };
    }

    /** 1:1 to 20:1 on a logarithmic scale, then infinity on the last 3 %. */
    juce::NormalisableRange<float> ratioRange()
    {
        return { 1.0f, ratioInfinity,
                 [] (float, float, float p)
                 {
                     return p >= 0.97f ? ratioInfinity : std::pow (maxFiniteRatio, p / 0.97f);
                 },
                 [] (float, float, float v)
                 {
                     return v >= ratioInfinityFrom ? 1.0f
                                                   : 0.97f * std::log (juce::jlimit (1.0f, maxFiniteRatio, v))
                                                         / std::log (maxFiniteRatio);
                 },
                 [] (float, float, float v)
                 {
                     return v >= ratioInfinityFrom ? ratioInfinity : juce::jlimit (1.0f, maxFiniteRatio, v);
                 } };
    }

    /** "1.2k", "1200", "1.2 kHz" -> 1200. */
    float parseFreq (const juce::String& t)
    {
        const auto s = t.trim().toLowerCase();
        const float v = s.getFloatValue();
        return s.containsChar ('k') ? v * 1000.0f : v;
    }

    juce::AudioParameterFloatAttributes withText (std::function<juce::String (float)> toText,
                                                  std::function<float (const juce::String&)> fromText = nullptr)
    {
        auto a = juce::AudioParameterFloatAttributes().withStringFromValueFunction (
            [toText] (float v, int) { return toText (v); });
        if (fromText)
            a = a.withValueFromStringFunction (fromText);
        return a;
    }

    std::unique_ptr<juce::AudioParameterFloat> floatParam (const juce::String& id, const juce::String& name,
                                                           juce::NormalisableRange<float> range, float def,
                                                           juce::AudioParameterFloatAttributes attrs)
    {
        return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name, range, def, attrs);
    }

    std::unique_ptr<juce::AudioParameterChoice> choiceParam (const juce::String& id, const juce::String& name,
                                                             const juce::StringArray& choices, int def)
    {
        return std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id, 1 }, name, choices, def);
    }

    std::unique_ptr<juce::AudioParameterBool> boolParam (const juce::String& id, const juce::String& name, bool def)
    {
        return std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, def);
    }

    const auto dbAttrs = withText ([] (float v) { return dbText (v); });
    const auto freqAttrs = withText ([] (float v) { return freqText (v); }, parseFreq);
    const auto qAttrs = withText ([] (float v) { return juce::String (v, 2); });
    const auto msAttrs = withText ([] (float v) { return msText (v); });
    const auto pctAttrs = withText ([] (float v) { return juce::String (juce::roundToInt (v)) + " %"; });
}

//==============================================================================
FlyballAudioProcessor::FlyballAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",     juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output",    juce::AudioChannelSet::stereo(), true)
                          .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "Parameters", createParameterLayout()),
     #if FLYBALL_HAS_BINARY_DATA
      presetManager (apvts, fxme::PresetManager::getVendorPresetDirectory ("Flyball"),
                     BinaryData::namedResourceList, BinaryData::namedResourceListSize,
                     BinaryData::getNamedResource)
     #else
      presetManager (apvts, fxme::PresetManager::getVendorPresetDirectory ("Flyball"))
     #endif
{
    inGainParam    = apvts.getRawParameterValue (ids::inGain);
    outGainParam   = apvts.getRawParameterValue (ids::outGain);
    mixParam       = apvts.getRawParameterValue (ids::mix);
    lookaheadParam = apvts.getRawParameterValue (ids::lookahead);
    osParam        = apvts.getRawParameterValue (ids::oversampling);
    bypassValue    = apvts.getRawParameterValue (ids::bypass);
    bypassParam    = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter (ids::bypass));

    for (int b = 0; b < numBands; ++b)
    {
        auto get = [this, b] (const char* suffix) { return apvts.getRawParameterValue (bandParamId (b, suffix)); };
        auto& p = bandParams[(size_t) b];
        p.on = get (ids::on);              p.type = get (ids::type);
        p.freq = get (ids::freq);          p.q = get (ids::q);
        p.gain = get (ids::gain);          p.slope = get (ids::slope);
        p.dyn = get (ids::dyn);            p.mode = get (ids::mode);
        p.threshold = get (ids::threshold); p.ratio = get (ids::ratio);
        p.knee = get (ids::knee);          p.attack = get (ids::attack);
        p.release = get (ids::release);    p.range = get (ids::range);
        p.detection = get (ids::detection); p.rmsWindow = get (ids::rmsWindow);
        p.blend = get (ids::blend);        p.sidechain = get (ids::sidechain);
        p.detFilter = get (ids::detFilter); p.detFreq = get (ids::detFreq);
        p.detQ = get (ids::detQ);          p.listen = get (ids::listen);
        p.channels = get (ids::channels);
    }

    // Presets set every parameter: what the file holds, the default for the
    // rest (so a factory preset need only name what matters, and a preset
    // saved by an older version loads predictably).
    presetManager.onBeforeLoad = [this] { resetParametersToDefaults(); };

    for (auto* tap : { &inputTap, &outputTap, &sidechainTap })
        tap->setEnabled (true);

    registerTelemetry();
    startTimerHz (10);
}

void FlyballAudioProcessor::registerTelemetry()
{
    auto& t = net.telemetry();

    // The three spectra: the samples are pushed into the mirror's taps, so
    // the display's analyzers work unchanged.
    t.addTap ("in", inputTap);
    t.addTap ("out", outputTap);
    t.addTap ("sc", sidechainTap);

    t.addValue ("alive", netAlive);
    t.addScalar (netTapRate, [this] { return (float) tapRate.load(); });
    t.addScalar (netChannels, [this] { return (float) mainChannels.load(); });
    t.addScalar (netScUsed, [this] { return sidechainUsed.load() ? 1.0f : 0.0f; });

    // The input and output meters: RMS as values, peaks read and reset.
    for (size_t c = 0; c < 2; ++c)
    {
        t.addValue ("inRms" + juce::String ((int) c + 1), inMeter[c].rmsDb);
        t.addValue ("outRms" + juce::String ((int) c + 1), outMeter[c].rmsDb);
        t.addPeak (netInPeak[c], [this, c] { return inMeter[c].takePeak(); });
        t.addPeak (netOutPeak[c], [this, c] { return outMeter[c].takePeak(); });
    }

    // Per band: the gain applied (the live curve), its dynamic part (the
    // band's meter and ghost node) and the detector level (the band meter).
    for (int b = 0; b < flyball::numBands; ++b)
    {
        auto& n = netNames[(size_t) b];
        const auto prefix = "b" + juce::String (b + 1) + "_";
        n.applied = prefix + "applied";
        n.dynamic = prefix + "dyn";
        n.level   = prefix + "level";
        t.addScalar (n.applied, [this, b] { return engine.getBandConst (b).getAppliedGainDb(); });
        t.addScalar (n.dynamic, [this, b] { return engine.getBandConst (b).getDynamicGainDb(); });
        t.addPeak (n.level, [this, b] { return engine.getBand (b).takeDetectorLevelDb(); });
    }
}

FlyballAudioProcessor::~FlyballAudioProcessor()
{
    stopTimer();
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout FlyballAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto global = std::make_unique<juce::AudioProcessorParameterGroup> ("global", "Global", "|");
    global->addChild (floatParam (ids::inGain, "Input gain", { -maxGainDb, maxGainDb, 0.01f }, 0.0f, dbAttrs));
    global->addChild (floatParam (ids::outGain, "Output gain", { -maxGainDb, maxGainDb, 0.01f }, 0.0f, dbAttrs));
    global->addChild (floatParam (ids::mix, "Mix", { 0.0f, 100.0f, 0.1f }, 100.0f, pctAttrs));
    global->addChild (floatParam (ids::lookahead, "Lookahead", { 0.0f, maxLookaheadMs, 0.01f }, 0.0f,
                                  withText ([] (float v) { return v <= 0.0f ? juce::String ("Off") : msText (v); })));
    global->addChild (choiceParam (ids::oversampling, "Oversampling", oversamplingNames(), 0));
    global->addChild (boolParam (ids::bypass, "Bypass", false));
    layout.add (std::move (global));

    for (int b = 0; b < numBands; ++b)
    {
        const auto n = "Band " + juce::String (b + 1) + " ";
        auto id = [b] (const char* s) { return bandParamId (b, s); };
        auto group = std::make_unique<juce::AudioProcessorParameterGroup> (
            "band" + juce::String (b + 1), "Band " + juce::String (b + 1), "|");

        group->addChild (boolParam (id (ids::on), n + "On", false));
        group->addChild (choiceParam (id (ids::type), n + "Type", typeNames(), 0));
        group->addChild (floatParam (id (ids::freq), n + "Freq", logRange (minFreq, maxFreq), defaultBandFreq (b), freqAttrs));
        group->addChild (floatParam (id (ids::q), n + "Q", logRange (minQ, maxQ), 1.0f, qAttrs));
        group->addChild (floatParam (id (ids::gain), n + "Gain", { -maxGainDb, maxGainDb, 0.01f }, 0.0f, dbAttrs));
        group->addChild (choiceParam (id (ids::slope), n + "Slope", slopeNames(), 0));

        group->addChild (boolParam (id (ids::dyn), n + "Dynamic", false));
        group->addChild (choiceParam (id (ids::mode), n + "Mode", modeNames(), 0));
        group->addChild (floatParam (id (ids::threshold), n + "Threshold", { minThresholdDb, 0.0f, 0.01f }, -20.0f,
                                     withText ([] (float v) { return juce::String (v, 1) + " dBFS"; })));
        group->addChild (floatParam (id (ids::ratio), n + "Ratio", ratioRange(), 2.0f,
                                     withText (ratioText, [] (const juce::String& t)
                                     {
                                         const auto s = t.trim().toLowerCase();
                                         return s.startsWith ("inf") || s.startsWithChar (0x221e) ? ratioInfinity
                                                                                                    : s.getFloatValue();
                                     })));
        group->addChild (floatParam (id (ids::knee), n + "Knee", { 0.0f, maxKneeDb, 0.01f }, 6.0f, dbAttrs));
        group->addChild (floatParam (id (ids::attack), n + "Attack", logRange (0.05f, 200.0f), 5.0f, msAttrs));
        group->addChild (floatParam (id (ids::release), n + "Release", logRange (5.0f, 2000.0f), 100.0f, msAttrs));
        group->addChild (floatParam (id (ids::range), n + "Range", { 0.0f, maxRangeDb, 0.01f }, 12.0f, dbAttrs));

        group->addChild (choiceParam (id (ids::detection), n + "Detection", detectionNames(), 1));
        group->addChild (floatParam (id (ids::rmsWindow), n + "RMS window", logRange (1.0f, 300.0f), 10.0f, msAttrs));
        group->addChild (floatParam (id (ids::blend), n + "FF-FB blend", { 0.0f, 100.0f, 0.1f }, 0.0f, pctAttrs));
        group->addChild (choiceParam (id (ids::sidechain), n + "Sidechain", sidechainNames(), 0));
        group->addChild (choiceParam (id (ids::detFilter), n + "Detector filter", detFilterNames(), 0));
        group->addChild (floatParam (id (ids::detFreq), n + "Detector freq", logRange (minFreq, maxFreq),
                                     defaultBandFreq (b), freqAttrs));
        group->addChild (floatParam (id (ids::detQ), n + "Detector Q", logRange (minQ, maxQ), 1.0f, qAttrs));
        group->addChild (boolParam (id (ids::listen), n + "Listen", false));
        group->addChild (choiceParam (id (ids::channels), n + "Channels", channelNames(), 0));

        layout.add (std::move (group));
    }

    return layout;
}

void FlyballAudioProcessor::resetParametersToDefaults()
{
    for (auto* p : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*> (p))
            r->setValueNotifyingHost (r->getDefaultValue());
}

//==============================================================================
bool FlyballAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (in != out)
        return false;
    if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo())
        return false;

    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo())
            return false;
    }
    return true;
}

void FlyballAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    baseRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    preparedBlock = juce::jmax (16, samplesPerBlock);
    const int numCh = juce::jlimit (1, 2, getMainBusNumInputChannels());
    mainChannels.store (numCh);
    tapRate.store (baseRate);
    if (! net.isMirror())
        netAlive.store (1.0f);   // FxmeNet: tells a mirror its telemetry is real

    for (size_t k = 0; k < oversamplers.size(); ++k)
    {
        oversamplers[k] = std::make_unique<juce::dsp::Oversampling<float>> (
            (size_t) numCh, k + 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
        oversamplers[k]->initProcessing ((size_t) preparedBlock);
        scOversamplers[k] = std::make_unique<juce::dsp::Oversampling<float>> (
            (size_t) 2, k + 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
        scOversamplers[k]->initProcessing ((size_t) preparedBlock);
    }

    const int maxLookahead = (int) std::ceil (maxLookaheadMs * 0.001 * baseRate);
    engine.prepare (baseRate, numCh, maxLookahead * 4 + 4);

    int maxOsLatency = 0;
    for (auto& os : oversamplers)
        maxOsLatency = juce::jmax (maxOsLatency, (int) std::ceil (os->getLatencyInSamples()));
    dryLine.setSize (2, maxLookahead + maxOsLatency + 2);
    dryLine.clear();
    dryWritePos = 0;
    dryChunk.setSize (2, preparedBlock);
    monoScratch.setSize (1, preparedBlock);

    for (auto* s : { &inGain, &outGain, &mixAmount, &bypassFade })
        s->reset (baseRate, 0.02);
    inGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (inGainParam->load()));
    outGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outGainParam->load()));
    mixAmount.setCurrentAndTargetValue (mixParam->load() * 0.01f);
    bypassFade.setCurrentAndTargetValue (bypassValue->load() > 0.5f ? 1.0f : 0.0f);

    for (auto& m : inMeter)
        m.meanSquare = 0.0f;
    for (auto& m : outMeter)
        m.meanSquare = 0.0f;

    activeOs = activeLookahead = -1;
    updateConfiguration();
    setLatencySamples (pendingLatency.load());
}

void FlyballAudioProcessor::updateConfiguration() noexcept
{
    const int os = juce::jlimit (0, 2, (int) osParam->load());
    const int lookahead = juce::roundToInt (lookaheadParam->load() * 0.001 * baseRate);
    if (os == activeOs && lookahead == activeLookahead)
        return;

    if (os != activeOs)
    {
        engine.setWorkingRate (baseRate * (1 << os));
        for (auto& o : oversamplers)
            if (o != nullptr)
                o->reset();
        for (auto& o : scOversamplers)
            if (o != nullptr)
                o->reset();
    }

    activeOs = os;
    activeLookahead = lookahead;
    engine.setLookahead (lookahead * (1 << os));

    const int osLatency = os == 0 ? 0 : juce::roundToInt (oversamplers[(size_t) os - 1]->getLatencyInSamples());
    dryDelaySamples = juce::jlimit (0, dryLine.getNumSamples() - 1, lookahead + osLatency);
    pendingLatency.store (dryDelaySamples);
}

void FlyballAudioProcessor::timerCallback()
{
    const int latency = pendingLatency.load();
    if (latency != getLatencySamples())
        setLatencySamples (latency);
}

BandSettings FlyballAudioProcessor::readBand (int band) const noexcept
{
    const auto& p = bandParams[(size_t) band];
    BandSettings s;
    s.enabled   = p.on->load() > 0.5f;
    s.type      = (BandType) juce::jlimit (0, 4, (int) p.type->load());
    s.freqHz    = p.freq->load();
    s.q         = p.q->load();
    s.gainDb    = p.gain->load();
    s.slope     = (int) p.slope->load();
    s.dynamic   = p.dyn->load() > 0.5f;
    s.mode      = (fxme::DynamicsMode) juce::jlimit (0, 3, (int) p.mode->load());
    s.thresholdDb = p.threshold->load();
    const float r = p.ratio->load();
    s.ratio     = r >= ratioInfinityFrom ? fxme::GainComputer::infiniteRatio : r;
    s.kneeDb    = p.knee->load();
    s.attackMs  = p.attack->load();
    s.releaseMs = p.release->load();
    s.rangeDb   = p.range->load();
    s.rms       = p.detection->load() > 0.5f;
    s.rmsWindowMs = p.rmsWindow->load();
    s.blend     = p.blend->load() * 0.01f;
    s.externalSidechain = p.sidechain->load() > 0.5f;
    s.customDetector = p.detFilter->load() > 0.5f;
    s.detectorFreqHz = p.detFreq->load();
    s.detectorQ = p.detQ->load();
    s.listen    = p.listen->load() > 0.5f;
    s.channels  = (ChannelMode) juce::jlimit (0, 4, (int) p.channels->load());
    return s;
}

//==============================================================================
void FlyballAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    midi.clear();

    const int total = buffer.getNumSamples();
    const int numCh = juce::jmin (mainChannels.load(), buffer.getNumChannels());
    if (numCh <= 0 || total <= 0)
        return;
    // A host (auval among them) may render before prepareToPlay: nothing is
    // allocated yet, so the block passes through untouched.
    if (dryLine.getNumSamples() == 0)
        return;

    // The sidechain bus, when connected.
    const float* sc[2] = { nullptr, nullptr };
    int scChannels = 0;
    if (getBusCount (true) > 1)
        if (auto* bus = getBus (true, 1); bus != nullptr && bus->isEnabled())
        {
            auto scBuffer = getBusBuffer (buffer, true, 1);
            scChannels = juce::jmin (2, scBuffer.getNumChannels());
            for (int c = 0; c < scChannels; ++c)
                sc[c] = scBuffer.getReadPointer (c);
        }
    sidechainConnected.store (scChannels > 0);

    updateConfiguration();

    bool scUsed = false;
    for (int b = 0; b < numBands; ++b)
    {
        auto s = readBand (b);
        if (s.externalSidechain && scChannels == 0)
            s.externalSidechain = false;     // nothing connected: the band falls back to its input
        scUsed = scUsed || (s.enabled && s.externalSidechain);
        engine.setBandSettings (b, s);
    }
    sidechainUsed.store (scUsed);

    for (int start = 0; start < total; start += preparedBlock)
    {
        const int n = juce::jmin (preparedBlock, total - start);
        const float* scChunk[2] = { sc[0] != nullptr ? sc[0] + start : nullptr,
                                    sc[1] != nullptr ? sc[1] + start : nullptr };
        processChunk (buffer, numCh, start, n, scChunk, scChannels);
    }
}

void FlyballAudioProcessor::processChunk (juce::AudioBuffer<float>& buffer, int numCh, int start, int n,
                                          const float* const* sidechain, int scChannels)
{
    float* ch[2] = { buffer.getWritePointer (0, start),
                     numCh > 1 ? buffer.getWritePointer (1, start) : nullptr };
    const float meterCoef = 1.0f - std::exp (-(float) n / (0.1f * (float) baseRate));

    // 1. The dry path: the untouched input, delayed by the latency.
    {
        const int size = dryLine.getNumSamples();
        for (int c = 0; c < numCh; ++c)
        {
            auto* line = dryLine.getWritePointer (c);
            auto* out = dryChunk.getWritePointer (c);
            int w = dryWritePos;
            for (int i = 0; i < n; ++i)
            {
                line[w] = ch[c][i];
                int r = w - dryDelaySamples;
                if (r < 0)
                    r += size;
                out[i] = line[r];
                if (++w >= size)
                    w = 0;
            }
        }
        dryWritePos = (dryWritePos + n) % size;
    }

    // 2. Input gain, input meter and spectrum.
    inGain.setTargetValue (juce::Decibels::decibelsToGain (inGainParam->load()));
    for (int i = 0; i < n; ++i)
    {
        const float g = inGain.getNextValue();
        for (int c = 0; c < numCh; ++c)
            ch[c][i] *= g;
    }

    auto pushTap = [this, n] (fxme::SpectrumTap& tap, const float* const* x, int channels)
    {
        auto* mono = monoScratch.getWritePointer (0);
        for (int i = 0; i < n; ++i)
            mono[i] = channels > 1 ? 0.5f * (x[0][i] + x[1][i]) : x[0][i];
        tap.push (mono, n);
    };

    for (int c = 0; c < numCh; ++c)
        inMeter[(size_t) c].push (ch[c], n, meterCoef);
    pushTap (inputTap, ch, numCh);
    if (scChannels > 0)
        pushTap (sidechainTap, sidechain, scChannels);

    // 3. The bands, at the working rate.
    if (activeOs == 0)
    {
        engine.process (ch, scChannels > 0 ? sidechain : nullptr, scChannels, n);
    }
    else
    {
        auto& os = *oversamplers[(size_t) activeOs - 1];
        juce::dsp::AudioBlock<float> block (ch, (size_t) numCh, (size_t) n);
        auto up = os.processSamplesUp (block);
        float* upCh[2] = { up.getChannelPointer (0), numCh > 1 ? up.getChannelPointer (1) : nullptr };

        const float* scUp[2] = { nullptr, nullptr };
        if (scChannels > 0)
        {
            juce::dsp::AudioBlock<const float> scBlock (sidechain, (size_t) scChannels, (size_t) n);
            auto scUpBlock = scOversamplers[(size_t) activeOs - 1]->processSamplesUp (scBlock);
            for (int c = 0; c < scChannels; ++c)
                scUp[c] = scUpBlock.getChannelPointer ((size_t) c);
        }

        engine.process (upCh, scChannels > 0 ? scUp : nullptr, scChannels, (int) up.getNumSamples());
        os.processSamplesDown (block);
    }

    // 4. Output gain, dry / wet, bypass.
    outGain.setTargetValue (juce::Decibels::decibelsToGain (outGainParam->load()));
    mixAmount.setTargetValue (mixParam->load() * 0.01f);
    bypassFade.setTargetValue (bypassValue->load() > 0.5f || hostBypassed.load() ? 1.0f : 0.0f);
    for (int i = 0; i < n; ++i)
    {
        const float og = outGain.getNextValue(), m = mixAmount.getNextValue(), bf = bypassFade.getNextValue();
        for (int c = 0; c < numCh; ++c)
        {
            const float dry = dryChunk.getSample (c, i);
            float y = dry + m * (ch[c][i] * og - dry);
            y += bf * (dry - y);
            ch[c][i] = y;
        }
    }

    // 5. Output meter and spectrum.
    for (int c = 0; c < numCh; ++c)
        outMeter[(size_t) c].push (ch[c], n, meterCoef);
    pushTap (outputTap, ch, numCh);
}

//==============================================================================
juce::AudioProcessorEditor* FlyballAudioProcessor::createEditor()
{
    return new FlyballAudioProcessorEditor (*this);
}

void FlyballAudioProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    hostBypassed.store (true);
    processBlock (buffer, midi);
    hostBypassed.store (false);
}

void FlyballAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    if (auto xml = state.createXml())
    {
        xml->setAttribute ("version", stateVersion);
        if (auto view = viewState.createXml())
            xml->addChildElement (view.release());
        copyXmlToBinary (*xml, destData);
    }
}

void FlyballAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            // The view settings travel beside the parameters, not in the APVTS
            // state (see getViewState()).
            if (auto* view = xml->getChildByName ("View"))
            {
                viewState.copyPropertiesFrom (juce::ValueTree::fromXml (*view), nullptr);
                xml->removeChildElement (view, true);
            }

            // Future state versions are migrated here, by the "version" attribute.
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            abComparison.reset();
        }
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new FlyballAudioProcessor();
}
