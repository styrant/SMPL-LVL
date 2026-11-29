# One-knob compressor reference: measured behaviour

Renders at settings 5, 10, 20 and 36 of `comp_test.wav` (mono) and `comp_test_stereo.wav` (48 kHz, 24-bit).
Scripts: `make_comp_test.py`, `analyze_comp.py`, `fit_comp.py`, `fit_comp_timing.py`.

## Measured
- **No delay.** The sync click comes out at the same sample. There's no lookahead.
- **Start-up glitch in the reference renders.** 12 full-scale spikes appear in the first 3 ms of every render, before the test audio, and are ignored. They come from the reference compressor or the DAW, not from the test file.
- **The setting is roughly "dB of drive / makeup".** Low-level gain ≈ setting: +4.9, +9.8, +19.6 and +33.8 dB.
- **Output peaks approach but never exceed 0 dBFS.** At −4 dB RMS sine they reach −0.66 dBFS (setting 5) to −0.10 (36). It's a smooth ceiling, not clipping.
- **Peak-sensing.** At the same RMS level a square wave and a sine get the same gain, while pink noise and a pulse train get far less. Detection is flat from 50 Hz to 10 kHz.
- **Instant attack** (under 1 ms) at every step size.
- **Two-stage, program-dependent release.** About 10 ms after a 20 ms hit; after holds of 0.5 s or more, slow (about 1 s to recover fully).
- **Fully linked stereo.** Both channels get the same gain, driven by the louder channel; one-sided signals are compressed as hard as two-sided ones.
- **No static saturation.** 1 kHz harmonic distortion equals the input's 24-bit floor at every level and setting. At 60 Hz there are odd harmonics (H3 −37 to −59 dB) from fast-release gain ripple (about 0.4 dB per cycle at setting 5), strongest at low settings where the slow stage holds the gain less.

## Fitted model (used in SmplLvlDSP.h)
- Drive D = setting → linked sample-peak detector → soft-knee curve: T = −1.62 dBFS, ratio 35.5:1, knee 40.85 dB. In effect it's a very wide knee ending in near-limiting below 0 dBFS. Built-in makeup is +D.
- **Release:** fast 11.5 ms; a slow stage charges toward the fast envelope with a 550 ms time constant and releases with 235 ms; the detector is the maximum of the two.
- **Error vs the renders:** under 1 dB RMS on the timing sections and within about 1 dB on sine tones. Pink noise at high settings is under-compressed by up to about 3 dB; refining the peak detector is a to-do.

## SMPL-LVL additions
- **Auto gain** (default on) removes the net gain at a −12 dBFS-peak reference level for the current setting. It's fixed per setting (no tracking, so no pumping). On a levelled vocal, loudness stays within about 1 dB from setting 5 to 36.
- **Comp = 0** turns the module off.
