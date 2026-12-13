# Dynette

A multi-band dynamic equalizer, by FX-Mechanics. VST3, AU and standalone.

Dynette has eight bands, each a bell, a shelf or a high- / low-pass, whose
gain can be static, dynamic, or both. Every band has its own level detector,
with all its options in view: peak or RMS, a continuous blend from
feedforward to feedback, both channels linked or left, right, mid or side
alone, and the plugin's input or an external sidechain.

The bands are Regalia-Mitra sections: the gain sits outside the filter's
recursion, so it can move on every sample without zipper noise, and a cut is
the exact mirror of a boost of the same size. See
[doc/architecture.md](doc/architecture.md) for the design.

## Using it

The spectrum is the main view. It shows the input (filled) and output
(line) spectra, the static EQ curve, how far each dynamic band can move, and
the live curve, which follows what the bands are actually doing.

- Drag a node to set its frequency and gain; shift + drag for fine moves.
- Mouse wheel on a node: Q. Alt + vertical drag on a node: threshold.
- Double-click on empty space to add a bell band there; double-click a node
  to switch its band off. Right-click a node for its menu.
- Click a node (or a tab under the spectrum) to edit its band below: filter,
  dynamics, detection, and a meter showing the detector's level against the
  threshold (which can be dragged there). Each tab has two dots: the one
  marked D switches the band's dynamics, the other the band itself.

The lookahead and the oversampling add latency, which Dynette reports to the
host; the dry signal is delayed to match, so the mix and the bypass stay
aligned.

## Installing

### macOS

Dynette is free software and is not signed with an Apple Developer ID.
macOS marks anything downloaded through a browser as untrusted, and the DAW
then skips the plugin silently during its scan. After installing, run the
lines matching what you installed:

```sh
xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/Dynette.vst3
xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/Components/Dynette.component
```

then rescan. If macOS refuses to open the `.pkg` installer, right-click it and
choose Open. The build supports macOS 10.13 and later, Intel and Apple
Silicon.

### Linux and Windows

Copy `Dynette.vst3` to your VST3 folder (`~/.vst3` on Linux,
`C:\Program Files\Common Files\VST3` on Windows) and rescan.

## Building

JUCE and FxmeTools are used from sibling clones (`../JUCE`, `../FxmeTools`)
when they exist; otherwise CMake fetches the commits pinned in
`cmake/Dependencies.cmake` into `build/_deps`. The configure output says which
one each dependency came from. Pass `-DFXME_USE_SIBLINGS=OFF` to build from
the pins alone, as CI and releases do.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target Dynette_VST3 -j2
```

The engine has offline tests that need no JUCE:
`cmake -S . -B build -DDYNETTE_BUILD_TESTS=ON`, then build and run
`DynetteEngineTests`.

## Licence

(c) 2026 Olivier Doaré. The plugin sources carry `LGPL-3.0-or-later`; the
FxmeTools module (JUCE side) is dual-licensed AGPL-3.0 / commercial, like
JUCE itself (see FxmeTools' `LICENSE.md`).
