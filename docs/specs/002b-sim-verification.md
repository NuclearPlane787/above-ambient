# 002b — Simulation core: independent verification

Goal: find and fix the bugs the first review missed in the spec 002 simulation core, before
anything is built on top of it. **No new features.** Only tests, tools that find bugs, and fixes.

Owner: a fresh session that did not write the code (worktree `C:\Dev\AboveAmbient-wt\a`,
branch `spec/002-sim-core`, continuing on it). Content owner: no.

**Time box: 3 hours.** At the end, whatever the state, update the report and push.
The branch must always build with every test passing.

## Read first
`AGENTS.md`, `docs/design.md`, `docs/sim-model.md`, `docs/specs/002-sim-core.md`,
`docs/reports/002-sim-core.md` (especially "Review after the stages", so you don't repeat it).

## May touch
`Source/AASim/**`, `Source/AboveAmbient/Private/AASimRunCommandlet.cpp` and its header,
`Data/*.json`, `Tools/harness/**`, `docs/reports/002b-sim-verification.md`, `docs/reports/002b/`.

## Must not touch
Everything else. Do not change what a system is meant to do: if a rule in the spec looks wrong,
report it, don't redesign it.

## Rules for fixes
Every bug gets a test that fails first, then the fix, then the test passes. One commit per bug,
named `Fix: ...`. If a fix changes benchmark state hashes, say so and why.

## Methods (use the ones the first review did not)
1. **Cross-system invariants.** One randomized test world with heat, machines, fluids, exchangers,
   radiators, lots and belts all running together for many ticks. After every tick check: energy
   balance (stored + lost to ambient = put in, within tolerance), fluid mass balance, per-component
   lot mass balance, no NaN or infinity anywhere, every fraction in [0, 1] and summing to 1.
   Run many seeds; when one fails, shrink it to the smallest failing case and keep it as a test.
2. **Differential testing.** Same world, results must match: serial vs parallel (bitwise), sleeping
   on vs off (tolerance), save then load then continue vs continue (bitwise), and building a
   network in a different order (pipes or belts added in another order; same physics expected).
3. **Hostile inputs.** Zero, negative, huge and NaN values for dt, power, capacities, volumes,
   temperatures and quantities; empty networks; a machine with no cells; removing pieces mid-flow;
   loading damaged, truncated and random save files and JSON data files. Nothing may crash, assert,
   hang or produce NaN; bad input fails cleanly.
4. **Extremes.** 0 K, very hot sources, a single cell, a world spanning many chunks in every
   direction including negative coordinates, chunk-border cases, 1,000,000 ticks of a steady state.
5. **AddressSanitizer build.** Add a harness option to build and run the tests with MSVC
   AddressSanitizer (it is installed). Fix every report. Also run MSVC static analysis (`/analyze`)
   on `AASim` and fix real findings (list dismissed ones with a reason).
6. **Game target.** Add a `-Target Game` option to `build.ps1` and build the non-editor
   `AboveAmbient` target, so the sim also compiles without the editor.

## Acceptance
- `build.ps1` (editor and game target) and `test.ps1` pass; the AddressSanitizer test run is clean.
- `sim.ps1` still runs every benchmark.
- Report `docs/reports/002b-sim-verification.md`: what each method found, every bug with its test
  and fix, what was checked and found nothing, what is still untested, and a short list of the
  riskiest code left, in your judgment.
