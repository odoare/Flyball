/*
  ------------------------------------------------------------------------------
    EngineTests.cpp

    Flyball's engine (DynamicEqEngine + DynamicEqBand) offline, against
    FxmeCore alone:

      1. Every band off: the signal passes untouched.
      2. A static bell of +6 dB at 1 kHz: a 1 kHz tone comes out 6 dB up.
      3. Dynamic compression: a bell at 1 kHz, threshold -30 dBFS, 4:1, RMS
         detection on the band-matched filter; a 1 kHz tone of RMS -13 dBFS
         is 17 dB over and comes out 12.75 dB down.
      4. Feedback (blend 100 %): the same settings compress less, as the
         detector now hears the reduced output (exactly 1/(1 + slope) of the
         feedforward reduction for a hard knee).
      5. Upward compression fed back (the positive loop) stays bounded by its
         range.
      6. Mid band: a pure side signal (L = -R) goes through a mid-only bell
         untouched; a pure mid one is boosted.
      7. External sidechain: a quiet main signal is ducked by a loud key.
      8. Lookahead: the chain is delayed by exactly the lookahead.
      9. Listen: the output is the detector signal (the band-pass of the
         input), not the chain.

    Build with -DFLYBALL_BUILD_TESTS=ON, run FlyballEngineTests. Exit code 0
    when everything passes.

    Author: Olivier Doaré, github.com/odoare
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#include "DynamicEqEngine.h"

#include <cmath>
#include <cstdio>
#include <vector>

static int failures = 0;
static void check (bool ok, const char* what)
{
    std::printf ("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (! ok)
        ++failures;
}

namespace
{
    constexpr double pi = 3.141592653589793238;
    constexpr double sr = 48000.0;

    double toDb (double g) { return 20.0 * std::log10 (std::max (g, 1.0e-12)); }

    struct Run
    {
        std::vector<float> l, r;
    };

    /** Runs `seconds` of a tone (amplitudes aL, aR) through the engine, with
        an optional sidechain tone, in blocks of 256. */
    Run run (flyball::DynamicEqEngine& e, double hz, float aL, float aR, double seconds,
             float scAmp = 0.0f, bool withSidechain = false)
    {
        const int total = (int) (seconds * sr), block = 256;
        Run out;
        out.l.resize ((size_t) total);
        out.r.resize ((size_t) total);
        std::vector<float> sl ((size_t) block), sr2 ((size_t) block);

        for (int start = 0; start < total; start += block)
        {
            const int n = std::min (block, total - start);
            for (int i = 0; i < n; ++i)
            {
                const float s = (float) std::sin (2.0 * pi * hz * (start + i) / sr);
                out.l[(size_t) (start + i)] = aL * s;
                out.r[(size_t) (start + i)] = aR * s;
                sl[(size_t) i] = sr2[(size_t) i] = scAmp * s;
            }
            float* chans[2] = { out.l.data() + start, out.r.data() + start };
            const float* sc[2] = { sl.data(), sr2.data() };
            e.process (chans, withSidechain ? sc : nullptr, 2, n);
        }
        return out;
    }

    /** Amplitude over the last `seconds` of a signal (RMS x sqrt 2). */
    double amplitude (const std::vector<float>& x, double seconds = 0.2)
    {
        const int n = (int) (seconds * sr);
        double s = 0.0;
        for (size_t i = x.size() - (size_t) n; i < x.size(); ++i)
            s += (double) x[i] * x[i];
        return std::sqrt (2.0 * s / n);
    }

    void initEngine (flyball::DynamicEqEngine& e)
    {
        e.prepare (sr, 2, 1024);
        for (int b = 0; b < flyball::numBands; ++b)
            e.setBandSettings (b, {});
    }

    flyball::BandSettings compressor1k()
    {
        flyball::BandSettings s;
        s.enabled = true;
        s.type = flyball::BandType::bell;
        s.freqHz = 1000.0f;
        s.q = 1.0f;
        s.dynamic = true;
        s.mode = fxme::DynamicsMode::compress;
        s.thresholdDb = -30.0f;
        s.ratio = 4.0f;
        s.kneeDb = 0.0f;
        s.rangeDb = 24.0f;
        s.attackMs = 1.0f;
        s.releaseMs = 50.0f;
        s.rms = true;
        s.rmsWindowMs = 50.0f;
        return s;
    }

    bool near (double a, double b, double tol) { return std::abs (a - b) <= tol; }
}

