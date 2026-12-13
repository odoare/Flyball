# Flyball architecture

Flyball is an FX-Mechanics JUCE audio effect: a multi-band dynamic
equalizer. Each of its eight bands is a parametric section (bell, low or high
shelf, high- or low-pass) whose gain can be static, dynamic, or both. The
dynamic gain comes from a per-band level detector with every option exposed:
peak or RMS, a continuous blend from feedforward to feedback, stereo linked,
left, right, mid or side, and the plugin's input or an external sidechain.

The interface is built around a real-time spectrum display on which the bands
are dragged directly, and which shows what the plugin is doing: the live EQ
curve moves with the gains the audio thread actually applies.

The specification this was built from is `doc/Plugin Description.md`. This
document describes the plugin as it is implemented, including where and why
the implementation departs from the specification. It is the first thing to
read when picking the project back up; keep it in sync with the code.

## Status

First implementation (2026-10-05). Every part of the specification is in place,
with the decisions listed under "Departures from the specification" below.

What has been verified:

- the new FxmeTools core DSP, by its tests (`core/tests/CoreDynamicEqTests.cpp`,
  42 checks, among them the cut / boost mirror and the explicit 0 dB crossing
  click test the specification asks for), and the whole core suite (16 test
  programs) still passing;
- Flyball's own engine (`tests/EngineTests.cpp`, 9 checks: transparency,
  static gain, feedforward and feedback compression against their closed-form
  values, the upward feedback loop bounded by its range, mid / side separation,
  external sidechain, lookahead, listen);
- every plugin source file compiles (`g++ -fsyntax-only` with JUCE's
  recommended warnings), and the CMake configure succeeds.

What has not: the plugin has not been built, linked or run in a host. That
is the next step (`doc/todo.md` item 1).

## Signal flow

```
                       ┌────────────── dry (delayed by the latency) ─────────────────┐
                       │                                                             │
  in ──> input gain ──>┼─> [oversample up] ──> lookahead delay ──> band 1 ──> ... ──> band 8
                       │                            │                ^                  │
                       │                            └─ detector tap ─┘ (each band)      │
                       │                                                                v
                       │                     [oversample down] <────────────────────────┘
                       │                             │
                       │                       output gain
                       │                             │
                       └──────────> dry / wet mix <──┘ ──> bypass crossfade ──> out
```

Each band, per sample:

```
  detector input = (1 - b) * input tap + b * output tap (previous sample)
                   or the external sidechain (b forced to 0)
               ──> detector filter (band-matched, or custom band-pass)
               ──> level (peak, or RMS over the window; linked: max peak / mean power)
               ──> gain computer (mode, threshold, ratio, knee, range clamp)
               ──> ballistics (attack / release, in dB)
               ──> dynamic gain (dB) + static gain (dB, smoothed 20 ms) ──> G
               ──> Regalia-Mitra section with gain G
```

The input tap is the plugin's input after the input gain and before the
lookahead delay, mapped to the band's channel domain. The output tap is the
band's own output (not the summed output: out-of-band energy would dominate
and make it pump), one sample late, which is what closes the loop.

## Where the code lives

FxmeTools is two halves (see `../FxmeTools/CLAUDE.md`). New code added for
Flyball went to FxmeTools wherever it is not specific to this plugin.

