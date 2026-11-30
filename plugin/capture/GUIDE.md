# SMPL Capture: workflow guide

The same loop works for every project:

1. **Capture** the plug-ins you want to model.
2. **Compare** them, or build a **consensus**.
3. Send the small **analysis pack** zips.
4. The plug-in is updated and **re-checked** with Compare.

## Before any project (once)

1. **Plug-in list.** Open the tool and let the first-run scan finish. It lists every VST3, Waves included.
2. **Vocal stems folder.** Collect 6–10 raw, unprocessed vocal clips of 30–60 s each: male and female, dark and bright, soft and belted, with breaths and real "s" sounds. Keep the folder; most projects reuse it.
3. **Each capture's output** is its own folder under `Documents\SMPL Captures`. **Export analysis pack** turns one into a small zip (about 10% of the folder) for sending.

## General tips

- **Starting point first.** Use *Open plug-in window* before stepping any controls. The Run page then lists every switch, and every setting moved from its default, as the plug-in reports them. Check it before you press Start.
- **Context field.** Write what matters, e.g. "1176 Rev A emulation, all-buttons off, input drives the compression". It travels with the capture.
- **Same plug-in, different setups.** Use *Save setup* and *Load setup*.
- **Several plug-ins at once.**
  1. **Plug-in page:** tick all of them. The number on each tick is the capture order.
  2. **Type:** choose it once.
  3. **Controls:** step through the plug-ins with **< / >**. Each one's mapping is pre-filled from the first by matching names. Check it, and use *Open plug-in window* to set each one's starting point.
  4. **Render:** set it up once; it applies to all of them.
  5. **Start** runs them all in one go, each into its own folder.
- **Different setups or types:** *Add to batch queue* saves the current setup instead of running it. Build up several, then click *Run queue*.
- **Disk space.** Leave **Audio storage** on *Compact* (the default). To shrink captures made before 0.9.0, export their analysis packs: the pack converts the audio to compact form. For a whole folder of captures, in a Command Prompt:
  ```
  for /d %F in ("%USERPROFILE%\Documents\SMPL Captures\*") do smpl-capture.exe --pack "%F"
  ```
- **Sending results.** Send the **analysis pack**, plus `compare.json` or `consensus_target.json` when you have them. Full audio is only needed if asked.

## 1. A median 1176 (and LA-2A)

**Goal:** a compressor "inspired by" all your 1176s, not a clone of one. Each plug-in runs once, capturing its dynamics and its colour together.

1. **Plug-in:** tick every 1176 plug-in.
2. **Type:** Compression.
3. **Controls,** for each plug-in (use **< / >**):
   - **Plug-in window:** set ratio 4, attack 4, release 7, all-buttons off, and output neutral. On a 1176, 7 is the *fastest* setting. If a plug-in shows milliseconds instead, aim for an attack of about 0.3–0.4 ms and a release of about 50–60 ms.
   - **AMOUNT:** set to **Input**, `n=10`. From the second plug-in on this is usually pre-filled, so just check it.
4. **Render:**
   - **Vocal stems:** your folder.
   - **Adaptive:** on.
   - **Include saturation / tone tests:** on (the default). One run then covers both its dynamics and its colour.
   - **Context:** e.g. "ratio 4, atk 4, rel 7". Each plug-in's name is added automatically.
5. **Start.** Every plug-in is captured in turn, each into its own folder.
6. **Send** each folder's analysis pack. I fit each one to a common compressor model and line them up by **program gain**: the measured gain on your vocals, saved per take, so different Input scales compare fairly. The median of each characteristic, with outliers dropped, becomes a new COMP character in SMPL VOX.
7. **LA-2A:** the same steps, with these changes:
   - AMOUNT = **Peak Reduction**, `n=10`.
   - Compress/Limit set in the plug-in window, or stepped as MODE `all`.
   - Gain fixed.
   - Tick **Long release tests**, since its release lasts seconds.

## 2. Smooth high shelf

No plug-in capture is needed. Send a few of your raw vocal stems; I'll measure where your sibilance actually sits to set the default centre. 6.5–7 kHz is a good general starting point, and the de-esser's detector can make it follow each voice. After it's built, check it with a **Type: Other** capture of SMPL VOX's EQ (sweeps show the shelf shape).

## 3. Saturation models

1. **Tick all the saturation plug-ins of one flavour**, then for each one (use **< / >**):
   - **Type:** Saturation.
   - **Controls:**
     - DRIVE `n=6`.
     - TYPE/MODE `all`.
     - TONE `n=3`, if it has one.
     - MIX and OUTPUT fixed.
   - **Context:** its flavour (tape, tube, transistor, console).
   - **Start** once for the whole group.
2. **Group by flavour** and send the packs. Each flavour's median becomes a SAT model. The SAT engine fixes (level-independent drive, smoother curve, 4× oversampling) go in first.

## 4. De-esser models

1. **Tick all the de-essers,** then for each one (use **< / >**):
   - **Type:** De-esser.
   - **Controls:**
     - THRESHOLD `n=5`.
     - AMOUNT/RANGE `n=4`.
     - FREQUENCY `n=3`.
     - MODE (split/wide) and AUTO `all`.
     - LISTEN off.
   - **Vocal stems:** essential here; include clips with strong "s" sounds.
   - **Start** once for all of them.
2. **Send** the packs. The report shows the cut per band (3–10 kHz) for steady and bursty sibilance, and confirms whether non-sibilant tones were left alone.
3. **Compare** each against SMPL VOX's de-esser:
   - **Reference:** the plug-in's capture.
   - **Candidate:** SMPL VOX, with De-Ess and De-Ess Threshold mapped.

## 5. Re-checking the shaper's Vocal target

1. **Tick all your "smart" / matching EQs,** then for each one (use **< / >**):
   - **Type:** Target.
   - **Controls:**
     - AMOUNT `n=3` (e.g. 50 / 75 / 100%), or fixed at your usual setting.
     - PROFILE: the vocal profile, if it has profiles.
   - **Vocal stems:** your folder.
   - **Start** once for all of them.
2. **SMPL VOX itself:**
   - **Type:** Target.
   - **Controls:** AMOUNT = **Shape** at 100%, PROFILE = **Shape Target** = Vocal, and under HOLD set Level = 0.
   - Capture it twice: Static mode and Dynamic mode.
3. **Step 7, Consensus:**
   - **Captures:** all the smart-EQ captures.
   - **Candidate:** the SMPL VOX capture.
   - **Build consensus.**
4. **Read the report:**
   - **Spread** (per plug-in): how strongly it imposes its target. Lower means stronger.
   - **Consensus curve:** the median landing shape. The shaded band shows where the plug-ins agree.
   - **Candidate − consensus,** per band: how far SMPL VOX lands from it.
5. **Send** `consensus_target.json`. If SMPL VOX is more than about 1 dB off in a band, I update the Vocal target from the consensus.

## Checking any change (all projects)

After a model is built or updated:

1. **Step 6, Compare:**
   - **Reference:** the original capture.
   - **Candidate:** SMPL VOX, with each control mapped and its starting state set in its window.
   - **Compare.**
2. **Read it:**
   - **The summary:** average, 95% and 99% gain difference.
   - **The worst-moments plots:** where it differs, and how.
3. **Send** `compare.json`, a few kB.
