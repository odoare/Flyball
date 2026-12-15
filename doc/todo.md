# Flyball: to do

Known, scoped work. Each item gives its priority and where the code lives.
Done items move to `doc/done.md` with their numbers, so references stay valid.

Items touching `../FxmeTools` are edits to the shared library: keep its API
backward-compatible, add a core test for DSP, and record anything a consumer
can observe in `../FxmeTools/doc/api-changes.md`.

**Parameters and saved state.** Flyball has not been released, so the state is
version 1 and nothing needs migrating yet. Parameter IDs and the order of the
choice lists are part of the state from the first release on. Factory presets
only list the parameters that matter (the rest load at their defaults), so
adding a parameter does not require re-saving them.

## First build and checks

1. **First build and host test** (high). Build the VST3 and the standalone,
   run `FlyballEngineTests` (`-DFLYBALL_BUILD_TESTS=ON`), then check in a
   host: the curves follow the nodes, the live curve and the ghost nodes move
   with the ballistics, a gain crossing 0 dB does not click, the reported
   latency matches (lookahead, oversampling), bypass and mix are aligned, A/B,
   presets, session save / restore, mono and stereo layouts, a sidechain.
   Only the core and engine tests and a syntax-only compile have run so far.
2. **AU and Logic** (high, before a release). The `au-logic-audit` was run
   on 2026-12-14 (nothing blocking; the render path now tolerates a render
   before `prepareToPlay`). Still to do on a Mac: `auval -v aufx FLYB FXME`
   and the Logic checks, following `doc/readme_au_tester.md`.
3. **Tune the factory presets by ear** (medium). `Source/Assets/*.xml`. They
   are starting points written from the parameter values, not from listening.

## DSP

4. **Crossfade a band's type and channel-mode changes** (medium,
   `Source/dsp/DynamicEqBand.h`). Both reset the band's filter state, which
   can click when changed while audio plays. A short crossfade between the
   old and the new configuration, as the enable switch already does.
5. **First-order (6 dB/oct) shelves** (low, FxmeTools
   `core/FxmeTools/dsp/RegaliaMitraEq.h`). The exact first-order
   Regalia-Mitra / Zolzer shelf the specification mentions, as a slope option
   beside the current second-order SVF shelf (see "Departures" in
   `architecture.md`). Needs a shelf slope parameter, at the tail of a list.
6. **Per-band lookahead rule** (low). The specification's other option: keep
   feedback available on bands whose blend is above 0 by having them ignore
   the lookahead, and grey the lookahead per band in the GUI. Only worth it if
   the global rule turns out to be limiting in use.
7. **Linear-phase oversampling filters** (low, `PluginProcessor.cpp`). The
   polyphase IIR half-band filters have little latency but some phase shift
   near Nyquist; JUCE's FIR equiripple option would trade latency for linear
   phase. A choice, or a quality setting.
8. **Promote `DynamicEqBand` to FxmeTools core** (low, only when a second
   plugin needs it). It is JUCE-free already; it would need its parameter
   struct made generic (channel domain and detector options are general).

## GUI

9. **Band presets** (medium). A band's settings (everything but its on
   switch and perhaps its frequency) as module presets
   (`fxme::ModulePresetLibrary` + `ModulePresetTarget` on the `b<n>_` prefix,
   module "DynamicEqBand"), with a preset bar in the band panel. Also gives a
   "copy band" for free.
10. **Undo** (medium). An `UndoManager` on the APVTS, with ctrl+Z / ctrl+Y in
    the editor; node drags are already wrapped in gestures.
11. **Keyboard on the display** (low). Delete switches the selected band off,
    arrows nudge its frequency and gain.
12. **Sidechain status in the band panel** (low, `BandPanel.cpp`). When a band
    selects External and no sidechain is connected it silently falls back to
    its input; say so next to the combo.
13. **Feedback warning on the node** (low, `EqDisplay.cpp`). The upward-mode
    feedback warning is shown in the band panel only.
14. **Cache the band responses** (low, `EqDisplay.cpp`). Every frame
    recomputes up to 4 x 320 responses per band; the static and range curves
    only change with the parameters and could be cached with a hash of them.
15. **Delta / band solo** (low). Hear what a band removes or adds (output
    minus its input), besides the existing detector listen.
