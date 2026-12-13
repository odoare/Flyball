/*
  ------------------------------------------------------------------------------
    DynamicEqEngine.h

    Flyball's processing at the (possibly oversampled) working rate: the
    lookahead delay on the main path, the numBands bands in series, and the
    listen bus. JUCE-free, like the band.

        input  -> lookahead delay -> band 1 -> ... -> band N -> output
          |                            ^              ^
          +---- detector input tap ----+---- ... -----+

    Every band's detector reads the undelayed input (its feedforward tap),
    the external sidechain, or its own output (feedback): the delay is the
    lookahead, the time the detectors see the signal before the bands act on
    it. With a lookahead the feedback tap would be time-misaligned with the
    input tap, so every band runs feedforward then (DynamicEqBand::
    setSettings' forceFeedforward). That is the "simpler alternative" of the
    description: one global rule rather than a per-band one.

    When any band listens, the output is the sum of the listening bands'
    detector signals instead of the chain.

    Threading: prepare() allocates (message thread, prepareToPlay);
    setWorkingRate() does not and may be called from the audio thread
    (oversampling changes); process() is the audio thread.

    Author: Olivier Doaré, github.com/odoare
    (c) 2026 Olivier Doaré
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#pragma once

#include "DynamicEqBand.h"

#include <algorithm>
#include <array>
#include <vector>

namespace flyball
{

/** The number of bands. Everything else (parameters, GUI, presets) loops
    over it; raising it is state-compatible, lowering it is not. */
inline constexpr int numBands = 8;

class DynamicEqEngine
{
public:
    /** `maxDelaySamples`: the longest lookahead at the highest working rate. */
    void prepare (double workingRate, int numChannelsIn, int maxDelaySamples)
    {
        numChannels = numChannelsIn > 1 ? 2 : 1;
        delaySize = maxDelaySamples + 1;
        for (auto& d : delay)
            d.assign ((size_t) delaySize, 0.0f);
        setWorkingRate (workingRate);
    }

    /** Re-prepares the bands for another rate (no allocation). */
    void setWorkingRate (double workingRate) noexcept
    {
        rate = workingRate;
        for (auto& b : bands)
            b.prepare (rate, numChannels);
        reset();
    }

    void reset() noexcept
    {
        for (auto& d : delay)
            std::fill (d.begin(), d.end(), 0.0f);
        writePos = 0;
        for (auto& b : bands)
            b.reset();
    }

    double getWorkingRate() const noexcept { return rate; }

    /** Lookahead in working-rate samples (clamped to what was prepared). */
    void setLookahead (int samples) noexcept
    {
        lookahead = fxme::jlimit (0, delaySize - 1, samples);
    }

    int getLookahead() const noexcept { return lookahead; }

    void setBandSettings (int band, const BandSettings& s) noexcept
    {
        bands[(size_t) band].setSettings (s, lookahead > 0);
    }

    DynamicEqBand& getBand (int band) noexcept { return bands[(size_t) band]; }
    const DynamicEqBand& getBandConst (int band) const noexcept { return bands[(size_t) band]; }

    /** Processes `numSamples` of `main` (numChannels channels) in place.
        `sidechain` may be null (no sidechain bus); `scChannels` 1 or 2. */
    void process (float* const* main, const float* const* sidechain, int scChannels, int numSamples) noexcept
    {
        bool listening = false;
        for (auto& b : bands)
            listening = listening || b.isListening();

        for (int n = 0; n < numSamples; ++n)
        {
            std::array<float, 2> in { main[0][n], numChannels > 1 ? main[1][n] : main[0][n] };

            // Lookahead: the chain runs on the delayed signal.
            std::array<float, 2> chain = in;
            if (lookahead > 0)
            {
                int r = writePos - lookahead;
                if (r < 0)
                    r += delaySize;
                for (int c = 0; c < numChannels; ++c)
                {
                    delay[(size_t) c][(size_t) writePos] = in[(size_t) c];
                    chain[(size_t) c] = delay[(size_t) c][(size_t) r];
                }
                if (++writePos >= delaySize)
                    writePos = 0;
                if (numChannels == 1)
                    chain[1] = chain[0];
            }

            std::array<float, 2> sc {};
            const float* scPtr = nullptr;
            if (sidechain != nullptr && scChannels > 0)
            {
                sc[0] = sidechain[0][n];
                sc[1] = scChannels > 1 ? sidechain[1][n] : sc[0];
                scPtr = sc.data();
            }

            std::array<float, 2> listen {};
            for (auto& b : bands)
                if (b.isActive())
                    b.process (chain.data(), in.data(), scPtr, listen.data());

            const auto& out = listening ? listen : chain;
            main[0][n] = out[0];
            if (numChannels > 1)
                main[1][n] = out[1];
        }

        for (auto& b : bands)
            b.publish();
    }

private:
    double rate = 48000.0;
    int numChannels = 2;
    std::array<DynamicEqBand, numBands> bands;

    std::array<std::vector<float>, 2> delay;
    int delaySize = 1, writePos = 0, lookahead = 0;
};

} // namespace flyball
