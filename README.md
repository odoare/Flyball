# Flyball

A multi-band dynamic equalizer, by FX-Mechanics. VST3, AU, CLAP and standalone.

![Flyball](doc/screen.png)

Flyball has eight bands, each a bell, a shelf or a high- / low-pass, whose
gain can be static, dynamic, or both. Every band has its own level detector,
with all its options in view: peak or RMS, a continuous blend from
feedforward to feedback, both channels linked or left, right, mid or side
alone, and the plugin's input or an external sidechain.

## How a dynamic EQ works

An ordinary (static) equalizer applies the gain you set, all the time. If a
voice sounds boxy at 300 Hz only on its loud notes, a static cut fixes those
notes and thins out all the others.

A compressor reacts to level, but it turns the whole signal down, whatever
frequency caused the problem.

A dynamic EQ does both jobs at once: each band is an EQ band whose **gain
moves with the level of the signal in that band's frequency range**. The
300 Hz cut appears when 300 Hz gets loud and disappears when it calms down.
The rest of the spectrum is left alone.

Each dynamic band has two parts:

```
                 +--> detector filter --> level --> curve --> attack/release --+
                 |                                                             |
  input ---------+------------------------> EQ filter <---- dynamic gain ------+
                                                |
                                                v
                                              output
```

- The **EQ filter** is what you hear: a bell or a shelf at a given frequency
  and Q.
- The **detector** listens to a filtered copy of the signal, measures its
  level, and decides how much gain to add to the filter's static gain.

The detector's settings read like a compressor's:

- **Threshold**: the level where the band starts to react.
- **Ratio**: how strongly the gain follows the level past the threshold. With
  a 2:1 compression, a signal 6 dB over the threshold gives a 3 dB cut.
- **Knee**: how gradually the reaction sets in around the threshold.
- **Attack** and **release**: how fast the gain moves away from 0 dB, and how
  fast it comes back.
- **Range**: the largest gain change allowed, however loud or quiet the
  signal gets.

Four modes combine the direction of the gain with the side of the threshold
that triggers it:

| Mode | Acts when the band is | Gain | Typical use |
|---|---|---|---|
| Compress | above the threshold | cut | taming resonances, sibilance, boom |
| Expand | below the threshold | cut | pushing down ringing or noise between notes |
| Upward compress | below the threshold | boost | bringing up quiet detail or air |
| Upward expand | above the threshold | boost | giving more punch to hits and accents |

## What is specific to Flyball

- **Eight bands in series.** Each can be a bell, a low or high shelf, or a
  static high-pass or low-pass (12, 24 or 48 dB/oct). Bells and shelves can
  be static, dynamic, or both: the static gain is always applied and the
  dynamic gain adds to it.
- **Detectors hear the plugin's input.** A band's detector does not hear what
  the bands before it have done, so changing one band does not change how
  another one reacts. The input gain is applied first, so it does move every
  band relative to its threshold.
- **Feedforward, feedback, or anything between.** The *FF <-> FB* control
  blends what the detector hears, from the plugin's input (feedforward) to the
  band's own output (feedback). Feedforward is precise and predictable.
  Feedback reacts to the result of its own cut, which usually sounds gentler
  and more self-regulating. In the upward modes, feedback is a positive loop:
  the Range keeps it bounded, and Flyball shows a warning above 50 %.
- **Zipper-free filters.** The bands are Regalia-Mitra sections: the gain sits
  outside the filter's recursion, so it can change on every sample without
  artefacts. A cut is the exact mirror of a boost of the same size.
- **Per-band stereo processing.** A band can act on both channels linked, on
  left or right alone, or on the mid or side signal.
- **External sidechain**, chosen band by band, so another track can drive
  some bands while the others follow the plugin's input.

See [doc/architecture.md](doc/architecture.md) for the design.

## Manual

Flyball works on mono and stereo tracks. The window has the spectrum in the
middle, the global controls in a column on its right, and the selected band's
controls underneath.

### Quick start

1. Play your material and double-click the spectrum where you hear the
   problem. A bell band appears there.
2. Turn the mouse wheel over its node to set the width (Q).
3. Click the band's **D** dot to make it dynamic, and pick a mode.
4. Drag the threshold on the band's meter until the gain moves only when you
   want it to.
