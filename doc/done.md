# Flyball: done

Items from `doc/todo.md` that have been implemented, moved here with their
original numbers so references between the two files stay valid. Newest first.
Work that was never a todo item has no number.

## GUI size (2026-12-18; not built or tried yet)

A gear in the top bar (`fxme::GuiScaleGearButton`, between the "?" and the
info button) opens a small settings callout with the GUI size, 50 to 200 %:
the whole window and everything in it, saved machine-wide in Flyball.settings
(`guiScale`) and applied at once to every open window. The editor derives from
`fxme::ScalableEditor` (FxmeTools, `components/ScalableEditor.h`); the layout
code is unchanged.

## CLAP format (2026-12-14)

`Flyball_CLAP` through clap-juce-extensions (pinned at `7adee3a`, sibling
`../clap-juce-extensions`), added by `fxmetools_add_clap()` with the id
`com.fx-mechanics.Flyball` and the features `audio-effect equalizer
compressor stereo`. The release workflow packages it on every platform,
checks its universal slices and signs it on macOS, and installs it from the
`.pkg`.

## Version from the tag, CHANGELOG.md (2026-12-13)

The FX-Mechanics release convention: the version comes from the git tag
(`cmake/Version.cmake`, before `project()`; `FlyballVersion.h` generated for
the top bar; `version.txt` for the workflow), `CHANGELOG.md` in the Keep a
Changelog format, and the release workflow reworked like ModalDish's: a
changelog job first, `fetch-depth: 0`, the version checked against the tag,
versioned archive names, the engine tests run on Linux, `macos-15`, and the
release notes taken from the changelog (`.github/changelog-notes.sh`).

## FxmeNet-aware (2026-12-13)

A `fxme::net::NetBridge` and telemetry for everything the editor reads that is
not a parameter: the three spectrum taps, the global meters, each band's
applied and dynamic gain and detector level, the tap rate, the channel count
and whether the sidechain is in use. The getters read the telemetry in a
mirror. See `doc/architecture.md`, "FxmeNet".

## First implementation (2026-10-05)

The plugin described in `doc/Plugin Description.md`, built on the
FX-Mechanics shell (Dede is the reference for it): `fxme::TopBar` with the
preset bar and its browser, the icon and the splash with the fx-mechanics.com
link, `Tooltips.h` and the machine-wide "?" switch, `FxmeLookAndFeel` set on
the editor, `FxmeSlider` knobs, one `TextEntryFocusFixer`, the doc triplet, and
the release workflow (Linux, Windows, macOS universal with a verification step
that fails on a missing slice).

- **DSP**: eight bands in series (bell, low / high shelf, high / low pass),
  Regalia-Mitra sections with the cut correction, per-band detector (peak /
  RMS, FF to FB blend, band-matched or custom detector filter, stereo / L / R /
  M / S, internal or external sidechain, listen), four dynamics modes with
  knee and range, log-domain ballistics; lookahead (forcing every band to
  feedforward), 2x / 4x oversampling, latency reporting, delay-compensated
  dry / wet, bypass crossfade, input and output gain.
- **GUI**: the spectrum display with every layer of the specification (input,
  output, sidechain spectra; static curve; range zones; live curve; nodes with
  live ghosts and channel badges), all the mouse gestures of section 5.2, the
  spectrum settings (window, averaging, tilt, peak hold, layers, EQ scale) as
  badges; the band panel with its meter (threshold draggable on it); the
  global bar with meters and A/B.
- **Presets**: eight factory presets, partial (every preset load resets the
  parameters to their defaults first).
- **New in FxmeTools** (see its `doc/api-changes.md`): in core,
  `RegaliaMitraEq.h`, `TptSvf.h` (with `SvfPassCascade`) and
  `DynamicGainComputer.h`, with `core/tests/CoreDynamicEqTests.cpp`; in the
  module, `DynamicsMeter`, `StereoLevelMeter`, `AbComparison` and
  `AbCompareBar`.

Checked: the FxmeTools core suite (16 programs, including the new one, 42
checks: the cut / boost mirrors, the 0 dB crossing click test, the gain
computer, the ballistics at 44.1 and 192 kHz), Flyball's engine tests (9
checks against closed-form values), the CMake configure, and a syntax-only
compile of every plugin source with JUCE's recommended warnings. Not yet
built or run in a host: `doc/todo.md` item 1.
