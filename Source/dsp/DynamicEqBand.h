/*
  ------------------------------------------------------------------------------
    DynamicEqBand.h

    One band of Dynette: a parametric section whose gain is static, dynamic,
    or both, with its own level detector. JUCE-free (it uses FxmeCore only),
    so it is tested offline (tests/EngineTests.cpp).

    Per sample, in the order of the signal:

      1. The band's domain. A band acts on the stereo pair (linked: one gain
         for both channels), on L or R alone, or on the mid or side signal
         (M = (L + R) / 2, S = (L - R) / 2, decoded back exactly as L = M + S,
         R = M - S). The encode / decode is per band and per sample, so bands
         in different modes can follow each other in the series chain.
      2. The detector input: the band's input tap (the plugin's input, before
         the lookahead delay) or the external sidechain, mapped to the same
         domain, crossfaded with the band's own output tap from the previous
         sample: (1 - b) in + b out. b is the "FF <-> FB" blend; it is forced
         to 0 with an external sidechain or a lookahead (the engine says so).
      3. The detector filter: band-matched (a band-pass at the band's
         frequency and Q for a bell, a low-pass / high-pass at the shelf
         frequency for a shelf) or custom (a band-pass of its own). An SVF,
         so the frequency glides like the band's.
      4. The level (peak or RMS; linked stereo takes the larger peak or the
         mean power of the two), the gain computer (mode, threshold, ratio,
         knee, range) and the ballistics (attack, release, in dB): the
         dynamic gain. It eases back to 0 dB when dynamics are switched off.
      5. The section: fxme::RegaliaMitraEq with G = static + dynamic (dB),
         the static part smoothed over 20 ms (it is a parameter the user
         moves), the dynamic part only by the ballistics. High- and low-pass
         bands are a fxme::SvfPassCascade and have no dynamics.

    Enabling and disabling the band crossfades it in and out over 10 ms.

    "Listen" adds the filtered detector signal (step 3) to a listen bus the
    engine sends to the output instead of the chain.

    Threading: prepare() from the message thread (it does not allocate, so
    the engine also calls it from the audio thread when the oversampling
    rate changes); setSettings() and process() from the audio thread; the
    getters for the GUI from any thread.

    Author: Olivier Doaré, github.com/odoare
    (c) 2026 Olivier Doaré
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#pragma once

#include <FxmeTools/dsp/DynamicGainComputer.h>
#include <FxmeTools/dsp/RegaliaMitraEq.h>
#include <FxmeTools/dsp/TptSvf.h>
#include <FxmeTools/util/Math.h>
#include <FxmeTools/util/SmoothedValue.h>

#include <array>
#include <atomic>
#include <cmath>

namespace dynette
{

/** Stored as choice indices: the order is part of the saved state. */
enum class BandType { bell = 0, lowShelf, highShelf, highPass, lowPass };
enum class ChannelMode { stereo = 0, left, right, mid, side };

inline constexpr bool hasDynamics (BandType t) noexcept { return t == BandType::bell
                                                               || t == BandType::lowShelf
                                                               || t == BandType::highShelf; }

/** Everything a band reads from its parameters, in DSP units. */
struct BandSettings
{
    bool enabled = false;
    BandType type = BandType::bell;
    float freqHz = 1000.0f, q = 1.0f, gainDb = 0.0f;
    int slope = 0;                                     // 0, 1, 2: 12, 24, 48 dB/oct

    bool dynamic = false;
    fxme::DynamicsMode mode = fxme::DynamicsMode::compress;
    float thresholdDb = -20.0f, ratio = 2.0f, kneeDb = 6.0f;
    float attackMs = 5.0f, releaseMs = 100.0f, rangeDb = 12.0f;

    bool rms = true;
    float rmsWindowMs = 10.0f;
    float blend = 0.0f;                                // 0 feedforward .. 1 feedback
    bool externalSidechain = false;
    bool customDetector = false;
    float detectorFreqHz = 1000.0f, detectorQ = 1.0f;
    bool listen = false;
    ChannelMode channels = ChannelMode::stereo;
};

//==============================================================================
class DynamicEqBand
{
public:
    void prepare (double newSampleRate, int newNumChannels) noexcept
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 48000.0;
        numChannels = newNumChannels > 1 ? 2 : 1;