5. Set Range to limit how far it can go, then adjust Attack and Release.

To find the right frequency, switch on **Listen** in the Detection section:
you then hear only what the detector hears.

### The spectrum

It shows the input spectrum (filled), the output spectrum (line), the
sidechain spectrum when in use, and three curves: the static EQ (grey), how
far each dynamic band can move (shaded), and the live curve (bright), which
is the gain applied right now. A ghost node shows where a moving band
currently is.

| Gesture | Effect |
|---|---|
| Drag a node | frequency (left / right) and static gain (up / down) |
| Shift + drag | fine adjustment |
| Mouse wheel on a node | Q |
| Alt + vertical drag on a node | threshold |
| Double-click empty space | new bell band (if one of the eight is free) |
| Double-click a node | switch the band off |
| Right-click a node | menu: type, mode, channels, dynamic, listen, reset, off |
| Click a node | show that band underneath |

The badges at the bottom change the display only, not the sound:

| Badge | Choices |
|---|---|
| FFT | 2048, 4096 or 8192 points (finer in frequency, slower to react) |
| Avg | off, 0.1, 0.3 or 1 s of averaging |
| Tilt | 0, 3 or 4.5 dB/oct, to flatten the look of natural material |
| Hold | keeps the peaks, falling slowly |
| In, Out, SC | which spectra are drawn |
| ±12 / 24 / 36 dB | vertical scale of the EQ curves |

### Band tabs

One tab per band. The dot on the right switches the band on and off; the dot
marked **D** switches its dynamics (high-pass and low-pass bands have none).
Click anywhere else on the tab to edit the band.

### Filter

| Control | Range | Meaning |
|---|---|---|
| Type | Bell, Low shelf, High shelf, High-pass, Low-pass | shape of the band |
| Freq | 20 Hz - 20 kHz | centre of a bell, corner of a shelf or pass filter |
| Q | 0.1 - 18 | width of a bell; slope and resonance of a shelf or pass filter (0.71 is flat) |
| Gain | ±24 dB | static gain (bell and shelves) |
| Slope | 12, 24, 48 dB/oct | steepness (high-pass and low-pass only) |

### Dynamics

| Control | Range | Default |
|---|---|---|
| Mode | Compress, Expand, Upward compress, Upward expand | Compress |
| Threshold | -60 to 0 dBFS | -20 dBFS |
| Ratio | 1:1 to 20:1, then ∞:1 | 2:1 |
| Knee | 0 - 24 dB | 6 dB |
| Attack | 0.05 - 200 ms | 5 ms |
| Release | 5 ms - 2 s | 100 ms |
| Range | 0 - 24 dB | 12 dB |

The threshold applies to the level of the **filtered** detector signal, which
is not the level you read on the spectrum. Set it with the band's meter.

### Detection

| Control | Meaning |
|---|---|
| Peak / RMS | Peak follows every sample, for transients. RMS (default) averages the power, closer to perceived loudness. |
| RMS window | averaging time, 1 - 300 ms (default 10 ms) |
| FF <-> FB | 0 % is feedforward (default), 100 % feedback |
| Internal / External | what drives the detector: the plugin's input or the sidechain |
| Band-matched / Custom | Band-matched follows the band: a band-pass for a bell, a low-pass or high-pass for a shelf. Custom is a band-pass with its own frequency and Q, to react to one region and act on another. |
| Listen | hear the filtered detector signal in place of the output |
| Channels | Stereo (linked), Left, Right, Mid or Side: what the band hears and acts on |

The FF <-> FB control is forced to feedforward while the lookahead is on or
when the band uses the external sidechain.

To use a sidechain, route a track to Flyball's sidechain input in your host,
then choose **External** in each band that should follow it.

### Meter

The left bar is the detector's level, with the threshold as a line you can
drag. The right bar is the gain the band is adding or removing.

### Global controls

