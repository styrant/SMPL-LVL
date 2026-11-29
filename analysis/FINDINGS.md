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

---
# Test-signal results (0 / 50 / 100 %)
These supersede the vocal-based estimates above (`analyze_test.py`, `make_test_signal.py`).

- **0 % is an exact bypass.** The output nulls against the input to −175 dB, with no latency and no EQ.
- **The gain is one broadband gain.** The small "tilt" in the vocal analysis was a side effect: quiet passages got more boost and have a different spectrum. There is no EQ stage.

## Static curve (100 %)
| in (dB RMS) | −39 | −36 | −30 | −24 | −21 | −18 | −15 |
|---|---|---|---|---|---|---|---|
| gain | +13.8 | +12.2 | +9.0 | +4.6 | +2.7 | 0.0 | −2.0 |
- **Target: about −18 dBFS RMS**, the point where gain is 0 dB. It's a single fixed target with upward and downward levelling around it.
- **Slope ≈ −0.66 dB per dB, roughly a 3:1 ratio toward the target.**
- **Maximum boost: about +14 dB.**
- **50 % gives exactly half the gain in dB** (+7.1 at −42, −1.0 at −15). Amount is a dB multiplier.

## Gate
- **Hard threshold between −45 and −42 dB RMS input (about −43).** It's the same rising and falling, so there's no hysteresis.
- **Below the threshold it applies a fixed −12 dB at 100 %, but −18 dB at 50 %.** The gated gain doesn't follow the Amount scaling.
- **It opens immediately and closes as a ramp of about 30 dB/s** (from +12 to −12 dB in roughly 0.8 s).

## Timing
- **Attack, when level rises and gain drops:** effectively instant, under 50 ms. There's no overshoot, and the gain is at its new value within the first 50 ms window.
- **Release, when level falls and gain rises:** a small immediate jump, then a ramp of about 3.5–4 dB/s, settling within about 1.5–2 s.
- **A short loud burst (0.25 s) ducks the gain for about 1.5 s afterwards,** so it behaves like a fast-attack, slow-release compressor on a short RMS detector.
- **A 0.5 s dropout only partly raises the gain before the level returns.**

## Detector weighting (same RMS, 100 %)
| signal | 100 Hz sine | brown | −9 dB/oct | 1 kHz sine | pink | white | 5 kHz sine |
|---|---|---|---|---|---|---|---|
| gain | +6.8 | +6.1 | +6.3 | +5.9 | +4.8 | +4.4 | +4.2 |
- **Lows are under-weighted.** Dividing by the 0.66 slope, a 100 Hz tone reads about 3 dB quieter than pink at the same RMS; 5 kHz and white read slightly louder. That suggests a gentle K-weighting-like high-pass or high-shelf in the detector.
- **The "pink-noise reference" is therefore most likely the calibration:** pink noise at −18 dBFS RMS gives 0 dB gain.

## SMPL-LVL engine spec (v1)
- `Amount` scales a broadband gain in dB, 0–1. Amount 0 is a true bypass.
- **Detector:** RMS of about 50 ms over a K-weighting-style filter, calibrated so pink noise at −18 dBFS RMS reads 0 dB.
- **Gain computer:** `g = clamp(0.66 * (−18 − L), −∞, +14)` dB.
- **Ballistics:** instant attack (gain down); release about 4 dB/s (gain up).
- **Gate:** at L < −43 dB RMS, target `−24 + 12*Amount` dB (confirmed at 25 %, 50 % and 100 %: −21, −18, −12). Opens instantly, closes at 30 dB/s.
- **Output** = input × dB-to-linear(Amount × g), with the gate value overriding g while the gate is closed.

## 25 % render (confirmation)
- **Above the gate, the gain is exactly a quarter of 100 %:** +3.55 dB at −42 (vs +14.2), and −0.51 at −15 (vs −2.0).
- **The gated gain is −21.0 dB,** which matches `−24 + 12*Amount`. Amount = 0 is still a hard bypass, not −24 dB.
