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
