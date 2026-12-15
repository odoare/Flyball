# Flyball: AU validation on macOS

Instructions for whoever tests the Audio Unit build on a Mac, ideally before
it is used in Logic Pro. It takes a few minutes.

## Plugins to validate

| Product | AU type | Command |
|---|---|---|
| Flyball | audio effect (`aufx`) | `auval -v aufx FLYB FXME` |

Flyball is a stereo (or mono) effect with an optional sidechain input. It
accepts mono → mono and stereo → stereo; the sidechain can be off, mono or
stereo.

## How to run

1. Install `Flyball.component` in one of:
   - `~/Library/Audio/Plug-Ins/Components/` (for your user only), or
   - `/Library/Audio/Plug-Ins/Components/` (system-wide; this is where the
     `.pkg` installer puts it).
2. If it was downloaded through a browser, remove the quarantine flag, or the
   system will refuse to load it:
   ```sh
   xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/Components/Flyball.component
   ```
   (or the `~/Library/...` path if you installed it there).
3. Flush the AU cache, so that a stale validation result is not reused:
   ```sh
   killall -9 AudioComponentRegistrar
   ```
4. Run the validation in Terminal:
   ```sh
   auval -v aufx FLYB FXME
   ```

## What a passing run looks like

The output ends with:

```
AU VALIDATION SUCCEEDED.
```

and the command exits with code 0 (`echo $?` prints `0` right after it).

Then, in Logic Pro: open the Plug-in Manager, check that Flyball is listed
under FX-Mechanics as "successfully validated", put it on an audio track,
open its window, and check that the sidechain selector appears in the
plugin's header.

## What to send back on failure

- The full terminal output of `auval -v aufx FLYB FXME`, from the first line
  to the last (not only the error).
- Any matching crash report from `~/Library/Logs/DiagnosticReports/`: files
  whose names start with `auvaltool` or `auval`, dated at the time of the
  run. Also any `Logic Pro` report if Logic crashed while scanning.
- The macOS version: `sw_vers -productVersion`.
- The architecture: `uname -m` (`arm64` for Apple Silicon, `x86_64` for
  Intel).
- If Logic is involved: its version, and whether it runs natively or under
  Rosetta.

## If auval hangs

Wait about 60 seconds: some tests are slow, especially the ones that render
audio. If nothing moves after that:

1. Before stopping it, take a sample of the stuck process, from another
   Terminal window:
   ```sh
   sample auvaltool 10 -file ~/Desktop/auval-sample.txt
   ```
   or, in Activity Monitor, select `auvaltool`, then the "..." menu →
   "Sample Process" (or "Spindump"), and save the result.
2. Then stop auval with `Ctrl+C`.
3. Send the sample file together with the terminal output captured up to the
   hang.
