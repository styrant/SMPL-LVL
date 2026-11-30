# Working rules (keep usage low)

- Find code with `grep -n`, then read ~20–40 lines around it; don't re-read whole large files.
- Debug cheapest-first: check units/gain/scaling, file vs in-memory data and what's written to disk before deep numeric analysis.
- Test with the smallest job (1 take, no sweeps); filter output to the one result line.
- Fitting: screen on slices, keep the top few candidates, one full run at the end; no per-iteration logs.
- Replies: short — what changed, the result, what the user must do. Detail only on request.
- Prefer CLI tests over GUI/Xvfb runs; click through the GUI only when the change is GUI-only, and say when it was skipped.
- CI: one scheduled check (~15 min) with a single filtered `gh api` call.
- Batch related work into one pass and one report.