int main()
{
    std::printf ("Flyball engine\n");
    char what[256];

    // 1. all off
    {
        flyball::DynamicEqEngine e;
        initEngine (e);
        auto out = run (e, 440.0, 0.5f, 0.25f, 0.2);
        double worst = 0.0;
        for (size_t i = 0; i < out.l.size(); ++i)
        {
            const double s = std::sin (2.0 * pi * 440.0 * (double) i / sr);
            worst = std::max ({ worst, std::abs (out.l[i] - 0.5 * s), std::abs (out.r[i] - 0.25 * s) });
        }
        std::snprintf (what, sizeof what, "all bands off: untouched (max error %.2e)", worst);
        check (worst < 1.0e-6, what);
    }

    // 2. static bell
    {
        flyball::DynamicEqEngine e;
        initEngine (e);
        flyball::BandSettings s;
        s.enabled = true;
        s.freqHz = 1000.0f;
        s.q = 2.0f;
        s.gainDb = 6.0f;
        e.setBandSettings (0, s);
        auto out = run (e, 1000.0, 0.25f, 0.25f, 0.5);
        const double g = toDb (amplitude (out.l) / 0.25);
        std::snprintf (what, sizeof what, "static bell +6 dB at 1 kHz: %.2f dB", g);
        check (near (g, 6.0, 0.05), what);
    }

    // 3. feedforward compression, 4. feedback
    double ffGain = 0.0;
    {
        const float amp = (float) std::pow (10.0, -10.0 / 20.0);   // RMS -13 dBFS
        flyball::DynamicEqEngine e;
        initEngine (e);
        e.setBandSettings (0, compressor1k());
        auto out = run (e, 1000.0, amp, amp, 1.0);
        ffGain = toDb (amplitude (out.l) / amp);
        std::snprintf (what, sizeof what, "compress 4:1 at -30, tone RMS -13 dBFS: %.2f dB (want -12.75)", ffGain);
        check (near (ffGain, -12.75, 0.4), what);

        auto fb = compressor1k();
        fb.blend = 1.0f;
        flyball::DynamicEqEngine e2;
        initEngine (e2);
        e2.setBandSettings (0, fb);
        auto out2 = run (e2, 1000.0, amp, amp, 1.0);
        const double fbGain = toDb (amplitude (out2.l) / amp);
        // Feedback: GR = -s (L + GR - T)  ->  GR = -s (L - T) / (1 + s), s = 3/4.
        const double want = -0.75 * 17.0 / 1.75;
        std::snprintf (what, sizeof what, "same in feedback: %.2f dB (want %.2f)", fbGain, want);
        check (near (fbGain, want, 0.5), what);
    }

    // 5. upward compression fed back stays within its range
    {
        auto s = compressor1k();
        s.mode = fxme::DynamicsMode::upwardCompress;
        s.thresholdDb = -10.0f;
        s.ratio = 20.0f;
        s.rangeDb = 6.0f;
        s.blend = 1.0f;
        flyball::DynamicEqEngine e;
        initEngine (e);
        e.setBandSettings (0, s);
        const float amp = 0.05f;
        auto out = run (e, 1000.0, amp, amp, 1.0);
        double peak = 0.0;
        for (auto v : out.l)
            peak = std::max (peak, (double) std::abs (v));
        const double g = toDb (amplitude (out.l) / amp);
        std::snprintf (what, sizeof what, "upward compress, full feedback, range 6: %.2f dB, finite", g);
        check (std::isfinite (peak) && g <= 6.05 && g > 5.0, what);
    }

    // 6. mid band
    {
        flyball::BandSettings s;
        s.enabled = true;
        s.freqHz = 1000.0f;
        s.gainDb = 9.0f;
        s.channels = flyball::ChannelMode::mid;
        flyball::DynamicEqEngine e;
        initEngine (e);
        e.setBandSettings (0, s);
        auto side = run (e, 1000.0, 0.2f, -0.2f, 0.5);
        flyball::DynamicEqEngine e2;
        initEngine (e2);
        e2.setBandSettings (0, s);
        auto mid = run (e2, 1000.0, 0.2f, 0.2f, 0.5);
        const double sideG = toDb (amplitude (side.l) / 0.2), midG = toDb (amplitude (mid.l) / 0.2);
        std::snprintf (what, sizeof what, "mid bell +9: side signal %.2f dB, mid signal %.2f dB", sideG, midG);
        check (near (sideG, 0.0, 0.01) && near (midG, 9.0, 0.05), what);
    }

    // 7. external sidechain
    {
        auto s = compressor1k();
        s.externalSidechain = true;
        s.blend = 1.0f;          // forced to 0 by the sidechain
        flyball::DynamicEqEngine e;
        initEngine (e);
        e.setBandSettings (0, s);
        const float amp = 0.01f;   // -40 dBFS: under the threshold on its own
        auto out = run (e, 1000.0, amp, amp, 1.0, 0.316f, true);
        const double g = toDb (amplitude (out.l) / amp);
        std::snprintf (what, sizeof what, "external key at RMS -13 dBFS ducks a -43 dBFS tone: %.2f dB", g);
        check (near (g, -12.75, 0.4), what);
    }

    // 8. lookahead
    {
        flyball::DynamicEqEngine e;
        initEngine (e);
        e.setLookahead (100);
        std::vector<float> l (400, 0.0f), r (400, 0.0f);
        l[10] = r[10] = 1.0f;
        float* chans[2] = { l.data(), r.data() };
        e.process (chans, nullptr, 0, 400);
        const bool ok = std::abs (l[110] - 1.0f) < 1e-6f && std::abs (l[10]) < 1e-6f;
        check (ok, "lookahead of 100 samples delays the chain by 100 samples");
    }

    // 9. listen
    {
        auto s = compressor1k();
        s.dynamic = false;
        s.listen = true;
        s.q = 4.0f;
        flyball::DynamicEqEngine e;
        initEngine (e);
        e.setBandSettings (0, s);
        auto at = run (e, 1000.0, 0.3f, 0.3f, 0.5);
        flyball::DynamicEqEngine e2;
        initEngine (e2);
        e2.setBandSettings (0, s);
        auto off = run (e2, 4000.0, 0.3f, 0.3f, 0.5);
        const double gAt = toDb (amplitude (at.l) / 0.3), gOff = toDb (amplitude (off.l) / 0.3);
        std::snprintf (what, sizeof what, "listen: band-pass at 1 kHz, %.2f dB at 1 kHz, %.2f dB at 4 kHz",
                       gAt, gOff);
        check (near (gAt, 0.0, 0.1) && gOff < -10.0, what);
    }

    std::printf (failures == 0 ? "All passed.\n" : "%d failure(s).\n", failures);
    return failures == 0 ? 0 : 1;
}
