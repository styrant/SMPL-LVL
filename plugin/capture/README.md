# smpl-capture

Plays test signals through a VST3 plug-in while stepping through the parameters you choose, renders offline, and writes sample-aligned FLAC plus measurements. It's built for making training data and for profiling dynamics and saturation.

## Running it

```
smpl-capture                        guided setup: pick an installed plug-in
smpl-capture "C:\...\Plugin.vst3"   guided setup for that plug-in
smpl-capture --job job.json         re-run a saved setup without questions
smpl-capture --list "Plugin.vst3"   print the plug-in's parameters
```

Options:
- `--npy`: also write float32 `.npy` copies of the audio.
- `--realtime`: tell the plug-in it is rendering in real time.
- `--yes`: accept every default.

The guided setup asks:

1. **What you're capturing:**
   1. Compression / dynamics
   2. Saturation / tone
   3. Other
2. **Which parameter is which.** You can type a parameter's number, part of its name, or `?` to list them all.
   - Compression: threshold (or the amount knob on one-knob compressors), ratio, attack, release, knee, mode or character (OPTO / FET / VCA / Fixed...), auto release, sidechain high-pass, makeup, auto gain and mix.
   - Saturation: drive or intensity, type or mode, tone or tilt, bias, quality or oversampling, mix, output and auto gain.
   - Other: a main control, up to three more controls, and a mode.

   Skipped controls stay where they are.
3. **Which values to capture for each control.** Press Enter to accept the suggestion. Otherwise:
   - `n=7` for 7 even steps
   - `-30 dB, -20, -10` in the plug-in's own units
   - `fixed -6` to hold the control at one value
   - `norm: 0, .5, 1` for normalised values
   - `all` or choice names, for switches
4. **Anything else to hold fixed,** e.g. `Level = 0`, to switch off sections you aren't capturing.
5. **How to step through the settings:**
   - every combination
   - a random selection
   - one control at a time, with the others held in the middle
6. **Optional extras:** slow sweeps of the main controls, a folder of vocal stems to include as real material, and the sample rates to render at.

The setup is saved as `job.json` in the output folder, so a capture can be repeated exactly.

## Test signals

**Every type** starts with 1 s of silence, which measures the plug-in's noise floor.

**Compression**
- 1 kHz level staircase from −60 to 0 dBFS in 2 dB steps (the static curve), then back down in 6 dB steps.
- Level steps from −40 dBFS up to −24, −12 and 0 dBFS and back down (attack and release).
- Staircases at 100 Hz and 5 kHz (the detector's frequency dependence).
- Noise bursts (program-dependent release).
- Kick-like transients.
- Pink noise at three levels.

**Saturation / tone**
- Tones at 100 Hz, 300 Hz, 1 kHz and 3 kHz, at seven levels each (harmonics 2–10, THD, even/odd balance).
- Tones at 7, 11 and 15 kHz (aliasing).
- Log sweeps at −24 and −6 dBFS (frequency response by level), each preceded by noise at the same level so slow stages settle.
- SMPTE and CCIF two-tone signals (intermodulation).
- Pink noise at three levels.
- Transients and a level step.

**Other**
- A level staircase, tones, sweeps, pink noise, a level step, a two-tone signal and transients.

**Stems:** files from the stems folder are appended. Each file is assigned to train, val or test as a whole, so the same audio never appears in two sets.

## Output

| file | contents |
|---|---|
| `input.flac` | the test signal (mono). Every take is aligned to it sample for sample (the plug-in's latency is removed). |
| `takes/take_NNNN.flac` | the output for one parameter setting |
| `takes/sweep_<role>.flac`, `_input.flac`, `_param.npy` | output while one control moves slowly over program material, with its value at every sample |
| `takes.jsonl` | one row per take. **Parameters:** the values in normalised and display form, and the train/val/test split. **Alignment and file:** latency and FLAC gain. **Level:** peak, LUFS in and out, best-fit gain and null residual. **Stereo:** the difference between channels. |
| `segments.jsonl` | one row per take and test segment: what was played (kind, frequency, level, position) and what was measured (see below) |
| `env/<take>_gain.npy` | gain over time: output minus input level in dB, every 1 ms |
| `manifest.json` | **Plug-in:** name, version, file hash and every parameter's held value. **Host settings:** sample rate, block size, latency and render mode. **Capture:** the segment layout, the determinism check and any warnings. |
| `report.html` | plots (static curve, THD against level, frequency response), a table of the takes and the checks |

Measurements per segment, depending on its kind:
- **Every segment:** RMS in and out, gain, crest factor, peak and DC offset.
- **Static curve and tones:** output level, harmonics 2–10 relative to the fundamental, THD, even/odd ratio, and non-harmonic energy (aliasing and noise).
- **Level steps:** gain before, during and after the step; attack and release times (to 90%, and 10–90%); overshoot; and a flag for a release that hadn't finished.
- **Sweeps and noise:** response in ⅓-octave bands.
- **Two-tone signals:** IMD %, or CCIF d2 and d3.
- **Transients:** peak gain and body gain.

## Checks

- **Determinism:** the first setting is rendered twice and compared, to catch plug-ins that add noise or random modulation.
- **Clipping:** a take that would clip in FLAC is scaled down and the scaling is recorded (`flac_gain_db`).
- **Latency:** a warning if the latency changes between settings.
- **NaN and infinite values** in the output.

**Licensing:** some commercial plug-ins' licence terms forbid capturing or modelling them, so check before training on a capture.
