# Changelog

All notable changes to Flyball. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow
[Semantic Versioning](https://semver.org/).

To release: rename `[Unreleased]` to `[X.Y.Z] - YYYY-MM-DD`, start a new empty
`[Unreleased]` above it, commit, then tag `vX.Y.Z`. The version comes from the
tag alone (`cmake/Version.cmake`). The release workflow publishes that section
as the release notes, and stops before building if the tag has no section
here (`.github/changelog-notes.sh`).

## [Unreleased]

## [0.1.1] - 2026-12-19

### Added

- **GUI size.** A gear in the top bar opens the settings: the size of the
  window and everything in it, 50 to 200 % in steps of 10. Saved for every
  instance; open windows follow at once.
- **Makefile** (Linux). `make` builds the plugins in Release; `make install`
  also copies them in: VST3 to `~/.vst3`, CLAP to `~/.clap`, the standalone
  app to `~/bin`. `make uninstall` removes them.

## [0.1.0] - 2026-12-15

First release of Flyball, a dynamic equalizer by FX-Mechanics. VST3, AU, CLAP
(id `com.fx-mechanics.Flyball`) and a standalone application, for Linux,
Windows and macOS (universal, 10.13 and later).

### Added

- **Eight bands in series**, each a bell, a low or high shelf, or a high- or
  low-pass (12, 24 or 48 dB/oct). Bells and shelves can be static, dynamic, or
  both: the dynamic gain adds to the static one.
- **Four dynamics modes**: compress, expand, upward compress and upward
  expand, with threshold, ratio (up to infinite), knee, attack, release and
  range.
- **A detector per band**: peak or RMS (with its window), a continuous blend
  from feedforward to feedback, a band-matched or custom detector filter,
  Listen to hear what the detector hears, and the plugin's input or an
  external sidechain.
- **Per-band stereo processing**: both channels linked, left or right alone,
  mid or side.
- **Zipper-free bands** (Regalia-Mitra sections): the gain moves on every
  sample without artefacts, and a cut is the exact mirror of a boost.
- **The spectrum display**: input, output and sidechain spectra, the static
  curve, each dynamic band's range and the live curve, with nodes to drag
  (frequency and gain), wheel (Q) and alt-drag (threshold), and display
  settings (FFT size, averaging, tilt, peak hold, layers, scale).
- **Global controls**: input and output gain with their meters, dry / wet
  (delay-compensated), lookahead up to 10 ms, 2x / 4x oversampling, bypass
  with a crossfade, and A/B comparison. Lookahead and oversampling latency is
  reported to the host.
- **Eight factory presets** (De-esser, Vocal Tamer, Bass Tightener, Kick Ducks
  Bass, Resonance Expander, Air Lift, Gentle Mid Side, Init) and user presets
  in `FX-Mechanics/Flyball/Presets`.
- **FxmeNet support.** Under [FxmeNet](https://github.com/odoare/FxmeNet), the
  processing runs on the server while the window stays in the DAW, spectra,
  meters and live curve included.
- Hover help on every control, switched by the "?" button, and a manual in
  the README.
- **Licence**: AGPL 3.0 or later, or commercial terms; the JUCE-free engine is
  under the LGPL 3.0 or later. `LICENSE.md` has the details.
