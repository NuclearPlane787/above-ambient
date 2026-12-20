# 002b — Simulation core, independent verification: report

Run on 2026-12-19, 13:20 to 13:48 KST, as a 40-minute session (Shane's instruction for this run),
not the 3 hours the spec allows. Only methods 1, 3, 5 (AddressSanitizer part) and 6 were done.
**One bug was fixed. Nine findings shown by tests are open (their tests are compiled out), eight
more are suspected from reading only, and methods 2 and 4 and static analysis were not started.** The branch builds (editor and game target) and every enabled test passes.

Where the work was done: the folder `C:\Dev\AboveAmbient-wt\a` was empty and
`spec/002-sim-core` was checked out in `C:\Dev\AboveAmbient`, so I worked there.

## Results

| Check | Result |
|---|---|
| `build.ps1` (editor) | BUILD OK, no warnings from project code (31 s after the AddressSanitizer build) |
| `build.ps1 -Target Game` | BUILD OK: 38 s the first time, 11.5 s with the new tests and the fix |
| `test.ps1` | 71 run, 71 passed, 30 s (58 from before, 1 invariant test, 12 hostile-input tests). 6 hostile tests and 1 invariant seed are compiled out as open findings |
| `build.ps1 -Asan` then `test.ps1 -Asan` | 71 run, 71 passed, 134 s, no AddressSanitizer report. Stack and global memory only: see method 5 |
| `sim.ps1` | SIM OK, 11 runs, 41 s. The three state hashes named in the 002 report (`large` at 1.0 m and 0.5 m, fluid) are unchanged; the others I did not compare |

## What each method found

### 6. Game target
`build.ps1 -Target Game` builds the non-editor `AboveAmbient` target (log `out/build-game.log`).
It compiled and linked on the first try with no warnings from project code: the sim builds
without the editor. Nothing to fix.

### 5. AddressSanitizer
`build.ps1 -Asan` passes `-EnableASan` to UnrealBuildTool; `test.ps1 -Asan` puts the sanitizer's
runtime on `PATH` and fails the run if the log has an AddressSanitizer report. I checked that
`UnrealEditor-AASim.dll` really is instrumented (it imports `clang_rt.asan_dynamic-x86_64.dll`).

**It found nothing, and it could see less than the spec hoped.** The tests run inside the
installed editor, which uses Unreal's own allocator, so AddressSanitizer does not watch heap
blocks (every `TArray`): only stack and global memory of the project modules. Making the editor
use the C allocator (`-ansimalloc`) would fix that, but then AddressSanitizer dies during editor
start-up, before the first test ("internal allocator is out of memory"), with and without
`malloc_context_size=0`. Tried twice, not solved. Catching heap errors needs a small test
program that does not start the whole editor; that is new work.

To know the run can fail at all, I added a temporary test that writes past the end of a stack
array (never committed). `test.ps1 -Asan` stopped with `AddressSanitizer: stack-buffer-overflow
... AASimAsanCanaryTests.cpp:11` and exit code 1, so reports do reach the harness.

Static analysis (`/analyze`) was not run.

### 1. Cross-system invariants
`Tests/AASimInvariantTests.cpp`, test `AASim.Invariants.RandomWorldKeepsTheBooks`: 50 seeds x
200 ticks of a random world with heat cells, machines, pump loops with exchangers and radiators,
an open fluid network with a tank, and belts with a splitter and a merger, with lots separated,
merged and split outside. After every tick it checks the energy books (heat world, fluids,
exchangers, whole world: 1e-9 relative), fluid volume, lot counts and per-component lot mass
(1e-9), no NaN or infinity, and every fraction in [0, 1] summing to 1.

- **49 of 50 seeds pass every check.**
- **Open: seed 34 breaks the heat energy balance at tick 28**, by 0.565 J against 0.559 J
  allowed (1e-9 of 5.6e8 J stored): 1.2 % over. I did not look into it. It may be a tolerance
  that is too tight for a world that hands 1.6e6 J to fluids, or a small real leak in the
  exchanger path. The seed is skipped in the main test and kept as
  `AASim.Invariants.Seed34HeatEnergy`, compiled only with `AASIM_INVARIANT_OPEN 1`. Not shrunk.
- **Not a bug, but worth knowing:** the first version failed on 8 of its first 14 seeds on
  per-component lot mass. Cause: a lot whose composition is "not specified" takes on the
  composition of whatever it is merged with (`FAAComposition::Mix`, as documented), so merging
  it creates mass of named components. The test now only makes specified lots. Whether
  unspecified lots should be mergeable with specified ones is a design question (below).

Not covered by this test: removing pieces while it runs, per-component fluid mass (the API
cannot show what sinks took per component), and sleeping together with exchangers beyond the
12 seeds that turn sleeping on.

### 3. Hostile inputs
`Tests/AASimHostileTests.cpp`, 18 tests named `AASim.Hostile.*`. Nothing crashed, asserted or
hung in any of them, including the ones that fail.

**Pass (12):** `BadDt`, `BadHeatInputs`, `BadFluidInputs`, `EmptyNetworks`, `RemoveMidFlow`,
`JsonText`, `SaveTruncatedAtEveryLength`, `SaveByteFlips`, `SaveRandomBytes`, `BeltLoop`,
`HugeDtWithoutHeat`, `SaveNonFiniteCells` (after the fix below, for NaN and infinity).
Three of these failed at first through mistakes in the tests, which I corrected: they required
engine log errors that never happen; they took 33 levels of JSON nesting to be too deep (the
reader allows 33); and `BadFluidInputs` expected the state hash to be unchanged after adding and
removing one junction. The hash covers the slot of a removed node (`ComputeStateHash` walks every
node, alive or not), so the test now takes its hash after the junction is added and compares
before it is removed. It passes: the refused inputs change no state.

**Fixed (1):**

| Bug | Test | Before | After |
|---|---|---|---|
| A save whose cell temperatures are NaN or infinite loaded (the checksum was correct, the values were never looked at), and the whole heat world was NaN two steps later | `AASim.Hostile.SaveNonFiniteCells` | loaded; cell read `nan` / `inf`; total energy `nan` | load refused cleanly. `FAAHeatWorld::Serialize` now checks every loaded temperature, remainder and sleep reference for NaN and infinity. No benchmark hash can change: only loading is touched |

**Open (disabled inside `#if AASIM_HOSTILE_OPEN`, each fails when the guard is set to 1):**

| # | Finding | Test | What the run showed |
|---|---|---|---|
| 1 | `AddHeat` and `AddHeatAsLump` with huge finite joules make cells infinite or NaN | `HugeHeatValues` | `AddHeat(1e300)` reports `-nan(ind)` taken; world not finite |
| 2 | A pipe with huge capacity and length is accepted with infinite volume (`capacity / 120 x length` is not re-checked) | `HugeFluidValues` | volume `inf` at 1e300 and 1.7e308; total volume `inf` |
| 3 | A belt with a denormal speed is accepted and has an infinite transit time | `HugeBeltAndLotValues` | speeds 4.9e-324 and 1e-310 |
| 4 | Lots near the largest double overflow the belt quantity totals | `HugeBeltAndLotValues` | quantity held and pushed `inf` |
| 5 | `PushInput` and `SetNodeComposition` take a hand-built composition with NaN or infinite fractions, and it is carried by belts, pipes and tanks; `Separate` then gives non-finite lots | `HandBuiltCompositions` | fluid node with a bad composition; non-finite lots |
| 6 | NaN lot quantities give a bad lot or composition from `Merge` / `Split` / `Mix` | `BadBeltAndLotInputs` | "lot quantities nan and -1, mix quantities nan and 0". I did not find which call |
| 7 | Damaged saves with a correct checksum still load into worlds with NaN, infinity or bad compositions | `SaveFieldSweep` | 918 of the swept single-field changes, before the fix above; not re-counted after it. Compositions in saves are not validated |
| 8 | A save with a cell below 0 K loads | `SaveNonFiniteCells`, the two negative cases | Left open on purpose: from reading (not confirmed by a run), `AddHeat` with negative joules can take cells below 0 K, and then refusing them on load would refuse saves the sim itself wrote |

Found by reading only, no test run (from the two agents that wrote the tests; unverified):
- `FAAHeatWorld::CopySlice` has no size cap: a huge rectangle reserves `(MaxX-MinX) * (MaxY-MinY)`
  with int32 overflow. The test for it is under `#if 0` because it would ask for about 40 GB.
- `FAACellBox::NumCells` can overflow for absurd boxes.
- `AddMachine` / `SetMachineWatts` accept negative and enormous watts.
- A save with zero materials may take heat settings without the checks `Init` applies.
- Loading can allocate about 6.5 MB per 48 bytes of save (belts sized to `NumSlots`).
- `RemoveSegment` and `RemoveNode` drop the fluid's volume and energy without booking it, and
  `RemoveBelt` counts lots removed but not their quantity, so the books cannot close after a removal.
- `ComputeStateHash` leaves out each exchanger's segment, box, U and area.
- `World.Step` returns silently when the heat world refuses the step.

## Not done
- **Method 2 (differential testing):** not started.
- **Method 4 (extremes):** not started.
- **Static analysis (`/analyze`):** not started.
- **AddressSanitizer on heap memory:** see above.
- **Shrinking** of the failing seed, and re-counting finding 7 after the fix.
- The commit that adds the two test files was not built on its own; only the tip of the branch was.

## Riskiest code left, in my judgment
1. **Save loading** (`Serialize` in heat, fluids, belts, lots): the checksum protects against
   accidents only. Field values are mostly unchecked, and one check was all it took to find 918
   bad loads.
2. **The public "add" and "set" functions**: they refuse NaN but not huge finite values, so
   overflow to infinity is one call away (findings 1 to 4).
3. **Heat exchange with fluids**: the one invariant failure is there, unexplained.
4. **Removal of pipes, nodes and belts**: nothing counts what was removed, so no test can hold
   the books across a removal.
5. **Everything on the heap**, which AddressSanitizer could not see in this setup.

## Questions for the lead
1. Should a lot with no composition be allowed to merge with a specified one? Today it silently
   becomes that material.
2. Is 1e-9 relative the intended bound for the heat energy balance with exchangers running, or
   was it only ever measured on smaller worlds?
3. Should values that are finite but absurd be refused at the API (a stated maximum per kind of
   input), or clamped? The fixes for findings 1 to 4 depend on the answer.