| File | Half | What |
|---|---|---|
| `../FxmeTools/core/FxmeTools/dsp/RegaliaMitraEq.h` | FxmeTools core (new) | The bell and the two shelves, gain outside the recursion, cut correction, frequency / Q glide, exact magnitude response for drawing. |
| `../FxmeTools/core/FxmeTools/dsp/TptSvf.h` | FxmeTools core (new) | The trapezoidal SVF (Cytomic form) with analog-prototype responses, and `SvfPassCascade`, the 12 / 24 / 48 dB/oct Butterworth high- and low-passes. |
| `../FxmeTools/core/FxmeTools/dsp/DynamicGainComputer.h` | FxmeTools core (new) | `LevelDetector` (peak, RMS), `GainComputer` (four modes, knee, range), `GainBallistics` (attack / release in dB). |
| `../FxmeTools/core/tests/CoreDynamicEqTests.cpp` | FxmeTools core (new) | Tests of the three headers above. |
| `../FxmeTools/FxmeTools/components/DynamicsMeter.h` | FxmeTools module (new) | Detector level against a draggable threshold marker, plus a bipolar gain-change bar. |
| `../FxmeTools/FxmeTools/components/StereoLevelMeter.h` | FxmeTools module (new) | Compact 1 or 2 channel RMS + peak-hold meter. |
| `../FxmeTools/FxmeTools/presets/AbComparison.h` | FxmeTools module (new) | Two slots of the APVTS state, A and B. |
| `../FxmeTools/FxmeTools/components/AbCompareBar.h` | FxmeTools module (new) | Its widget: A, B, copy. |
| `Source/dsp/DynamicEqBand.h` | Flyball (JUCE-free) | One band: channel domain, detector chain, gain, section, enable crossfade, GUI atomics. |
| `Source/dsp/DynamicEqEngine.h` | Flyball (JUCE-free) | The bands in series, the lookahead delay, the listen bus; `numBands`. |
| `Source/PluginProcessor.*` | Flyball | APVTS, presets, A/B, oversampling, gains, dry path, bypass, meters, spectrum taps, latency reporting. |
| `Source/ParamIDs.h` | Flyball | Every parameter ID, range, default, choice list and display text. |
| `Source/ParamHelpers.h` | Flyball | Setting parameters from the GUI through the host, inside gestures. |
| `Source/EqDisplay.*` | Flyball | The spectrum and curves view with the nodes. |
| `Source/BandPanel.*` | Flyball | The band selector and the selected band's controls and meter. |
| `Source/GlobalBar.*` | Flyball | The global controls: a column right of the spectrum. |
| `Source/PluginEditor.*` | Flyball | The window: top bar, the three panes, splash, tooltips. |
| `Source/Theme.h`, `Tooltips.h`, `AppSettings.h` | Flyball | Look, every hover string, the machine-wide "?" setting. |
| `tests/EngineTests.cpp` | Flyball | Offline engine tests (FxmeCore only). |

The band and the engine are JUCE-free but stay in `Source/`: they are the
plugin's own composition of the core pieces (its parameter semantics, its
channel modes, its lookahead rule). If a second plugin ever needs a dynamic
EQ band, `DynamicEqBand` is the candidate to promote into core
(`doc/todo.md`).

## DSP

### The bell (Regalia-Mitra, with the cut correction)

`y = (1 + G)/2 x + (1 - G)/2 A(x)`, where `A` is a second-order allpass. It
is implemented as a two-stage Gray-Markel lattice, whose reflection
coefficients are decoupled: `k1 = -cos(w0)` carries the frequency,
`k2 = -c` the bandwidth, with `c = (tan(wb/2) - V) / (tan(wb/2) + V)` and
`wb = w0 / Q`.

G being a scalar outside the recursion, it is applied per sample at no cost.
The cut correction (Zolzer) sets `V = G` for cuts and `V = 1` for boosts, so
a cut of x dB is the exact inverse of a boost of x dB (the test checks that
the two dB responses sum to 0 within 0.0001 dB at every frequency, for the
bell and both shelves, at 3, 12 and 24 dB). `V = min(G, 1)` is continuous at
0 dB, so a band whose total gain crosses 0 dB (a static boost with a dynamic
cut) moves from one regime to the other without a jump. V additionally goes
through a 0.5 ms one-pole before it reaches the coefficient, so that a step
in G (a preset load) becomes a fast glide of the bandwidth rather than a step.
The lattice tolerates its coefficient moving every sample.

The click test (`CoreDynamicEqTests`, part 3) ramps the gain from +6 to -6 dB
in 2 ms with a tone at the band's centre and checks that the output's
second difference (what a click is made of) stays within the bound a clean
tone at the louder gain has. It does for the bell and both shelves, and also
when the frequency jumps a decade during the crossing.

Frequency and Q changes glide as a linear ramp of their logarithms over
20 ms; the coefficients are recomputed every sample while they move. G is
smoothed by nothing but the band's ballistics, as specified. The static gain
is a parameter the user moves, so it has its own 20 ms ramp (in dB) before it
is added to the dynamic gain; without it a static gain automation would
zipper.

### The shelves

Same principle, `y = x + (G - 1) S(x)`, with S a second-order low-pass (low
shelf) or high-pass (high shelf) from a trapezoidal SVF whose Q is the
shelf's slope / resonance control (0.71: no overshoot). In a cut, S's cutoff
and Q are moved (cutoff / sqrt V for the low shelf, cutoff * sqrt V for the
high shelf, Q / sqrt V), which makes the cut the exact inverse of the boost,
as for the bell. The derivation: for a boost `H = (s^2 + w s/Q + G w^2) /
(s^2 + w s/Q + w^2)`, the inverse of the boost by 1/G is again of the form
`1 + (G - 1) LP'` with `w' = w / sqrt G` and `Q' = Q / sqrt G` (and the
mirror for the high shelf). The SVF is used because these coefficients move
with G every sample in a cut, which a direct-form biquad does not tolerate.