        eq.prepare (sampleRate);
        pass.prepare (sampleRate);
        detector.prepare (sampleRate);
        ballistics.prepare (sampleRate);
        detFilter.prepare (sampleRate);
        staticDb.reset (sampleRate, 0.02);
        fadeStep = (float) (1.0 / (0.01 * sampleRate));
        configured = false;
        reset();
    }

    void reset() noexcept
    {
        eq.reset();
        pass.reset();
        detector.reset();
        ballistics.reset();
        detFilter.reset();
        prevOut = { 0.0f, 0.0f };
        fade = settings.enabled ? 1.0f : 0.0f;
        staticDb.setCurrentAndTargetValue (settings.gainDb);
    }

    /** Reads the band's settings, once per block. `forceFeedforward` (a
        lookahead is on) sets the blend to 0; so does an external sidechain. */
    void setSettings (const BandSettings& s, bool forceFeedforward) noexcept
    {
        const bool first = ! configured;
        const bool typeChanged = s.type != settings.type;
        const bool domainChanged = s.channels != settings.channels;
        const bool wasDynamicCapable = hasDynamics (settings.type);
        settings = s;
        configured = true;

        if (typeChanged || domainChanged)
        {
            eq.reset();
            pass.reset();
            detFilter.reset();
            prevOut = { 0.0f, 0.0f };
            if (! hasDynamics (s.type) || ! wasDynamicCapable)
                ballistics.reset();
        }

        effectiveChannels = numChannels == 1 ? ChannelMode::stereo : s.channels;

        if (hasDynamics (s.type))
        {
            eq.setShape (s.type == BandType::bell     ? fxme::RegaliaMitraEq::Shape::bell
                       : s.type == BandType::lowShelf ? fxme::RegaliaMitraEq::Shape::lowShelf
                                                      : fxme::RegaliaMitraEq::Shape::highShelf);
            eq.setFrequencyAndQ (s.freqHz, s.q, first || typeChanged);
        }
        else
        {
            pass.setType (s.type == BandType::highPass ? fxme::SvfPassCascade::Type::highPass
                                                       : fxme::SvfPassCascade::Type::lowPass);
            pass.setNumSections (fxme::SvfPassCascade::sectionsForSlope (s.slope));
            pass.setResonance (s.q / 0.70710678f);
            pass.setFrequency (s.freqHz, first || typeChanged);
        }

        if (first)
            staticDb.setCurrentAndTargetValue (s.gainDb);
        else
            staticDb.setTargetValue (s.gainDb);

        computer.set (s.mode, s.thresholdDb, s.ratio, s.kneeDb, s.rangeDb);
        ballistics.setTimes (s.attackMs * 0.001f, s.releaseMs * 0.001f);
        detector.setMode (s.rms ? fxme::LevelDetector::Mode::rms : fxme::LevelDetector::Mode::peak);
        detector.setRmsWindow (s.rmsWindowMs * 0.001f);

        blend = (forceFeedforward || s.externalSidechain) ? 0.0f : fxme::jlimit (0.0f, 1.0f, s.blend);

        if (s.customDetector)
            detFilter.set (DetectorFilter::Kind::bandPass, s.detectorFreqHz, s.detectorQ, first);
        else if (s.type == BandType::lowShelf)
            detFilter.set (DetectorFilter::Kind::lowPass, s.freqHz, 0.7071f, first);
        else if (s.type == BandType::highShelf)
            detFilter.set (DetectorFilter::Kind::highPass, s.freqHz, 0.7071f, first);
        else
            detFilter.set (DetectorFilter::Kind::bandPass, s.freqHz, s.q, first);

        if (first)
            fade = s.enabled ? 1.0f : 0.0f;
    }

    /** True when the band does anything (enabled, or fading out). */
    bool isActive() const noexcept { return settings.enabled || fade > 0.0f; }

    bool isListening() const noexcept { return settings.listen && settings.enabled && hasDynamics (settings.type); }

    /** One sample. `chain` is the series signal (L, R), processed in place;
        `input` the detector's input tap (L, R); `sidechain` the external
        sidechain (L, R) or null when there is none; `listen` the listen bus
        (L, R) this band adds its detector signal to when listening. */
    void process (float* chain, const float* input, const float* sidechain, float* listen) noexcept
    {
        // Enable / disable crossfade.
        const float fadeTarget = settings.enabled ? 1.0f : 0.0f;
        if (fade != fadeTarget)
        {
            fade = fadeTarget > fade ? fxme::jmin (fadeTarget, fade + fadeStep)
                                     : fxme::jmax (fadeTarget, fade - fadeStep);
            if (fade <= 0.0f)
            {
                reset();
                return;
            }
        }

        // 1. The band's domain: up to two signals d[0], d[1].
        std::array<float, 2> d {};
        const int n = toDomain (chain, d);

        float gDb = staticDb.getNextValue();
        float dynDb = 0.0f;

        if (hasDynamics (settings.type))
        {
            // 2. Detector input, in the same domain.
            const float* src = (settings.externalSidechain && sidechain != nullptr) ? sidechain : input;
            std::array<float, 2> s {};
            toDomain (src, s);

            std::array<float, 2> f {};
            for (int c = 0; c < n; ++c)
            {
                const float det = (1.0f - blend) * s[(size_t) c] + blend * prevOut[(size_t) c];
                f[(size_t) c] = detFilter.process (c, det);      // 3.
            }
            detFilter.advance();

            // 4. Level, curve, ballistics.
            const float level = n == 2 ? detector.processLinked (f[0], f[1]) : detector.process (f[0]);
            levelMax = fxme::jmax (levelMax, level);
            const float target = settings.dynamic ? computer.gainDb (level) : 0.0f;
            dynDb = ballistics.process (target);
            gDb += dynDb;

            if (isListening())
            {
                if (n == 2)
                {
                    listen[0] += f[0];
                    listen[1] += f[1];
                }
                else
                {
                    listen[0] += f[0];
                    listen[1] += f[0];
                }
            }

            // 5. The section.
            eq.advance (fxme::Decibels::decibelsToGain (gDb, -200.0f));
            std::array<float, 2> y {};
            for (int c = 0; c < n; ++c)
            {
                y[(size_t) c] = eq.process (c, d[(size_t) c]);
                prevOut[(size_t) c] = y[(size_t) c];
                y[(size_t) c] = d[(size_t) c] + fade * (y[(size_t) c] - d[(size_t) c]);
            }
            fromDomain (chain, y);
        }
        else
        {
            pass.advance();
            std::array<float, 2> y {};
            for (int c = 0; c < n; ++c)
            {
                const float out = pass.process (c, d[(size_t) c]);
                y[(size_t) c] = d[(size_t) c] + fade * (out - d[(size_t) c]);
            }
            fromDomain (chain, y);
        }

        lastStaticDb = gDb - dynDb;
        lastDynDb = dynDb;
    }

    /** After each block: publishes what the GUI draws. */
    void publish() noexcept
    {
        appliedDb.store (settings.enabled && hasDynamics (settings.type) ? lastStaticDb + lastDynDb : lastStaticDb,
                         std::memory_order_relaxed);
        dynamicDb.store (lastDynDb, std::memory_order_relaxed);
        // The GUI takes the highest level since its last read (exchange);
        // this only ever raises it, so a short peak is not lost between reads.
        float current = publishedLevel.load (std::memory_order_relaxed);
        while (levelMax > current
               && ! publishedLevel.compare_exchange_weak (current, levelMax, std::memory_order_relaxed))
        {
        }
        levelMax = fxme::LevelDetector::floorDb;
    }

    //==========================================================================
    // GUI side, any thread.

    /** The total gain the section applied last (static + dynamic), in dB. */
    float getAppliedGainDb() const noexcept { return appliedDb.load (std::memory_order_relaxed); }

    /** Its dynamic part, in dB. */
    float getDynamicGainDb() const noexcept { return dynamicDb.load (std::memory_order_relaxed); }

    /** The highest detector level since the previous call (dBFS), from one
        reader. */
    float takeDetectorLevelDb() noexcept
    {
        return publishedLevel.exchange (fxme::LevelDetector::floorDb, std::memory_order_relaxed);
    }

