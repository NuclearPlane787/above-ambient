# 002c — Simulation core: fix the open findings

Goal: close every open finding from `docs/reports/002b-sim-verification.md`, using the lead's
answers below. **No new features.** Continue on branch `spec/002-sim-core`, in
`C:\Dev\AboveAmbient` (it is checked out there). Content owner: no.

**Time box: 2 hours.** Then update the report and push, whatever the state. The branch must
always build (editor and game targets) with every enabled test passing.

## Read first
`AGENTS.md`, `docs/reports/002-sim-core.md`, `docs/reports/002b-sim-verification.md`.

## May touch
`Source/AASim/**`, `Source/AboveAmbient/Private/AASimRunCommandlet.cpp` and its header,
`Data/*.json`, `Tools/harness/**`, `docs/reports/002c-sim-fixes.md`, `docs/reports/002c/`.
Not the spec files in `docs/specs/`.

## Lead's answers (these are decisions, implement them)
1. **Lots:** a lot with quantity > 0 must have a valid composition, or it is refused when created
   or pushed. A lot with quantity 0 is "nothing"; merging it changes nothing.
2. **Energy tolerance:** first shrink seed 34 to the smallest failing case and measure the error.
   If it is float32 rounding, set the cross-system heat energy tolerance to 1e-6 relative and
   explain the reasoning in the report. If it is larger than rounding, it is a bug: fix it.
3. **Absurd values are refused, never clamped.** Define a documented maximum for each kind of
   input (heat per call, temperature, pipe capacity and length, tank volume, belt speed and length,
   lot quantity, ...) in one place, with values comfortably above any real game use. Every public
   add/set/push call refuses out-of-range or non-finite input cleanly and changes no state.
4. **Save loading** checks every loaded field (heat, fluids, belts, lots, compositions) against the
   same limits and invariants, and refuses the whole save on any failure. Re-run the field sweep
   from 002b: the count of bad loads must be 0.
5. **No cell below 0 K.** Removing heat takes at most what a cell holds above 0 K; the call reports
   the energy actually removed. Then saves with a cell below 0 K are invalid and refused.

## Work
- Turn on every test behind `AASIM_HOSTILE_OPEN` and make it pass; remove the guard.
- Seed 34 as above; keep its shrunk case as a permanent test. Run the invariant test on at least
  500 seeds; all must pass.
- Check the "found by reading only" items in the 002b report; fix the real ones with tests, say
  why the others are not bugs.
- Every fix: failing test first, then the fix, one commit each (`Fix: ...`).
- If any benchmark state hash changes, say which and why.

## Acceptance
- `build.ps1` and `build.ps1 -Target Game` pass; `test.ps1` passes with no tests compiled out;
  the AddressSanitizer run is clean; `sim.ps1` runs every benchmark.
- Report `docs/reports/002c-sim-fixes.md`: each finding with its outcome, the seed-34 analysis,
  the table of input limits, anything still open.
