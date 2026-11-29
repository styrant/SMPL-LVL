# Reference leveller: measured behaviour (25 / 50 / 100 %)

Source: 40 s raw vocal (44.1 kHz, mono-in-stereo) vs. three renders (48 kHz). Raw was resampled to 48 kHz; the renders are sample-aligned (lag 0).

| | 25 % | 50 % | 100 % |
|---|---|---|---|
| Median gain on singing | +1.8 dB | +3.7 dB | +7.4 dB |
| Phrase-level range, 0.5 s windows (in 11.1 dB) | 10.1 | 9.2 | 7.1 |
| Phrase-level range, 2 s windows (in 6.6 dB) | 6.1 | 5.7 | 5.2 |
| Gain on silence | −0.6 dB | −1.3 dB | −2.5 dB |
| Static tone change (60 Hz / 8 kHz vs 1 kHz) | +0.4 / +0.4 | +0.8 / +0.8 | +1.7 / +1.6 |

## Interpretation
1. **The percentage scales the gain curve in dB.** The gain grows in step with the setting (25→50→100 % gives 1.8→3.7→7.4 dB). That rules out a wet/dry blend: a 25 % blend of a +7.4 dB signal would add only about +0.7 dB.
2. **It is broadband.** All four bands (80 Hz–12 kHz) get the same gain moment to moment, within 0.2–0.5 dB. It does not reshape the tone dynamically.
3. **There is a small fixed tilt.** Lows and highs rise relative to 1 kHz (about ±1.7 dB at 100 %), which moves a mid-heavy vocal toward a pink-like balance. It may come from the band weighting used for detection.
4. **Most of the levelling is phrase-level.** The 0.5 s spread shrinks from 11.1 to 7.1 dB at 100 %, but 10–50 ms detail is almost unchanged (19.7 → 17.9 dB). So it doesn't squash transients, which matches the "doesn't sausage" claim.
5. **Makeup gain is roughly +7 dB at 100 %.** It brought this vocal's median from about −28 to −20 dB RMS. A render of the clip 6 dB quieter would show whether that is a fixed target or a fixed boost.
6. **Silence is pulled down slightly rather than boosted.** That suggests a gate or downward expander.
7. **There is no lookahead.** The gain lines up best with the input level at the same moment (0 ms offset).

## −6 dB input test (100 %)
Feeding the same vocal 6 dB quieter dropped the output by only **3.2 dB** (median −20.0 → −23.1 dB RMS). The gain rose from +7.3 to +10.0 dB.

- **It is neither a fixed boost nor a hard target.** It closes about half the distance to a fixed reference level. That works like roughly 2:1 levelling toward a fixed absolute target.
- **Estimated target: about −12 dB RMS** (in 50 ms windows). Solving `out = T + (in − T)/2` gives T ≈ −12 for both input levels (−28 → −20 and −34 → −23). In this model the pink-noise reference sits at that level.
- **Loud phrases hold their level best** (−1.6 dB diff); the quietest material drops most (−4.7 to −5.8 dB). This fits a fixed-level gate or expander that is stricter on quiet input.
- **Peaks** were −4.0 dB at normal input and −6.0 dB at −6 dB input.

## Proposed SMPL-LVL defaults
- Amount 0–100 %, scaling the dB gain curve.
- Fixed target −12 dB RMS, ratio 2:1 on phrase-level loudness (around 300 ms to 1 s), up to about +12 dB of boost.
- Fixed gate near −45 dBFS input with gentle downward expansion.
- A fixed, light pink-tilt EQ (about ±1.7 dB at 100 %, scaled by Amount).
