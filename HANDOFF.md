# Handoff notes (for a new Claude Code session)

Read CLAUDE.md first. Branch: `ccr-eb620521-xdmhuj` (commit and push there; no PRs). CI publishes the installer to the rolling `latest` pre-release; the capture tool is a CI artifact only (never on the release).

## User rules
- UI changes: HTML draft first; "commit changes" = build it into the VST.
- Rebuild a model from scratch if faster than patching. Extra latency is fine for quality.
- Never name the commercial reference plug-ins in the product or repo; call them "reference captures".
- Isolate modules when comparing (other SMPL VOX modules off, Level = 0).

## Current state (SMPL VOX 0.11.0, smpl-capture 0.9.1)
- **COMP** (`plugin/Source/SmplLvlDSP.h`, compModule): fitted to two reference captures. Static curve out = G·a/(1+(G−1)a), G=10^(D/20).
  Linked true-peak detector (4× Kaiser-sinc, ±10 taps), lookahead 64 + 10 = compLA 74, hold 3.369 ms, slow stage charge 0.2068 s,
  release 0.7098·(D/18)^−0.4758 with gap speed-up k 0.3457 exp 0.6068, second slow stage 38.5 ms, attack 0.4586 ms, smoothing 5.5 ms, trim −0.2198 dB. Plug-in latency 609.
- **Leveller** (levelModule): matched to a reference leveller. K-weighted detector 15 ms rise / 0.387 s fall, kCalFit −4.65, slope 0.6621, max boost 14 dB,
  ramps down 250 / up 9.66 dB/s. Built-in gate: own 3.6 ms detector, opens at Lg ≥ −39.5 or peak ≥ −31 dBFS (20 ms decay), hysteresis 3.924 dB, hold 82 ms,
  depth −25.42 dB, closes 34·amount^0.949 dB/s, opens 571 dB/s. Error 13 → 1.06 dB. CI DSP check: +8.3 vs +9.0 reference (±1.5).
- **Capture tool** (`plugin/capture/`): see README.md and GUIDE.md. Compact audio storage (residual vs 1 ms gain envelope, kept regions; rebuild ≈ −115 dB),
  `--expand`, `--pack` and "Pack existing captures..." convert older full captures. Per-take `program_gain_db` lines plug-ins up.

## Fitting workflow
- `tools/fit/comp_sim.cpp`, `tools/fit/level_sim.cpp`: fast multithreaded simulators. They load float32 datasets once, read parameter lines on stdin and print the loss.
  Build: `g++ -O3 -march=native -pthread`. Drive them from a Python optimiser (Nelder-Mead / random restarts).
- Screen ideas on slices first, then one full run. Beware knife-edge thresholds; keep full-precision parameters.

## Pending / next
1. **Median 1176**: user captured all their 1176s (ratio 4, atk 4, rel 7, Input stepped, saturation tests on). Pack them, fit each to the COMP model,
   line up by program gain, take medians (drop outliers) → new COMP character. Then LA-2A the same way (Peak Reduction stepped, long tails).
2. Smooth high shelf (sibilance region ~6.5–7 kHz boosted half as much).
3. Saturation models by flavour (fix SAT engine first: level-independent drive, smoother curve, 4× OS).
4. De-esser models.
5. Re-check the shaper's Vocal target with a consensus of smart EQs (Target captures + `--consensus`).