private:
    //==========================================================================
    /** The detector's own filter: one SVF per channel, its frequency gliding
        over 20 ms like the band's. */
    class DetectorFilter
    {
    public:
        enum class Kind { bandPass, lowPass, highPass };

        void prepare (double sr) noexcept
        {
            sampleRate = sr;
            smoothSteps = fxme::jmax (1, (int) (0.02 * sr));
            stepsLeft = 0;
            logF = logTarget;
            update();
        }

        void reset() noexcept
        {
            for (auto& f : svf)
                f.reset();
        }

        void set (Kind k, float hz, float q, bool snap) noexcept
        {
            if (k != kind)
            {
                kind = k;
                reset();
            }
            const double t = std::log (fxme::jlimit (10.0, 0.49 * sampleRate, (double) hz));
            const double newK = 1.0 / fxme::jmax (0.05, (double) q);
            const bool kChanged = newK != damping;
            damping = newK;

            if (snap)
            {
                logF = logTarget = t;
                stepsLeft = 0;
                update();
                return;
            }
            if (t != logTarget)
            {
                logTarget = t;
                stepsLeft = smoothSteps;
                step = (logTarget - logF) / stepsLeft;
            }
            else if (kChanged)
                update();
        }

        void advance() noexcept
        {
            if (stepsLeft <= 0)
                return;
            logF = --stepsLeft == 0 ? logTarget : logF + step;
            update();
        }

        float process (int c, float x) noexcept
        {
            auto& f = svf[(size_t) c];
            switch (kind)
            {
                case Kind::lowPass:  return f.lowPass (x);
                case Kind::highPass: return f.highPass (x);
                case Kind::bandPass: break;
            }
            return f.bandPass (x);
        }

    private:
        void update() noexcept
        {
            const double g = fxme::TptSvf::gFor (std::exp (logF), sampleRate);
            for (auto& f : svf)
                f.setup (g, damping);
        }

        double sampleRate = 48000.0;
        Kind kind = Kind::bandPass;
        double logF = std::log (1000.0), logTarget = std::log (1000.0), step = 0.0, damping = 1.0;
        int stepsLeft = 0, smoothSteps = 960;
        std::array<fxme::TptSvf, 2> svf {};
    };

    //==========================================================================
    /** Maps an (L, R) pair to the band's domain; returns how many signals. */
    int toDomain (const float* lr, std::array<float, 2>& d) const noexcept
    {
        const float l = lr[0], r = numChannels > 1 ? lr[1] : lr[0];
        switch (effectiveChannels)
        {
            case ChannelMode::stereo:
                d[0] = l; d[1] = r;
                return numChannels;
            case ChannelMode::left:  d[0] = l; return 1;
            case ChannelMode::right: d[0] = r; return 1;
            case ChannelMode::mid:   d[0] = 0.5f * (l + r); return 1;
            case ChannelMode::side:  d[0] = 0.5f * (l - r); return 1;
        }
        return 1;
    }

    /** Writes the processed domain signals back into the (L, R) chain. */
    void fromDomain (float* lr, const std::array<float, 2>& y) const noexcept
    {
        switch (effectiveChannels)
        {
            case ChannelMode::stereo:
                lr[0] = y[0];
                if (numChannels > 1)
                    lr[1] = y[1];
                return;
            case ChannelMode::left:  lr[0] = y[0]; return;
            case ChannelMode::right: lr[1] = y[0]; return;
            case ChannelMode::mid:
            {
                const float side = 0.5f * (lr[0] - lr[1]);
                lr[0] = y[0] + side;
                lr[1] = y[0] - side;
                return;
            }
            case ChannelMode::side:
            {
                const float mid = 0.5f * (lr[0] + lr[1]);
                lr[0] = mid + y[0];
                lr[1] = mid - y[0];
                return;
            }
        }
    }

    double sampleRate = 48000.0;
    int numChannels = 2;
    BandSettings settings;
    bool configured = false;
    ChannelMode effectiveChannels = ChannelMode::stereo;

    fxme::RegaliaMitraEq eq;
    fxme::SvfPassCascade pass;
    fxme::LevelDetector detector;
    fxme::GainComputer computer;
    fxme::GainBallistics ballistics;
    DetectorFilter detFilter;
    fxme::SmoothedValue<float> staticDb { 0.0f };

    float blend = 0.0f;
    std::array<float, 2> prevOut {};
    float fade = 0.0f, fadeStep = 0.002f;

    float lastStaticDb = 0.0f, lastDynDb = 0.0f;
    float levelMax = fxme::LevelDetector::floorDb;

    std::atomic<float> appliedDb { 0.0f }, dynamicDb { 0.0f };
    std::atomic<float> publishedLevel { fxme::LevelDetector::floorDb };
};

} // namespace dynette
