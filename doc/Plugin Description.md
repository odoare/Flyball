# Dynamic EQ: Plugin Description

## 1. Overview

A multi-band dynamic equalizer for JUCE (VST3 / AU / AAX / Standalone). Each band is a parametric filter whose gain can be static, dynamic, or both. Dynamic gain is driven by a per-band level detector with fully exposed detection options:

- Peak or RMS detection
- Feedforward or feedback topology, with a continuous blend between the two
- L/R or M/S processing, per band
- Internal or external sidechain

The interface is centered on a real-time spectrum display. The user drags the EQ bands directly on it, and the display shows the plugin's live action: the moving filter curve and the per-band gain change.

The filter structure is Regalia–Mitra (allpass-based). The band gain is a scalar outside the recursive part, so it can be modulated per sample without coefficient updates, zipper noise, or state discontinuities.

---

## 2. Signal Flow

```
Input ─► Input gain ─► [L/R ⇄ M/S encode, per band as needed]
      ─► Lookahead delay (main path only)
      ─► Band 1 ─► Band 2 ─► … ─► Band N   (series)
      ─► [M/S ⇄ L/R decode]
      ─► Output gain ─► Dry/Wet mix ─► Output

Each band:
  Detector input = blend(input tap, output tap)  or  external sidechain
                 ─► Detector filter (band-matched or custom)
                 ─► Level detection (Peak / RMS)
                 ─► Gain computer (threshold, ratio, knee, mode, range)
                 ─► Ballistics (attack / release, log domain)
                 ─► Dynamic gain (dB) + Static gain (dB) ─► G (linear) ─► filter
```

---

## 3. Bands

### 3.1 Count and types

- 8 bands (count defined by a single constant; a future change should touch nothing else).
- Each band can be enabled or bypassed independently.
- Band types:
  - **Bell**: dynamic-capable
  - **Low shelf / High shelf**: dynamic-capable, using the Regalia–Mitra shelving form
  - **High-pass / Low-pass**: static only, with selectable slope (12/24/48 dB/oct). The dynamic section is hidden for these types.

### 3.2 Filter parameters

| Parameter | Range | Notes |
|---|---|---|
| Frequency | 20 Hz – 20 kHz, log | |
| Q | 0.1 – 18, log | Shelves: slope/Q control |
| Static gain | −24 to +24 dB | Always applied; the dynamic gain adds to it |
| Type | see 3.1 | |
| Enable | on / off | |

### 3.3 Dynamic parameters (bell and shelf only)

| Parameter | Range | Notes |
|---|---|---|
| Dynamic enable | on / off | When off, the band is a plain static EQ |
| Mode | Compress (cut above), Expand (cut below), Upward compress (boost below), Upward expand (boost above) | The first two are the common cases; the UI should make them the obvious choices |
| Threshold | −60 to 0 dBFS | |
| Ratio | 1:1 – 20:1 (and ∞:1 for compress) | |
| Knee | 0 – 24 dB | Soft knee, quadratic |
| Attack | 0.05 – 200 ms, log | |
| Release | 5 – 2000 ms, log | |
| Range | 0 – 24 dB | Maximum dynamic gain change in the mode's direction. Hard clamp. |

### 3.4 Detection parameters (per band)

| Parameter | Options / Range | Notes |
|---|---|---|
| Detection | Peak / RMS | |
| RMS window | 1 – 300 ms | Active only in RMS mode |
| Detector blend | 0 – 100 % | 0 % = feedforward (input tap), 100 % = feedback (output tap). Continuous crossfade. |
| Sidechain source | Internal / External | External uses the plugin's sidechain bus |
| Detector filter | Band-matched / Custom | Band-matched follows the band's freq/Q. Custom has its own freq and Q. |
| Detector listen | on / off | Solos the filtered detector signal to the output for tuning |
| Channel mode | Stereo (linked), L, R, Mid, Side | Per band. Linked: detector uses max (peak) or mean power (RMS) of both channels; one gain is applied to both. |

---

## 4. DSP Requirements

### 4.1 Regalia–Mitra filter

- Bell: `y = 0.5·(1+G)·x + 0.5·(1−G)·A(x)`, where `A` is a second-order allpass that carries frequency and bandwidth.
- Shelves: the same principle with a first-order (or second-order for steeper slopes) allpass.
- **Cut/boost asymmetry.** In the basic structure, cut bandwidth narrows as G decreases. Use the Zölzer correction, in which the allpass bandwidth coefficient depends on whether the band is boosting or cutting, so cut and boost are symmetric. This coefficient is cheap to recompute per sample, but it must be smoothed. Switching between cut and boost (static boost with dynamic cut crossing 0 dB) must not click. Verify this explicitly with a test.
- Frequency/Q changes from the user or automation: smooth the allpass coefficients over ~20 ms. G is smoothed only by the detector ballistics, not by an additional parameter smoother.

### 4.2 Detector