| Control | Range | Meaning |
|---|---|---|
| Input | ±24 dB | gain before the bands and their detectors |
| Output | ±24 dB | gain after the bands |
| Meters | | RMS level with the peak held for a second, after the input gain and at the output |
| Mix | 0 - 100 % | dry / wet. The dry signal is the untouched input, so Input and Output only affect the wet part. |
| Lookahead | Off, up to 10 ms | the detectors see the signal before the bands act, so fast attacks catch transients |
| Oversampling | Off, 2x, 4x | keeps the curves accurate near the top of the spectrum, at a CPU cost |
| Bypass | | short crossfade to the untouched input |
| Compare | A, B, A>B | two sets of settings; the third button copies the current one to the other |

Flyball works with FxmeNet: its processing can run on a server on the local
network while its window stays in the DAW, spectra and meters included.

Lookahead and oversampling add latency. Flyball reports it to the host and
delays the dry signal to match, so Mix and Bypass stay aligned.

Right-click a knob to type a value. The **?** button in the top bar turns the
hover help on and off.

### Factory presets

| Preset | What it does |
|---|---|
| Init | all bands off |
| De-esser | fast compression of a bell at 6.5 kHz |
| Vocal Tamer | 80 Hz high-pass, compression at 320 Hz and 3.2 kHz, a little static air |
| Bass Tightener | 30 Hz high-pass and a compressed low shelf at 110 Hz |
| Kick Ducks Bass | a 70 Hz bell driven by the external sidechain (send the kick there) |
| Resonance Expander | a narrow bell at 900 Hz that cuts when the band is quiet |
| Air Lift | upward compression of a high shelf at 10 kHz |
| Gentle Mid Side | side high-pass at 120 Hz, mid compression at 250 Hz, side lift at 6 kHz |

Thresholds depend on the level of your material, so expect to adjust them
after loading a preset. Presets are chosen and saved from the bar at the top
of the window.

## Installing

### macOS

Flyball is free software and is not signed with an Apple Developer ID.
macOS marks anything downloaded through a browser as untrusted, and the DAW
then skips the plugin silently during its scan. After installing, run the
lines matching what you installed:

```sh
xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/Flyball.vst3
xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/Components/Flyball.component
xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/CLAP/Flyball.clap
```

then rescan. If macOS refuses to open the `.pkg` installer, right-click it and
choose Open. The build supports macOS 10.13 and later, Intel and Apple
Silicon.

### Linux and Windows

Copy `Flyball.vst3` to your VST3 folder (`~/.vst3` on Linux,
`C:\Program Files\Common Files\VST3` on Windows) and rescan. For hosts that
load CLAP, copy `Flyball.clap` to the CLAP folder instead (`~/.clap` on Linux,
`C:\Program Files\Common Files\CLAP` on Windows).

## Building

On Linux, `make` builds the plugins (Release, in `build/`) and `make install`
copies them in: VST3 to `~/.vst3`, CLAP to `~/.clap`, the standalone app to `~/bin`. `make uninstall`
removes them. The rest of this section is the plain CMake build that the
Makefile wraps.

JUCE, FxmeTools and clap-juce-extensions are used from sibling clones
(`../JUCE`, `../FxmeTools`, `../clap-juce-extensions`) when they exist; otherwise CMake fetches the commits pinned in
`cmake/Dependencies.cmake` into `build/_deps`. The configure output says which
one each dependency came from. Pass `-DFXME_USE_SIBLINGS=OFF` to build from
the pins alone, as CI and releases do.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target Flyball_VST3 -j2
cmake --build build --target Flyball_CLAP -j2
```

The CLAP id is `com.fx-mechanics.Flyball`.

The engine has offline tests that need no JUCE:
`cmake -S . -B build -DFLYBALL_BUILD_TESTS=ON`, then build and run
`FlyballEngineTests`.

### Versions and releases

The version comes from the latest `vX.Y.Z` git tag, nowhere else
(`cmake/Version.cmake`): the window shows `0.1.0` on the tag,
`0.1.0-3-gabc1234` three commits after it, and `0.0.0-dev` before any tag.
Changes are recorded in [CHANGELOG.md](CHANGELOG.md), whose header says how
to cut a release; the tag's section becomes the GitHub release notes.

## Licence

(c) 2026 Olivier Doaré. The plugin is under the AGPL 3.0 or later, or
commercial terms from the author; its JUCE-free engine (`Source/dsp`) and the
tests are under the LGPL 3.0 or later. See [LICENSE.md](LICENSE.md).

![Flyball splash screen](Source/Assets/splash.jpg)