The frequency of a shelf is its "full gain" corner: the gain reaches G at it
and returns to 0 dB about a factor sqrt G away, on both sides of 0 dB.

### High- and low-pass

Static only (the dynamic and detection sections are hidden). One, two or
four SVF sections for 12, 24 or 48 dB/oct, Butterworth dampings; the band's
Q scales the Q of the sharpest section (0.71 is a plain Butterworth), so Q
acts as resonance. The cutoff glides like the other bands'.

### The detector

- Channel domain. A band acts on the stereo pair linked (one gain for both),
  on L or R alone, or on M or S (`M = (L + R)/2`, `S = (L - R)/2`, decoded
  exactly as `L = M + S`, `R = M - S`). The encode and decode are per band and
  per sample, so bands in different modes follow each other in the series
  chain. The detector input is mapped to the same domain. In mono every band
  is "stereo" (the single channel) and the L / R / M / S choices are greyed.
- Blend: `(1 - b) * input tap + b * output tap`, before the detector filter.
- Detector filter: band-matched is a band-pass at the band's frequency and Q
  for a bell, a 12 dB/oct low-pass (low shelf) or high-pass (high shelf) at
  the shelf frequency; custom is a band-pass of its own frequency and Q. An
  SVF (0 dB at its centre), gliding over 20 ms like the band.
- Level: peak is the rectified sample in dBFS; RMS a one-pole average of the
  power with the RMS window as time constant (a full-scale sine reads -3 dBFS).
  Linked stereo takes the larger peak or the mean power of the two.
- Gain computer, with x = level - threshold: compress `-(1 - 1/R) x` above,
  expand `(R - 1) x` below, upward compress `-(1 - 1/R) x` below (a boost),
  upward expand `(R - 1) x` above (a boost). The knee is the quadratic join,
  centred on the threshold. Range is a hard clamp on the size of the gain
  change in the mode's direction. An infinite ratio is the top of the Ratio
  control (stored as 30, shown as "inf:1"); in expand it makes a gate.
- Ballistics, in dB, on the computed gain: attack when the gain moves away
  from 0 dB, release when it comes back. Time constants in seconds, so they
  do not depend on the sample rate (tested at 44.1 and 192 kHz).
- Feedback with the upward modes is a positive loop; the range clamp bounds
  it (tested: full feedback, ratio 20, range 6 settles at exactly +6 dB). The
  band panel shows a warning when an upward mode is fed back more than 50 %.
- When dynamics are switched off, the dynamic gain releases back to 0 dB with
  the band's release time rather than jumping.
- Listen sends the filtered detector signal (after the blend and the filter)
  to the output instead of the chain. Several bands listening are summed.

Enabling or disabling a band crossfades it over 10 ms. Changing a band's type
or channel mode resets its filter state (a possible click, on a user action
only; `doc/todo.md`).

### Global processing

- Lookahead (0 to 10 ms): the chain runs on the input delayed by the
  lookahead, while the detectors read the undelayed input. Because a feedback
  tap would then be time-misaligned with the input tap, a lookahead above 0
  makes every band detect feedforward (see the departures below).
- Oversampling (off, 2x, 4x): JUCE's polyphase IIR half-band oversampler with
  integer latency, on the main signal and, separately, on the sidechain; the
  bands and the lookahead delay run at the oversampled rate. Switching it
  re-rates the bands without allocating (all three configurations are
  prepared in `prepareToPlay`).
- Reported latency: lookahead + oversampling filter latency, in host-rate
  samples. The audio thread computes it when either changes and a 10 Hz
  message-thread timer passes it to `setLatencySamples`.
- Dry path: the untouched input (before the input gain), delayed by exactly
  the reported latency, so the mix and the bypass are aligned at any setting.
- Mix, output gain and bypass are smoothed over 20 ms; bypass crossfades to
  the delayed dry signal. The bypass parameter is the host's bypass
  (`getBypassParameter`), and `processBlockBypassed` takes the same path.
- Host blocks larger than the size given to `prepareToPlay` are processed in
  chunks of that size.

### Realtime safety