- Ballistics run in the log (dB) domain on the gain-computer output (smooth the gain, not the level), with separate attack and release.
- Peak: rectified signal. RMS: one-pole power average with a configurable time constant.
- **Feedback tap.** The output tap is the band's own output passed through the detector filter. It is not the full-band sum, because out-of-band energy would otherwise dominate and cause pumping. The output tap comes from the previous sample (a one-sample loop delay is acceptable and necessary).
- **Blend.** The detector input is `(1−b)·inputTap + b·outputTap`, crossfaded before the detector filter and level detection.
- **Feedback with upward modes.** Upward compress and upward expand with blend > 0 form a positive-feedback loop. Range is a hard clamp on the dynamic gain and keeps this bounded. The UI shows a small warning indicator when an upward mode and blend > 50 % are combined.

### 4.3 Option interactions

| Situation | Behaviour |
|---|---|
| External sidechain selected | Blend is forced to 0 % and greyed out (no output tap to close the loop with) |
| Lookahead > 0 | Blend is forced to 0 % and greyed out (the input and output taps would be time-misaligned) |
| Blend > 0 | Lookahead control is greyed out for this band. Lookahead is global, so the UI must make clear which bands ignore it. |
| HP/LP band type | Dynamic and detection sections hidden |

Simpler alternative for the last two rows (to be decided during implementation): lookahead is global, and enabling it forces every band to feedforward.

### 4.4 Global parameters

- Input gain, output gain (−24 to +24 dB)
- Dry/wet mix (0 – 100 %), latency-compensated dry path
- Lookahead (0 – 10 ms). Reported to the host as latency.
- Oversampling: off / 2× / 4× (optional, for HF bands near Nyquist). Reported latency includes the filter delay.
- Global bypass (smooth crossfade)

### 4.5 General

- All parameters are automatable through `AudioProcessorValueTreeState`.
- No allocation, locks, or logging on the audio thread.
- Correct behaviour at all sample rates from 44.1 to 192 kHz. Time constants are sample-rate independent.
- Mono, stereo, and stereo + sidechain bus layouts. M/S options are disabled in mono.
- State save/restore and a basic preset system.

---

## 5. User Interface

### 5.1 Main display: spectrum and curves

A large real-time display on a log-frequency axis (20 Hz – 20 kHz) and a dB axis. It shows the following layers, back to front:

1. **Input spectrum**: faint filled area
2. **Output spectrum**: brighter line
3. **Sidechain spectrum**: optional, shown only when an external sidechain is active
4. **Static EQ curve**: the summed response with dynamic gain at 0
5. **Dynamic range zone**: for each dynamic band, a shaded area between its static gain and static gain ± range, showing how far the band can move
6. **Live EQ curve**: the actual instantaneous summed response, including current dynamic gains. This is the main "plugin action" visualization and is updated every frame.
7. **Band nodes**: one handle per band, drawn at the static position, with a secondary marker or ghost showing the live position. The two are linked by a short line while the band is moving.

Spectrum settings: FFT size (2048 / 4096 / 8192), smoothing/averaging time, slope tilt (0 / 3 / 4.5 dB/oct), and peak hold on/off. Each spectrum layer can be shown or hidden.

### 5.2 Mouse interaction on the display

| Action | Effect |
|---|---|
| Drag node | Frequency (horizontal) and static gain (vertical) |
| Shift + drag | Fine adjustment |
| Mouse wheel on node | Q |
| Alt/Option + vertical drag on node | Threshold |
| Double-click on empty area | Create (enable) a bell band at that frequency and gain |
| Double-click on node | Disable the band |
| Right-click on node | Context menu: type, mode, dynamic on/off, channel mode, detector listen, reset |
| Click node | Select band; the band panel below shows its parameters |
| Hover node | Tooltip with freq / gain / Q / current gain reduction |

Nodes are colour-coded per band. The channel mode is shown on the node (small L / R / M / S badge).

### 5.3 Band panel

The panel below the display shows all parameters of the selected band:

- Filter section: type, freq, Q, static gain
- Dynamic section: mode, threshold, ratio, knee, attack, release, range
- Detection section: peak/RMS, RMS window, blend (labelled "FF ↔ FB"), sidechain source, detector filter, listen, channel mode
- **Band meter**: detector level against a threshold marker (on the same dBFS scale as the threshold control), plus a gain-change meter. The threshold is set here, not on the spectrum. The spectrum's per-bin magnitude scale does not match the detector's band-filtered level, and overlaying them would be misleading.

### 5.4 Global bar

Input/output gain with meters, mix, lookahead, oversampling, bypass, preset selector, and A/B comparison.

### 5.5 Real-time display requirements

- Audio → GUI data goes through lock-free FIFOs (spectrum samples) and atomics (per-band current dynamic gain, detector level).
- Redraw at 30–60 fps on a timer. Curve computation (summed magnitude response at ~200–400 log-spaced points) runs on the GUI thread from the atomic gains and the parameter values.
- The live curve reflects the actual gain the audio thread applied, not a recomputation from parameters, so it shows ballistics faithfully.
- Resizable UI with a fixed aspect ratio or a sensible minimum size. HiDPI-correct.

---

## 6. Out of Scope (v1)

- Dynamic frequency (moving the band centre with level)
- Linear-phase mode
- Per-band external sidechain routing (v1 has a single sidechain bus, selectable per band)
- Auto-threshold / learn functions