Nothing on the audio thread allocates, locks or logs: parameters are read
through cached `std::atomic<float>*`, the engine's delay buffers, the dry
line and the oversamplers are allocated in `prepareToPlay`, and the core
classes are allocation-free. GUI data goes out through `fxme::SpectrumTap`
(lock-free ring), and atomics for the meters and for each band's applied
gain, dynamic gain and detector level (the highest since the GUI's last
read, so a short peak is not lost between frames).

## Parameters

Band parameters are `b<n>_<suffix>`, n from 1 to 8 (`b1_freq`). The scheme,
and the order of every choice list, is part of the saved state.

| ID | Range | Default |
|---|---|---|
| `inGain`, `outGain` | -24 to +24 dB | 0 |
| `mix` | 0 to 100 % | 100 |
| `lookahead` | 0 to 10 ms | 0 (off) |
| `os` | Off, 2x, 4x | Off |
| `bypass` | bool | off |
| `on` | bool | off |
| `type` | Bell, Low shelf, High shelf, High-pass, Low-pass | Bell |
| `freq` | 20 Hz to 20 kHz, log | 50, 120, 300, 700, 1500, 3500, 7000, 14000 Hz |
| `q` | 0.1 to 18, log | 1 |
| `gain` | -24 to +24 dB | 0 |
| `slope` | 12, 24, 48 dB/oct | 12 |
| `dyn` | bool | off |
| `mode` | Compress, Expand, Upward compress, Upward expand | Compress |
| `thr` | -60 to 0 dBFS | -20 |
| `ratio` | 1:1 to 20:1, log, then inf | 2:1 |
| `knee` | 0 to 24 dB | 6 |
| `att` | 0.05 to 200 ms, log | 5 |
| `rel` | 5 to 2000 ms, log | 100 |
| `range` | 0 to 24 dB | 12 |
| `det` | Peak, RMS | RMS |
| `rmsw` | 1 to 300 ms, log | 10 |
| `blend` | 0 to 100 % (FF to FB) | 0 |
| `sc` | Internal, External | Internal |
| `dfilt` | Band-matched, Custom | Band-matched |
| `dfreq` | 20 Hz to 20 kHz, log | the band's default frequency |
| `dq` | 0.1 to 18, log | 1 |
| `listen` | bool | off |
| `chan` | Stereo, Left, Right, Mid, Side | Stereo |

The band count is `flyball::numBands` (`Source/dsp/DynamicEqEngine.h`).
Parameters, the GUI and the engine loop over it; only `defaultBandFreq` and
the eight band colours in `Theme.h` list per-band values, and both fall back
sensibly past eight. Raising the count is state-compatible.

## Threading and the GUI

- The display redraws at 30 Hz. Each frame it runs three
  `fxme::SpectrumAnalyzer`s over the input, output and sidechain taps
  (window 2048 / 4096 / 8192, exponential averaging off / 0.1 / 0.3 / 1 s,
  tilt 0 / 3 / 4.5 dB/oct around 1 kHz, optional peak hold falling at
  12 dB/s), then computes 320 log-spaced points of each enabled band's
  response from the parameters (static curve) and from the gain the audio
  thread last applied (live curve), plus each dynamic band's range zone. The
  responses use the same formulas as the DSP (`RegaliaMitraEq::magnitude`,
  `SvfPassCascade::magnitude`) at the working rate, oversampling included.
- The band panel polls at 15 Hz: what applies to the selected band (greying
  and hiding controls, so automation and preset loads show), and its meter.
- The global bar's meters poll at 30 Hz.
- Every edit from the display or the meter goes through
  `setValueNotifyingHost` inside a begin / end gesture (`ParamHelpers.h`), so
  it is recorded as automation like a knob turn.

## FxmeNet

Flyball is FxmeNet-aware (tier 2): a `fxme::net::NetBridge`, the processor's
last member, so FxmeNet can run its DSP in a source instance on a server while
the editor stays in a mirror instance in the DAW. Parameters travel by
themselves; everything else the editor reads is registered as telemetry in
`registerTelemetry()`:

| Channel | Kind | The editor reads |
|---|---|---|
| `in`, `out`, `sc` | tap | the three spectra (pushed into the mirror's taps) |
| `inRms1/2`, `outRms1/2` | value | the global meters' RMS |
| `inPeak1/2`, `outPeak1/2` | peak | their peaks |
| `b<n>_applied`, `b<n>_dyn` | scalar | the live curve, the ghost nodes, the band meter's gain |
| `b<n>_level` | peak | the band meter's detector level |
| `tapRate`, `channels`, `scUsed` | scalar | the analyzers' rate, mono / stereo, the sidechain spectrum |
| `alive` | value | 1 once a frame arrived (see below) |

The getters return the received values when `net.isMirror()`. Before the
first frame they return neutral ones: an empty `takePeak()` answers 0 dBFS,
which would draw full meters, so the peaks read the floor until `alive`
(stored as 1 on any non-mirror instance in `prepareToPlay`) has arrived.

Nothing else needs wiring. The view settings and the A/B slots live in the
mirror, whose state is the one the DAW saves; presets and A/B switching only
move parameters; the editor triggers nothing that is not a parameter (Listen
is one). So there is no `notifyStateChanged()` and no event.

To check it: `FxmeNetLoopback ~/.vst3/Flyball.vst3` (FxmeNet's
`Tools/Loopback`), whose mirror's spectra and meters must follow the source's.

## State and presets

- `getStateInformation` writes the APVTS state with a `version` attribute (1)
  and the editor's view settings as a `View` child. The view settings
  (spectrum window, averaging, tilt, hold, visible layers, EQ scale, selected
  band) are kept outside the APVTS state on purpose: in it, every click on a
  badge would mark the current preset as modified, and presets would carry
  them.
- Global presets: `fxme::PresetManager` on `FX-Mechanics/Flyball/Presets`,
  with the factory presets embedded from `Source/Assets/*.xml`. Before any
  preset loads, every parameter is reset to its default
  (`onBeforeLoad`), so a factory preset lists only the parameters that
  matter, and a preset saved by an older version loads predictably (APVTS
  would otherwise leave a missing parameter at its current value).
- Factory presets: Init, De-esser, Vocal Tamer, Bass Tightener, Kick Ducks
  Bass (external sidechain), Air Lift (upward compression on a high shelf),
  Gentle Mid Side, Resonance Expander. Starting points, not yet tuned by ear.
- A/B: `fxme::AbComparison`, owned by the processor; not saved with the
  session; reset when a session is loaded.
- No module (local) presets: a band preset would be a natural addition
  (`doc/todo.md`).

## The editor

Top to bottom: the FX-Mechanics top bar (logo, name, Flyball's icon, the
preset bar with its browser, the "?" switch, the info button); the global
bar; the display; the band panel (selector tabs, then Filter, Dynamics,
Detection and the meter). The splash (`Source/Assets/splash.jpg`, generated
art, with the fx-mechanics.com link) shows for 3 s once per instance, and
until clicked from the top bar's logo or icon.

`FxmeLookAndFeel` is set once on the editor, so every control and combo box
inherits it; its accent tints the drop-down menus and tooltips. Knobs are
`fxme::FxmeSlider` (right-click to type a value), toggles
`fxme::AccentToggle` bound with button attachments, and the editor owns one
`fxme::TextEntryFocusFixer`. All hover strings are in `Source/Tooltips.h`; the
"?" switch is machine-wide (`AppSettings.h`, `~/.config/FX-Mechanics/
Flyball.settings` on Linux).

## Departures from the specification

- **Shelves** are not the first-order allpass Regalia-Mitra form. They keep
  its principle (the gain is a scalar outside the recursion; cut and boost
  are exact mirrors; nothing clicks at 0 dB) but the shaping filter is a
  second-order SVF, because the specification also asks for a slope / Q
  control on shelves, which a first-order section does not have, and a
  third-order allpass would re-cross the band gain. A first-order (6 dB/oct)
  shelf option is in `doc/todo.md`.
- **Lookahead and blend**: the specification left a choice between a per-band
  rule and "the simpler alternative". The simpler one is implemented: a
  lookahead above 0 forces every band to feedforward, and the blend knob is
  greyed (with a tooltip saying why) rather than the lookahead knob being
  greyed per band.
- **Feedforward tap**: the input tap is the plugin's input (after the input
  gain, before the lookahead), not the band's own input in the series chain.
  This is what makes the lookahead work for every band (the chain itself is
  delayed). The difference is the effect of the earlier bands on this band's
  detector, which is small when bands do not overlap.
- **External sidechain with nothing connected**: the band falls back to its
  internal input rather than going silent (and the SC spectrum layer stays
  off).
- **Static gain smoothing**: the static gain has its own 20 ms ramp (see the
  bell above); the dynamic gain is smoothed by the ballistics only, as
  specified.
- **Hover read-out**: drawn by the display next to the node, not a system
  tooltip, so it can update live (the current dynamic gain) and never gets in
  the way of a drag.
