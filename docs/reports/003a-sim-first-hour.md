# 003a — Simulation for the first hour: report

Agent a, worktree `C:\Dev\AboveAmbient-wt\a`, branch `spec/003a-sim-first-hour`, unattended run
started 03:05 KST on Monday 21 December 2026. Hard stop 10:40 KST.

## Summary

**All eight stages are done**, stage H (verification, "only if time remains") included. The
branch builds, every test passes, and every benchmark runs. Nothing outside the spec's list of
files was touched. The run started at 03:05 KST and this summary was written at 06:45 KST.

| Stage | State | Commit |
|---|---|---|
| A — Carry-overs from the 002c review | done | `beff5e9` |
| B — Energy-based heat solver | done | `a772666` |
| C — Walls on cell faces | done | `46957bd` |
| D — Machines feel the cold | done | `29e372f` |
| E — Items and Era 1 recipes | done | `a62bdc6` |
| F — Belts by volume, hot lots | done | `95ad230` |
| G — Phase change, water first | done | `e6daf8f`, then `adab75e` and `119b287` |
| H — Verification | done | `6759f4c`, `774462b`, `1864a86`, `fb91621`, `b34e959` |

**Acceptance, all run at `b34e959` (the last commit that changes code):**

| Check | Result |
|---|---|
| `build.ps1` (editor) | BUILD OK, no warnings from project code |
| `build.ps1 -Target Game` | BUILD OK |
| `test.ps1` | 122 run, 122 passed, nothing compiled out (84 on `main` when the run began) |
| `sim.ps1` | SIM OK, 15 runs; serial and parallel hashes equal in every pair |
| `build.ps1 -Asan`, then `test.ps1 -Asan` | 122 run, 122 passed, no AddressSanitizer report (stack and global memory only, as before) |
| `test.ps1 -Stomp` (heap) | 122 run, 122 passed, no heap error |
| `build.ps1 -Analyze` (MSVC static analysis) | 0 warnings in `AASim` and `AboveAmbient` |
| Save format | version 9; every older version is refused (`Save.RefusesBadData`) |

**Read these first:**
1. **`hall` at 0.5 m cells, serial, is 1.76 times its old time.** The spec's budget for `hall`
   is 1.5 times. At 1 m the hall is faster than before (0.79), and `large` at 1 m parallel is
   0.67 ms against a budget of 1.0. Of the 1.76, a factor of 1.33 is the 0.9 margin the spec asks
   for (4 substeps a tick where there were 3). See "Benchmarks" and question 1.
2. **Walls hardly insulate between two air cells** when scaled like materials, as the spec
   says to scale them; what they do is stop warm air rising. Doors do next to nothing without
   draughts. See stage C and questions 2 and 3.
3. **Save format is version 9.** Older saves are refused.
4. **Every number in the new data files is a placeholder**, and each stage lists the guesses
   it made. The list of questions is at the end.
5. Stage H found four things in this branch's own work, all fixed: a 002c fix that no test
   guarded any more, heat exchangers overshooting on ice, a fluid step that had got slower
   for water that never freezes, and belts taking lots of items their item table does not
   have (such a world saved but would not load). A sweep of damaged saves over a world with
   all the new features in it found nothing.

## Stage A — Carry-overs from the 002c review

Done. Commit `Stage A`.

1. **Fluid always has a composition.**
   - A fluid in the fluid table comes with one (`FAAFluid::Composition`), and `FAAFluidTable::Add`
     refuses a fluid without. `Data/fluids.json` names it by component (`"composition": { "water": 1.0 }`).
   - Every node and pipe starts with its fluid's own composition. `SetNodeComposition` can give a
     source or tank another one, never none: an empty composition is now refused.
   - Loading a save refuses any node or pipe without a valid composition.
   - A network that carries only its fluid's own composition does no composition work at all, so
     the fluid benchmark did not get slower. Mixing the same thing into the same thing now gives
     exactly that thing (the weighted average could differ in the last bit).
2. **Compositions name only components of the component table; the table holds at most 1,024.**
   - `AALimits::MaxComponents = 1024`. The component table refuses more. A composition naming a
     component at or above 1,024 is not valid, and `Make` drops such components.
   - Belts and fluid networks are told the size of the table (`SetComponentCount`, or
     `FAASimWorld::SetComponentTable` for both) and then refuse anything naming a component outside
     it. The count is saved.
3. **`AALots::TryMerge(A, B, Out)`** returns true (merged) or false (refused, `Out` untouched, the
   caller still has both lots). Every caller in the repo uses it. The old `Merge` is still there,
   marked as old in its comment, so that code written against `main` builds.
4. **A step is at most 60 s and 1,024 conduction substeps** (`AALimits::MaxStepSeconds`,
   `AALimits::MaxConductionSubsteps`). A longer one is refused and changes nothing.
5. The 1e6 K stop and negative machine watts are unchanged.

Tests added (`Tests/AASimCarryOverTests.cpp`):

| Test | What it checks | Tolerance |
|---|---|---|
| `AASim.Fluid.AlwaysHasComposition` | A fluid without a composition cannot be added or loaded; everything in a new network has one; empty and unknown compositions are refused and change nothing; after 600 steps of two sources mixing, every node and pipe still has a valid one and the sink receives the volume-weighted mix; setting a source to the composition it already has changes no bit; a save keeps it all | none on refusals; 1e-9 on fractions; hashes equal |
| `AASim.Lot.ComponentsInTable` | 1,024 components load, 1,025 are refused; component 1,023 can be named and 1,024 cannot; belts refuse a lot outside the table, and a table smaller than a lot they hold; the world passes the table on; a save keeps the count | none (exact) |
| `AASim.Lot.TryMergeReports` | Merged lots conserve every component; `Out` may be `A` or `B`; six kinds of refusal leave `Out` untouched and agree with `CanMerge` | 1e-12 on amounts |
| `AASim.World.StepLimits` | 60 s is taken, the next float above is refused by the world and by each part; at 0.5 m cells the longest step of exactly 1,024 substeps is taken and the next longer one is refused with no change | none (hashes, counts) |

"Failing first": these are new rules, and three of the four tests do not compile against the old
code, so they were not run against it. Existing tests changed: every `Merge` call became
`TryMerge`; the hostile tests' checks on refused merges now expect "refused, nothing changed";
`HostileWorldOk` also requires every fluid node and pipe to have a composition, which puts that
rule under the save field sweep.

## Stage B — Energy-based heat solver

Done. Commit `Stage B`.

### What changed
- **Cells hold energy**: joules above 0 K, in double (`FChunk::Energy`). Temperature is derived
  (`T = E / C`) and kept as a float per cell for the stencil and for queries. `GetTemperature`,
  `CopySlice` and the machine temperatures read that float, as before.
- **Heat moves in joules.** A face has one coefficient per pair of materials, in J/K per substep:
  the two half-cells in series, `2 dx ki kj / (ki + kj) x dt`. The temperature difference is
  taken in float, where `a - b` is exactly `-(b - a)`, and everything after is double. So what one
  cell books as lost through a face is, bit for bit, what its neighbour books as gained.
  Buoyancy works the same way (one coefficient per pair, one difference per face).
- **One pass per substep** does conduction, buoyancy and ambient loss together, all from the
  temperatures at the start of the substep. Before, conduction ran in substeps and buoyancy and loss
  once per tick on the result. A step of N substeps is now exactly N steps of a N-th of the time.
- **Margin.** A substep is at most 0.9 of the stability limit `dx^2 / (6 alpha_max)`
  (`FAAHeatWorld::StabilityMargin`, `GetStabilityLimit`, `GetMaxStableDt`). In the worst case
  (the most diffusive cell, six neighbours at 0 K) conduction takes 90 % of a cell's energy.
  Buoyancy and ambient loss are each capped at half of what conduction leaves below 95 %, so the
  three together never take more than 95 %, whatever the settings. The placeholder values are far
  from the caps.
- **Sources** add joules to the energy. Nothing is owed any more (`FAAMachine::CarryJoules` stays in
  the struct, always 0), and the machine books count what the cells took.
- **Changing a cell's material keeps its temperature**, so its energy becomes what the new material
  holds at that temperature. That is an edit, not physics: the difference is not booked.
- **Save format version 4**: energies instead of temperature and remainder. Temperatures are worked
  out again on load.

### Why double for energy, and what it costs
A 1 m3 cell of concrete at 293 K holds 6.2e6 J. A float there has steps of 0.5 J, so anything under
a quarter of a joule per substep would vanish: at the placeholder scale that is a temperature
difference of half a kelvin across a concrete-to-air face. A double has steps of 1e-9 J. So energy stays
in double; float could not keep the books. Temperatures can be float, because they are read, never
accumulated.

| | Before (002c) | Now |
|---|---|---|
| State per cell | float temperature + float remainder, both double-buffered or kept: 16 bytes | double energy 8, two float temperature buffers 8, float sleep reference 4 |
| Bytes per cell, all told | 18.4 (75 KB per chunk) | 22.4 (92 KB per chunk) |
| `large` at 1 m (2.1 million cells) | 37.8 MB | 45.9 MB |
| `large` at 0.5 m (16.8 million cells) | 298 MB | 363 MB |

Speed is in the benchmark table at the end of this report.

### Tolerances
- Heat-world and whole-world books of the invariant test (`HeatEnergyTolerance`): **1e-9** again
  (was 1e-6). 500 seeds x 200 ticks pass. What is left is the rounding of adding to a double, about
  1e-16 of a cell's energy per step.
- Measured: closed box of five materials, 2,000 steps: 1.6e-15 (1 m) and 9.0e-15 (0.5 m) relative
  (were 1.3e-11 and 1.1e-12). Seed 34's two blocks: 1.4e-13 of the stored energy (were 2.0e-9).
  Steel slab against copper slab: off by 0.0029 J of the 3.83e9 J that crossed, 7.6e-13 (the float
  solver lost 5.3e-8 of it, 210 J).
- The machine check of `EnergyConserved` went from 1e-5 to 1e-8 (measured 1e-10: that is the
  rounding of reading a 600 kJ change off a total of 2e10 J, not the solver).

### Tests added (`Tests/AASimEnergyTests.cpp`)
| Test | What it checks | Tolerance | Measured |
|---|---|---|---|
| `AASim.Heat.EnergyIsTheState` | A set temperature reads back exactly; energy is capacity x temperature; changing material keeps temperature; total is the sum of the cells; added heat arrives; 100,000 drops of 1 mJ into one concrete cell (each moves it 5e-8 K, which a float cell cannot register) add up | exact; 1e-15; half a step of the cell's double per drop | 100.000016 J at 1 m, 99.999993 J at 0.5 m |
| `AASim.Heat.FaceFluxIsTakenAndGiven` | Two cells of different materials in a chunk that conducts nothing else: after every step the two changes cancel; over 3,000 steps the pair keeps its energy. Every pair of the six materials, on all three axes, one of them across a chunk border | one step of a double per cell; 1e-13 relative | cancel to 0.50 of the allowed rounding at worst; drift 6.9e-15 |
| `AASim.Heat.ConductionAtTheMargin` | At exactly the margin, the worst-placed cell (hot copper, six neighbours at 0 K) keeps a tenth of its energy and each neighbour gets a sixth of the rest; a hair over the margin is two substeps; a checkerboard of 0 K and 1,000 K, 2,000 steps at the margin, never goes below 0 K or above 1,000 K and keeps its energy; with ambient loss 1e12 and buoyancy 1e9 nothing goes below 0 K | 1e-9; none on "below 0 K"; 1e-12 on energy | keeps 0.100000045; checkerboard between 100.00005 and 899.99994 K, energy 2.4e-15 |

Tests whose expectations changed, and why:
- `Invariants.Seed34ConductionRounding` asserted that the books are off by what the float
  coefficients predict (-203.6 J). They no longer are: with the new solver the first run of the old
  test failed with "2.8992e-03 J against -2.0358e+02 J". It now holds the three cases to 1e-9 of the
  stored energy and the slabs to 1e-11 of the heat that crossed.
- `Hostile.SaveNonFiniteCells` looked for a float temperature in the save's bytes; it now looks for
  the cell's energy and overwrites it with NaN, infinities, negative values and 1e300 J.
- `Heat.Substeps` and `Heat.Stability` use `GetMaxStableDt`, which now includes the margin, so they
  run at 0.129 s (1 m) and 0.0323 s (0.5 m) and a 0.1 s tick takes **4** substeps at 0.5 m (was 3).

### Heat hashes (each changed once, in this stage)
| Benchmark | Before | After |
|---|---|---|
| `hall` 1.0 m | `2ae3e2755276345c` | `48ce0d13b55ac712` |
| `hall` 0.5 m | `1e1d42c2028782bd` | `188713924d4397bb` |
| `large` 1.0 m | `97b5e833e5b85118` | `924bd0993bce556f` |
| `large` 0.5 m | `682ad632cbe4fabe` | `ad1e52559bc36c47` |

Serial and parallel give the same hash in every pair of runs, and `Heat.Deterministic` and
`Heat.FastKernelsMatchReference` pass. The fluid hash changed in stage A
(`7c18abd0c275f8c9` to `645d4657e4bfcbfd`: compositions are no longer empty); the belt hash is
unchanged (`548162e849387aea`).

## Stage C — Walls on cell faces

Done. 96 tests pass (5 new), both builds pass, `sim.ps1` runs 15 runs including the new
`building` benchmark. Save format version 5; version 4 and older are refused.

### What changed
- **Wall types** load from the new `Data/walls.json` (`FAAWallTable`, at most 64 types). The four
  placeholder types are brick 240 mm, timber plank 50 mm, sheet steel 2 mm and insulated panel
  100 mm, each with a thickness and a real-world conductivity. The file states its own
  conductivity scale (100, the same as `materials.json`) and a test checks the two files agree.
- **Where a wall stands.** A face is named by a cell and an axis: it is the low face of that cell
  on that axis, shared with the cell before it. Floors and roofs are walls on Z faces. A face
  with no wall is open.
- **What a wall does.** The face passes `1 / (R_half_a + R_wall + R_half_b)` watts per kelvin:
  half a cell of each neighbour and the wall, in series. A wall on a Z face also passes no
  buoyancy. A wall only adds resistance, so the substep chosen for open faces stays stable.
  The number is one per wall type and pair of materials, the same from either side, so the books
  stay exact (the same antisymmetric flux as in stage B).
- **A wall holds no heat in this version.** It is a resistance only. Heat capacity can be added
  later as a lump per face without changing the calls.
- **Calls** (all new): `SetWallTypes`, `SetWalls` (a rectangle of faces: a 4 x 4 m wall is 16
  faces), `ClearWalls`, `SetWall`, `ClearWall`, `GetWall`, `SetWallsAround` (the six sides of a
  room), `NumWallFaces`, `GetFaceConductance`.
- **Saved, checked, hashed.** Wall types and each chunk's walls are in the save. On load every
  wall must be of a type the saved table has, and a chunk that says it has walls must have one.
  Walls are in the state hash, but only for chunks that have any, so a world without walls
  hashes exactly as it did in stage B (the `hall` and `large` hashes did not change).
- **Cost.** Only chunks with walls pay: 12 KB for the walls and 24 KB for a derived table, per
  chunk. Cells beside a wall are stepped one at a time; the rest of the chunk keeps the fast path.

### A bug from stage B, found and fixed here
Stage B took the unused 8-byte carry out of a machine's saved record, which made it 61 bytes, but
the check that a save is long enough for the machines it claims still asked for 64 bytes each.
A world save has fluids and belts after the heat world, so only a heat world saved on its own
and ending in its machines was refused. The wall save test hit it. Fixed, with its own test
(`AASim.Heat.SaveAloneEndsWithMachines`: 1, 2 and 17 machines; one byte short is still refused).

### Tests added
| Test | What it shows | Measured |
|---|---|---|
| `Walls.SetClearSaveHash` | Set, replace, clear, count; refusals; face conductance against a hand calculation (1e-12); save and load, then 200 steps bit for bit; a damaged wall in a save is refused; `building` serial = parallel = one-cell-at-a-time at both sizes | 652 faces at 1 m, 2,608 at 0.5 m |
| `Walls.SteadyHeatMatchesUAdT` | Steady flow through each wall type, and through an open face, for air/air, copper/copper and concrete/air at both cell sizes: 30 cases, each against U x A x dT and against the whole bar's series, both by hand. Tolerance 5 % | worst case off by 5.8e-4 |
| `Walls.ClosedRoomReachesPrediction` | Closed 4 x 4 x 3 m room, 10 kW, -15 C outside, brick and insulated panel. Tolerance 10 % of the rise | brick 306.67 K against 306.66 K predicted (0.03 % of the rise); panel 309.36 against 309.35 K (0.02 %) |
| `Walls.FloorStopsRisingAir` | Warm air under a floor, inside a chunk and on a chunk border. With the floor nothing above changes by one bit; without it the air above warms | energy conserved to 1e-12 |
| `Heat.SaveAloneEndsWithMachines` | The stage B bug above | |

The hand calculation for the room: in a steady state all 10 kW leaves through the 80 wall faces,
so the air just inside the walls is at `T_outside + P / (80 x U x A)`. The test compares that with
the air in the cells along the walls, averaged over the faces, after an hour of sim time (it
still changes by 0.0004 K per minute). The middle of the room is warmer (316.8 K with brick) and
the machine body is at 471 K.

### Two things the lead should know about walls in this model
1. **Wall types hardly differ between two air cells.** With conductivity scaled by 100, a metre
   of air between two cell centres passes 2.6 W/m2K, and a brick wall alone passes 292 W/m2K. So
   the brick is 0.9 % of the face's resistance and the insulated panel 6 %. The closed brick
   room settles 48.5 K above outside and the panel room 51.2 K. What a wall mainly does is stop
   warm air rising: the same machine in the same air with no walls is 22.6 K colder along where
   the walls stood. The spec asked for the same scale factors as materials and that is what is
   built; whether walls should be scaled differently is a question below.
2. **A door in a vertical wall does almost nothing.** The model moves heat by conduction and by
   buoyancy straight up. An open face in a vertical wall conducts like air and there is no
   draught through it, so the door lowers the room by 0.009 K (the test passes: it is lower).
   One open face in the roof lowers it by 1.0 K, because warm air leaves through it.

### New benchmark: `building`
48 x 48 x 16 m of ground at -15 C with a 16 x 12 x 4 m building: brick walls, an insulated-panel
roof, a timber partition with a doorway, an outside door left open, four machines. All
placeholder. Timings on this run (mean ms per tick): 1 m serial 0.064, parallel 0.042; 0.5 m
serial 1.61, parallel 0.45. Hashes: 1 m `6adce6645c74d2ab`, 0.5 m `e102d68c6160ff72`, serial and
parallel the same. `sim.json` has a new `wall_faces` field per heat run.

## Stage D — Machines feel the cold

Done. 99 tests pass (3 new), both builds pass, `sim.ps1` runs all 15 runs with every hash
unchanged. Save format version 6; version 5 and older are refused.

### What changed
- A machine has a **cold band** beside the hot one: `TCold`, `TFreeze` and a restart temperature
  `TFreezeReset` (= `TFreeze` + the reset margin). Below `TCold` it slows in a straight line, at
  `TFreeze` it stops (new state `Frozen`, counted in `FreezeCount`), and it restarts only above
  `TFreezeReset`. A running machine may be between `TFreeze` and `TFreezeReset`; only `TFreeze`
  stops it.
- **Speed = `HotFactor` x `ColdFactor`**, each from 0 to 1 and both readable on the machine. A
  frozen machine gives no heat, like a tripped one.
- A machine added the old way has **no cold band** (`TCold` = 0) and behaves to the bit as before:
  the old `AddMachine` is unchanged, and the benchmark hashes did not move.
- New calls: `AddMachine(Box, Watts, FAAMachineThresholds, Body)` and
  `SetMachineColdBand(Index, TCold, TFreeze, ResetMargin)`. Both make the machine respond to its
  present temperature at once, so a machine built in the cold starts slow or frozen.
- **Placeholder defaults in data:** new `Data/machines.json` with a `defaults` object
  (`FAAMachineThresholds::LoadDefault`): slow below -5 C, stop at -20 C, restart above -15 C; the
  hot side is the 70 / 90 / 50 C of the spec 002 benchmarks.
- Refused: `TFreeze` above `TCold`, negative or NaN values, a restart temperature at or above the
  trip temperature (the machine could never restart), a save with a frozen machine that has no
  cold band or with a state that does not exist.
- `sim.json` has a new `machines_frozen` count; `FAAHeatStats` has `NumFrozen`.

### Tests added (`Tests/AASimColdTests.cpp`)
| Test | What it shows | Measured |
|---|---|---|
| `Machines.ColdSpeedCurve` | Speed against a straight line worked out by hand at 12 temperatures for three machines (defaults; overlapping bands so both factors are below 1 at once; no cold band). Speed = hot x cold exactly. At `TFreeze` exactly it stops. The hot side still trips and resets. Refusals change nothing. Tolerance 1e-5 on a factor | worst 2.4e-8 |
| `Machines.ColdHysteresis` | Frozen stays frozen between `TFreeze` and the restart temperature (300 steps, and just below it); restarts above it at the speed of the curve; a running machine below the restart temperature keeps running; heat given = watts x speed x dt (1e-9); a frozen machine gives exactly 0 J; save while frozen, load, run on bit for bit | |
| `Machines.ColdNightInARoom` | Brick room, day at +10 C, then night, then a heater. Mild night (-15 C, 400 W): settles at reduced speed, full speed again with the heater. Hard night (-40 C, 2 kW): slows, freezes, restarts only above the restart temperature | mild: speed 0.535 at 261.2 K, 75 % of full heat, full speed 81 s after the heater; hard: slowed after 625 s, froze after 1,045 s, restarted 267 s after the heater, full speed after 369 s |

### Worth knowing
Slowing in the cold feeds on itself: a slower machine gives less heat, so it gets colder. Whether
it settles (the mild night) or runs away to frozen (the hard night) depends on how much of its own
heat stays near it. A frozen machine cannot thaw itself. That looks like the intended game, but
the numbers are placeholders and the balance is the lead's.

## Stage E — Items and Era 1 recipes

Done. 104 tests pass (5 new), both builds pass, `sim.ps1` runs all 15 runs with every hash
unchanged. Save format version 7; version 6 and older are refused.

### What changed
- **Items** (`Data/items.json`, `FAAItemTable`): 18 placeholder items. An item is bulk (kg, with a
  bulk density) or a part (pieces, with mass and volume per piece), and has the composition a
  fresh lot of it is made of.
- **A lot carries its item**: `FAALot::Item` (-1 for lots with no item, which is every lot from
  spec 002 code and every fluid). Two lots of different items are never poured together
  (`TryMerge` and `CanMerge` refuse; the old `Merge` keeps A). A split-off part is the same item.
  Temperature comes in stage F.
- **Building types** (`Data/machines.json` `types`, `FAABuildingTable`): kiln, crusher, shaft
  furnace, press, assembler. Each has its six temperatures (the kiln and the furnace have no cold
  band and trip far above their working range), an idle heat, and a buffer size in batches.
- **Recipes** (`Data/recipes.json`, `FAARecipeTable`): the eleven of the spec, with inputs per
  batch, a temperature window, batch time, heat per batch, reactions, outputs and a vent.
- **Process machines** (`FAAProcessSystem`, `FAASimWorld::Processes`, stepped after the heat
  solver): input and output buffers of lots; a batch runs while the inputs are there, the
  machine's temperature is in the window and there is room for the outputs; progress follows the
  machine's speed factor (hot x cold), and the recipe's heat goes into the machine's cells in step
  with progress (new `FAAHeatWorld::AddMachineHeat`, booked as energy from machines). The state
  says why a machine is not working: waiting for input, outside window, output full, or stopped.
- Saved (tables included, so a load needs no data files), checked on load, hashed. A world
  without process machines hashes as before.

### How mass is conserved by component
A batch pools its inputs as kilograms of each component. **Reactions** then turn some components
into others by mass (2 Fe2O3 + 3 C -> 4 Fe + 3 CO2 is given as molar mass times coefficient on
each side); the loader refuses a reaction whose two sides differ by more than 1 part in 10,000,
and the solver scales the product side to weigh exactly what was used. Then the pool is **shared
out**: each output and the vent take a share of each component, and exactly one of them is the
taker of the rest. So for every component: in, less used, plus made, equals outputs plus vented.
What the vent takes is booked per component (`GetVented`).

### Tests added (`Tests/AASimProcessTests.cpp`)
| Test | What it shows | Measured |
|---|---|---|
| `Process.DataLoads` | The eleven recipes in the right buildings; the bloomery is the biggest heat source and works around 1,200 C; heat scale equals the specific heat scale; items as bulk and part; lots of different items do not merge; 17 kinds of bad recipe and 4 of bad data are refused | |
| `Process.MassBooksClose` | Every recipe, one batch worked out directly (twice: fresh items, and a lopsided composition) and five batches through a machine: books per component and in total, the vent's books, and five batches give five times the recipe's heat, booked by the heat world | worst total error 1.8e-16 of a batch; per component 0 |
| `Process.LineMakesWroughtIron` | Crusher, bloomery and press: 200 kg of ore and 100 kg of charcoal become bars; every kilogram accounted for (1e-12); the iron found is exactly what the reacted hematite holds | 7.22 bars (72.2 kg) at 95.3 % iron from blooms at 86.0 %; 88.7 kg slag; 128 kg vented; first bar after 531 s |
| `Process.ColdSlowsWindowStops` | A press halfway down its cold band takes twice as long; a frozen one makes nothing; a kiln below and above its window stops and keeps the batch in hand; output full; no input; switched off | warm 20 s, cold 40 s at speed 0.500 |
| `Process.SaveLoad` | A world mid-batch saves, loads, and runs on bit for bit for 400 steps; both then save to the same bytes; a save that points at a heat machine that is not there, or is cut short, is refused | |

The mass tests were checked against a deliberate fault (the vent losing one part in a million):
`MassBooksClose` and `LineMakesWroughtIron` both failed, naming the component. The fault was then
taken out again.

What a batch of fresh items gives (all placeholder):

| Recipe | In | Out | Vented | Heat (game) |
|---|---|---|---|---|
| charcoal | 100 kg timber | 24.7 kg charcoal | 75.3 kg | +4.2 kW for 120 s |
| bricks | 30 kg clay | 9.2 bricks | 7.0 kg | -1.0 kW for 300 s |
| quicklime | 50 kg limestone | 30.2 kg | 19.8 kg | -4.7 kW for 180 s |
| crushed ore | 50 kg ore | 50 kg | 0 | +0.45 kW for 20 s |
| iron bloom | 40 kg crushed ore + 20 kg charcoal | 0.91 bloom (18.2 kg) + 16.2 kg slag | 25.6 kg | +19.2 kW for 240 s |
| wrought iron | 1 bloom | 1.79 bars + 2.1 kg slag | 0 | +0.67 kW for 30 s |
| plate and rod | 1 bar | 1 plate + 5 rods | 0 | +0.5 kW for 20 s |
| annealed copper | 20 kg native copper | 4 soft copper | 0 | 0 |
| copper wire | 1 soft copper | 5 wire | 0 | +0.5 kW for 20 s |
| frame | 2 plates + 4 rods | 1 frame | 0 | small |
| coil | 3 wire + 1 plate | 1 coil | 0 | small |

### Guesses made in this stage (all for the lead to confirm or change)
- **Pieces need not be whole.** A bloom's mass follows from what went in, so a batch makes 0.91
  of a nominal 20 kg bloom. Quantities of parts are real numbers; nothing rounds.
- **Idle heat.** A batch runs only inside its window, and the only heat a batch gives comes from
  running. So nothing could ever bring a cold kiln up to temperature. Each building type has an
  `idle_watts`: heat it gives whenever it is switched on (20 kW for the kiln, 30 kW for the
  furnace, placeholders). It stands in for fuel and power, which the sim does not have yet.
- **Quicklime has no fuel input.** The table says "takes heat; needs fuel"; the recipe takes heat
  and the kiln must be kept hot from outside.
- **Burned fuel is booked as carbon leaving by the vent.** The oxygen it takes from the air and
  the CO2 it becomes are not booked, so the books stay closed without modelling air.
- **Annealing and hardening** change the item only (native copper, soft copper, wire); there is
  no hardness property.
- Inputs are used up when a batch finishes, not when it starts, so a machine holds no material
  "in process" outside its buffers.
- Seven components were added to `components.json` (carbon, wood, wood gas, kaolinite, fired
  clay, lime, carbon dioxide), at the end as the file asks.

## Stage F — Belts by volume, and hot lots

Done. 109 tests pass (5 new), both builds pass, `sim.ps1` runs all 15 runs with every hash
unchanged (the `belt` benchmark uses the old call and lots with no item). Save format version 8;
version 7 and older are refused.

### What changed
- **Belt tiers** (`Data/belts.json`, `FAABeltTierTable`): a tier has a cross-section (m3 of load
  per metre), a speed (m/min), a highest lot temperature and a heat exchange figure. Capacity is
  cross-section x speed in m3 a minute. Placeholders: `belt` (0.02 m3/m, 60 m/min, 80 C) and
  `hot_belt` (0.02 m3/m, 30 m/min, 700 C).
- **How it sits on the slot model of spec 002.** A belt of a tier moves speed / slot length lots
  a minute, and a slot holds at most cross-section x slot length. So capacity is the same
  whatever the slot length (tested at 1 m and 0.5 m). A bulk lot takes mass / bulk density; a lot
  of parts takes pieces x volume per piece.
- New calls on `FAABeltSystem`: `SetItemTable`, `AddBelt(From, To, Tier, Length)`,
  `GetBeltCapacity` (m3/min), `GetBeltCapacityKgPerMinute(Belt, Item)`, `GetBeltSlotVolume`,
  `BeltTakes`, `PushInputUpTo` (takes one slot's worth of a bigger lot), `SetBeltPath`,
  `GetLotCell`, `ExchangeHeat`.
- **Belt limits** in `AASimLimits.h` are now in these units (`MinBeltCrossSection`,
  `MaxBeltCrossSection`, `MinBeltMetresPerMinute`, `MaxBeltMetresPerMinute`,
  `MaxBeltHeatUAPerMetre`, `MaxBeltTiers`). The lots-per-minute limits stay, for the old call
  and as the derived rate.
- **A lot carries its temperature as energy**: `FAALot::Energy`, joules above 0 K. An item has a
  specific heat (`items.json`, same game factor as materials). Energies add on a merge and divide
  on a split. A lot with no item has no temperature.
- **A lot on a belt exchanges heat with the cell it is passing**, if the belt has been given a
  path (a straight line from one cell to another). The exchange is the exact two-body solution,
  so a lot and a cell approach each other and never cross, whatever the step. It is booked by the
  heat world under a new `GetEnergyFromBodies`. The world does it once a step, after the belts.
- **Too hot or too big waits.** A belt does not take a lot hotter than its tier allows or bigger
  than a slot. At an input the lot is refused (`PushInput` returns false); at a junction it waits
  at the end of the belt it is on, cooling there, and everything behind it waits too.
- **Hot charging.** A lot offered to a process machine brings its heat into the input buffer.
  When a batch finishes, products and vented gas leave at the machine's temperature, and the
  difference goes into (or comes out of) the machine's cells: `LotHeatJoules` on the machine,
  `GetEnergyVented` for what the gas carried off.

### Tests added (`Tests/AASimHotLotTests.cpp`)
| Test | What it shows | Measured |
|---|---|---|
| `Lot.CarriesHeat` | Energy = mass x specific heat x temperature; merge adds; split divides and keeps the temperature; bad energies refused | |
| `Belt.CapacityByVolume` | Measured throughput against cross-section x speed x bulk density (1 %), for charcoal and crushed hematite, at two slot lengths and on the hot belt; the ratio; a lot bigger than a slot is refused whole and taken in part; bad tiers refused | charcoal 300.0 kg/min, crushed hematite 2,880.0 kg/min, ratio 9.60 |
| `Belt.HotLotsWarmCells` | The normal belt refuses a 900 K bloom and takes a 330 K one; the hot belt refuses one at 1,400 K; 50 blooms warm the air along 20 m of hot belt; books close to 1e-9; a belt with no path changes no bloom by one bit; save with hot lots on belts, load, run on bit for bit | blooms arrive at 394 to 445 K, having given 52 % of their heat; air 521 K near the start, 436 K in the middle, 357 K near the end, 322 K 3 m to the side, 283 K in the far corner (from 280 K) |
| `Belt.HotLotWaitsToCool` | A 600 K bloom waits at the end of a hot belt until it is under 80 C, then goes on; the bloom behind does not overtake | waited 17 s, arrived at 327 K after 46.5 s (a clear run is 30 s) |
| `Process.HotCharging` | A bloom at 1,400 K warms the press by 3.8 K against 0.6 K for one at 293 K; the bloom's heat is in the products or in the press (1e-9); the cells gained the recipe's heat and the bloom's and nothing else | 97.4 kJ brought in; by hand 99.3 kJ |

Also changed: `Process.MassBooksClose` now checks the heat books of the lots for every recipe
(what was offered = what is left, in buffers, taken out, into the cells and up the vent, 1e-9).

### Guesses made in this stage, and things to know
- **A belt needs a path to exchange heat.** Belts had no position before. `SetBeltPath` gives a
  straight line of cells; a belt without one exchanges nothing. A lot passing a cell that is in
  no chunk exchanges nothing either (it does not cool to the outside air).
- **Lots waiting at an input or output do not exchange heat**, and neither do lots in a machine's
  buffers. A hot bloom in a machine's output stays hot until a hot belt takes it. So a normal
  belt can never take a bloom straight from the furnace: it needs a hot belt first, which is then
  also the cooling line.
- **Energy is counted from 0 K with one specific heat per item.** So turning material into an
  item with a higher specific heat takes a little heat from the machine even at one temperature
  (pressing a bloom at the press's own temperature takes 2.2 kJ, against 97 kJ brought by a hot
  one). The books are closed either way; a recipe's `heat` is on top of this.
- **Vented gas** leaves at the machine's temperature with a placeholder specific heat
  (`vent_specific_heat` in `recipes.json`).
- **One lot per slot** is kept from spec 002, so a lot is at most a slot's volume. A line that
  narrows (a small tier after a big one) blocks on the first lot that does not fit.
- Air cells hold very little heat at game scale (12 J/K a cubic metre), so a hot lot heats the
  air right beside it by hundreds of kelvin while it passes. That is the scaled physics, not a
  fault of the belts, but the lead may want a smaller exchange figure.

## Stage G — Phase change, water first

Done. 112 tests pass (3 new), both builds pass, `sim.ps1` runs all 15 runs with every hash
unchanged (the `fluid` benchmark's water never freezes or boils, and takes the same code path to
the same bits). Save format version 9; version 8 and older are refused.

### What changed: cells
- A **material may have a melting point**, a latent heat of fusion and a solid specific heat
  (`meltingPoint`, `latentHeatFusion`, `solidSpecificHeat` in `materials.json`; the latent heat
  uses the specific heat factor). The cell's energy then runs in three parts: solid up to the
  melting point, the latent heat at it, liquid above. Because cells already hold energy (stage
  B), this is only a different way of reading a temperature off the energy: the solver's fluxes
  and its exact books are untouched.
- **Water is a cell material** in `materials.json`: ice below 0 C (2,100 J/kg K), water above
  (4,186), 334 kJ/kg between (all before scaling).
- New calls: `GetMeltedFraction(Cell)`, `GetCellEnergyAt(Material, Kelvin)`.
- Cells of a material that melts are stepped one at a time (not by the four-wide path), and the
  stability limit uses the smaller of its two heat capacities. Other materials run the same
  instructions as before.

### What changed: fluids
- A **fluid may have a melting point and a boiling point**, each with a latent heat
  (`fluids.json`; water has both).
- **Freezing.** A pipe or a tank has a frozen part, 0 to 1. As heat leaves water at 0 C the
  frozen part grows and the temperature holds; only water that is all ice gets colder. Inside,
  the heat is counted as enthalpy over specific heat, which mixes and flows like a temperature,
  so the network code did not need to change; it is turned back into a temperature and a frozen
  part at the end of each step.
- **Blocking.** A segment more than half frozen carries nothing and passes no head, until it
  thaws. A tank more than half frozen gives nothing. Which segments are blocked is one of the
  inputs the flow solver's cache looks at.
- **Heat tracing**: `SetSegmentHeatTrace(Segment, Watts, SetpointKelvin)` puts up to so many
  watts into the fluid while it is below the set temperature, thawing it first. Booked under
  `GetEnergyTraced`.
- **Boiling.** A tank above its fluid's boiling point boils the surplus off: the temperature
  holds at 100 C, the tank loses volume, and the steam is vented and booked (`GetVolumeVented`,
  `GetEnergyVented`: its own heat at 100 C plus the latent heat). In a pipe water may be hotter
  than 100 C (it is under pressure) and boils when it reaches a tank.
- New call `AddNodeHeat(Node, Joules)`: heat into a tank (there was only heat into a segment).

### Tests added (`Tests/AASimPhaseTests.cpp`)
| Test | What it shows | Measured |
|---|---|---|
| `Phase.MeltingIceTakesLatentAndSensible` | 1 m3 of ice from -10 C to +10 C: the energy between the two temperatures is the hand value to 1e-12; in pours, 0 C exactly while half and three quarters melted, and the same heat back on freezing; heated at 10 kW by the solver, each mark within a step of the hand time; an ice block against hot steel conserves energy to 1e-12, melts, and has the mean temperature the energy balance gives; serial = parallel = one cell at a time; save mid-melt | 3,968,600 J by hand; 0 C after 21.0 s, melted after 355.0 s, +10 C after 396.9 s |
| `Phase.PipeFreezesAndBlocks` | An exposed pipe at -15 C: liquid while flowing; shut, it reaches 0 C, holds there while freezing, then cools; with the sink open again nothing flows; the same pipe with heat tracing never freezes and flows at once; tracing put on the frozen pipe thaws it and it flows; save with a frozen pipe and run on bit for bit; books to 1e-9 | 0 C after 34 s, half frozen after 258 s, all frozen after 482 s; traced pipe never below 277.9 K; thawed and flowing after 53 s |
| `Phase.TankBoilsAndVents` | 1 m3 at 90 C given 1 MJ in pours: 418.6 kJ bring it to 100 C, the rest boils off exactly the hand volume; heat and volume books to 1e-12; boiled dry; a tank fed with water at 120 C never passes 100 C; a tank freezes, stops giving when more than half frozen, gives again when thawed | 0.025760 m3 boiled (by hand the same) |

One existing test changed its expectation: `Coupled.NoOvershoot` used water under a strong
radiator at -10 C and expected it at ambient after one step. Water now stops at 0 C and freezes.
The no-overshoot check runs on oil, which does not freeze, and a new part checks the water: at
0 C after one step with the right part frozen, never colder than ambient, and all ice at the end.

### Guesses made in this stage, and limits
- **One conductivity, one density and one "is solid" flag for both phases of a cell material.**
  Water cells do not convect, and ice conducts like water. A second set of numbers per phase is
  possible later without changing the calls.
- **A cell set by temperature at exactly its melting point is all solid.** There is no call to
  set a cell half melted other than by giving it the heat.
- **Slush flows.** Water less than half frozen moves, and takes its ice along as enthalpy. Ice
  does not pile up anywhere.
- **Ice in a pipe has water's specific heat** (cells have a separate solid value, pipes do not).
- **A source colder than its fluid's melting point** makes slush with that enthalpy.
- **No steam.** Boiled-off water is gone from the sim and only counted. Pipes do not boil.
- **Only tanks and pipes freeze.** A cell of water and a pipe full of water are separate things:
  a pipe running through a cold room freezes by its own heat exchanger or radiator, as before.

### Added after the stage commit
- **Heat exchangers on ice** (`adab75e`). Ice has half the heat capacity of water, and an
  exchanger worked with the water's, so a strong one took ice past the temperature of its fluid
  (by hand, for the first case of the new test: ice to about 224 K and oil to about 212 K, where
  both should be at 219.8 K). The heat
  capacity and the lump temperature of a box now count each cell as it is now
  (`GetHeatCapacity(Box)` gives the ice's figure for ice), and a cell that melts or freezes on
  the way moves no further than the rest. Test `Phase.ExchangerOnIceNeverOvershoots`: three
  cases, each ending at the temperature and melted part worked out by hand (219.785 K;
  273.150 K and 21.8 % melted; 249.685 K all frozen), never passing the oil, energy to 1e-12.
  With the fix undone the test fails.
- **Speed of the fluid step** (`119b287`). Freezing and boiling had added six passes over every
  pipe and tank to each step, and the `fluid` benchmark showed it: about 0.6 to 0.8 ms a tick
  against 0.5. The checks now sit inside passes that were there already, and the passes that
  turn frozen fluid back, mark blocked pipes or do heat tracing run only when there is
  something for them to do. Measured after: 0.39 to 0.48 ms over four runs of 600 ticks. Same
  hash.

## Stage H — Verification

Done. Seven new tests under `AASim.Verify` (`Tests/AASimVerifyTests.cpp`), a new sweep of damaged
saves, a test of bad inputs to the new calls, two new harness options,
and the undo table. One real gap was found and closed (a fix that no test guarded any more), and
two things in this branch's own stage G (above).

### Method 2: differential testing
| Test | What is compared | Tolerance | Measured |
|---|---|---|---|
| `Verify.SerialParallelBitwise` | `hall` and `building` at 1 m and 0.5 m, each with a block of ice and a block of steel at 900 K put in, run four ways (one thread or many, fast rows or one cell at a time), hashes compared at every 50th step. Then a whole world: the building, a coolant loop with an exchanger and a radiator, a water pipe that freezes, hot blooms on a belt, 400 steps, serial against parallel | none: equal hashes | equal at all 23 + 8 checkpoints; the water pipe ended 100 % frozen, 36 lots delivered |
| `Verify.SleepingMatchesAwake` | Sleeping on against off: `building` at 0.5 m and `hall` at 1 m for 2,000 steps, and `hall` with its machines off for 6,000 steps so that it really sleeps | no cell differs by more than 0.05 K; same machine states; energy within 1e-6 | 0 K difference in the first two (6 of 72 chunks slept in the building; none in the hall); with machines off 13 of 16 chunks slept and the largest difference was 0.000031 K, energy 2.5e-10 |
| `Verify.CoarseMatchesFineOnSmoothCase` | A steel slab 8 m long with half a cosine wave of temperature along it, 40 s, on 1 m and on 0.5 m cells, against each other and against the textbook formula (the wave keeps its shape and fades by exp(-alpha (pi/8)^2 t)) | grids within 0.5 % of the starting 50 K of each other; 1 m within 0.6 % of the formula, 0.5 m within 0.15 %; error ratio between 3 and 5 | grids differ by 0.169 K (0.34 %); against the formula 0.224 K at 1 m and 0.055 K at 0.5 m; ratio 4.10 |

The ratio of 4.10 is what a second-order method gives when the cell is halved, and the two errors
are what the grid's own fading rate predicts by hand (0.24 K and 0.06 K).

### Method 4: extremes
| Test | What it does | Measured |
|---|---|---|
| `Verify.Extremes.ZeroKelvin` | A world at 0 K with steel and ice in it stays at exactly 0 K for 200 steps (buoyancy on) and holds no energy. One steel cell at 2,000 K in it: nothing below 0 K, energy to 1e-12. Air at 5 K losing to an ambient of 0.001 K ends at 0.001 K with the books closed. A machine at 0 K is frozen and makes no heat. Oil at 0 K flows; ice at 0 K does not and has no heat to give. A lot at 0 K is valid and exchanges nothing with a cell at 0 K | energy off by 5.8e-16 |
| `Verify.Extremes.VeryHot` | A 1 GW machine (the most the sim takes) in air for 300 s: finite, inside 0 K to 1e6 K, books to 1e-12, serial = parallel. A cell given ten times 1e15 J stops at 1e6 K and says what it took. A steel cell at 1e6 K beside one at 0 K end at 500,000 K each. A tank of water at 1e6 K is gone as steam after one step with the books closed; oil at 1e6 K flows. No belt takes a lot at 1e6 K | the machine never tripped: it slowed itself to 39 % and held 930,464 K; books off by 1.3e-14 |
| `Verify.Extremes.SingleCell` | One cell of steel or air, alone in a world that conducts nothing, with a 100 W heater, at 1 m and 0.5 m, run four ways: the temperature worked out by hand, neighbours untouched to the bit, the same bits four ways. A corner cell of a chunk (three neighbours outside the world) only cools, its three neighbours equal, energy to 1e-12 | air cell at 0.5 m: 2,280.0496 K against 2,280.0496 K by hand |
| `Verify.Extremes.ManyChunks` | The same scene of 64 chunks built around five places, out to 8 chunks short of the last chunk the sim allows in every direction (cell coordinates near plus and minus 2,147,483,520): every cell the same to the bit, and each saves and loads. A steel cross with arms 96 m long in six directions (128 chunks): the six arms read the same. 27 islands a million cells apart: each runs as the first, serial = parallel | the six arms: 325.7876 K five cells out, 302.0280 K twenty cells out, no difference; energy 2.0e-14 |

Nothing broke at the extremes. Two expectations of mine were wrong and I changed the tests, not
the sim: a 1 GW machine does not trip, it throttles itself in its hot band and settles (which is
the designed behaviour); and the steel cross needed buoyancy off before "up" could be compared
with the other five directions.

### Static analysis
`build.ps1 -Analyze` (new) runs MSVC `/analyze` on the project's modules through
UnrealBuildTool (`-StaticAnalyzer=VisualCpp -StaticAnalyzerProjectOnly`) and lists the warnings per
module. First run, 34 files: **one warning**, C6385 in `AASimHeat.cpp` ("reading invalid data
from `Chunk.Mat`: the readable size is 4,096 bytes, but 65,536 may be read"). The index comes from
a list the solver builds itself and is always below 4,096, so it was not a live bug, but the code
only said so in a comment. The unpacking now masks to the chunk size, which is the same value and
lets the analyzer see the bound. Second run: **0 warnings** in `AASim` and in `AboveAmbient`.
Nothing is linked by an analysis run, so build again without it afterwards.

### AddressSanitizer and heap memory
- `build.ps1 -Asan` and `test.ps1 -Asan` at the tip: see the acceptance table in the summary. As in
  002b and 002c this watches stack and global memory of the project modules only, because the
  installed editor uses Unreal's own allocator.
- **Heap errors are now caught, by another route**: `test.ps1 -Stomp` (new) runs the editor with
  Unreal's stomp allocator (`-stompmalloc`), which gives every heap block its own pages with a
  guard page after it. I checked that it works with a deliberate bug (never committed): a test
  that writes 64 bytes past the end of a 4,096-byte `TArray`. A plain run passed it without a
  word. Under `-Stomp` the run stopped with `EXCEPTION_ACCESS_VIOLATION writing address ...` at
  the line of the write, and the harness reported FAIL (no test report, exit code 3).
- The whole suite under `-Stomp`: see the acceptance table in the summary.
- Limits: I verified the write past the end of a block. By the engine's own description the stomp
  allocator also catches reads past the end and use after free, and a write before the start of a
  block only in its other mode; I did not test those. It gives a crash with a call stack in the
  log, not a sanitizer report, and it needs no special build.

### Undo each 002c fix
For each fix: undo it in the working tree, build, run its test, note the result, restore the file
with `git checkout -- <file>`. Nothing of an undo was committed. "Fails" is what we want.

| # | Fix (002c) | Undone by | Test | With the fix undone |
|---|---|---|---|---|
| 2 | A pipe whose worked-out volume is outside the limits is refused | dropping the volume check in `AddSegment` | `Hostile.HugeFluidValues` | fails (2 errors: "...is refused: expected -1, was 4") |
| 3 | Belt speed must be within limits | accepting any speed above 0 in `AddBelt` | `Hostile.HugeBeltAndLotValues` | fails (7 errors: "speed 4.94066e-324: refused") |
| 4 | A lot above 1e12 is refused | dropping the upper limit in `AALots::IsValid` | same | fails (2 errors: "a lot of 1.7e308 is refused") |
| 5 | `PushInput` refuses a lot that is not valid | dropping the check | `Hostile.HandBuiltCompositions` | fails (4 errors) |
| 5 | `SetNodeComposition` refuses a bad composition | dropping the check | same | fails (12 errors) |
| 6 | `Split` refuses bad amounts and bad lots | dropping the check | `Hostile.BadBeltAndLotInputs` | fails (2 errors: "a composition or lot came out with a bad number") |
| 7 | Loading checks a pipe's numbers | ignoring the result of the check | `Hostile.SaveFieldSweep` | fails (85 bad loads) |
| 7 | Loading checks a node's numbers | the same | same | fails (105 bad loads) |
| 7 | Loading checks an exchanger's numbers | the same | same | fails (8 bad loads) |
| read | A loaded belt must have the slots its length gives | dropping the comparison | `Hostile.BeltSlotsAreBounded` | fails (0 of 4 refused) |
| read | A removed pipe's volume and heat are booked | deleting the two lines | `Hostile.BooksCloseAcrossRemoval` | fails (5 errors: 2.33 m3 booked of 15.33) |
| read | Removed lots are booked | deleting the line | same | fails (5 errors: 0 booked of 7) |
| read | The world hash covers an exchanger's pipe | deleting the line | `World.TooLongStepIsRefused` | fails ("another pipe gives another hash") |
| read | `FAASimWorld::Step` says when the heat solver refuses | deleting the check | same | **passed at first**: see below. Fails now (3 errors) |
| 1 | `AddHeat` refuses more than 1e15 J | dropping the check | `Hostile.HugeHeatValues` | fails (5 errors) |
| 8 | No cell below 0 K | dropping the stop | `Hostile.HeatStopsAtZeroKelvin` | fails (8 errors) |
| read | Machine watts above 1e9 are refused | accepting any finite number | `Hostile.HugeHeatValues`, `Hostile.BadHeatInputs` | fails (7 errors) |

The last three are heat fixes, whose code was rewritten in stage B; the spec did not ask for them,
they were quick. Not undone: the caps on `CopySlice` and on huge boxes. Without them their tests
would try to allocate tens of gigabytes or loop for hours on a machine another agent is using.

**The one gap** (`774462b`). `World.TooLongStepIsRefused` asked for a step of 643 s. Since stage A
no step may be longer than 60 s, and that rule refuses the step before the heat solver is asked, so
the fix it was written for (the world refusing as a whole when the heat part refuses) was no longer
tested: with the fix deleted the test still passed. The test now also takes a step that the 60 s
rule allows and the heat solver does not (0.5 m cells, 46.5 s, more than 1,024 substeps), and
checks that the fluids did not move. With the fix deleted it fails.

### The damaged-save sweep on a first-hour world (`1864a86`, `fb91621`)
The sweep of 002c (`Hostile.SaveFieldSweep`: overwrite every 4 bytes of a save with an extreme
value, seal it again, load it) ran on a world that had none of this spec's additions in it. So
the load checks written in stages C to G had only their own stage's tests behind them.
`Hostile.SaveFieldSweepFirstHour` runs the same sweep on a save that holds walls (306 faces),
ice 44 % melted, a machine in its cold band, a process machine with lots in its buffers and the
item, building and recipe tables, a tier belt with a path and hot lots on it, a pipe frozen
solid, a heat-traced pipe, a tank that has boiled and a tank 27 % frozen. The world check of
the hostile tests (`HostileWorldOk`) now also reads lot energies, frozen parts, tracing, the
vented and traced books, process machines and their buffers, belt tier numbers, machine cold
bands, the material table and the wall types.

Result: **37,163 changed saves, 21,477 refused cleanly, 15,686 loaded and finite, none loaded
into a bad world.** No loader needed a change. To see that the sweep can fail, I removed three
load checks in turn (never committed): the lots in a process machine's buffers (76 bad
loads), the frozen part of a pipe (24), a belt's tier numbers (26). It takes 6 seconds.

### Bad inputs to the new calls (`b34e959`)
The hostile tests of 002b and 002c attack the world of spec 002. `Hostile.FirstHourBadInputs`
does the same to what this spec added. Each of 300 seeds builds the first-hour world of the
sweep above and runs it for 60 ticks; before every step it makes four calls picked at random
from 22 kinds (offering lots to a process machine and taking them out, adding process
machines, pushing lots on a tier belt whole or in part, adding belts with a spoiled tier,
belt paths, walls, machines with spoiled thresholds, cold bands, machine heat, heat exchange
with a body, heat into tanks, heat tracing, making lots and setting their temperature, the
melted-part and face queries), with arguments picked at random from the worst there are: NaN,
infinities, negatives, a denormal, 1e300, the largest double, indices that do not exist,
boxes that are empty, inside out or the whole int32 range, cells at the ends of that range,
lots with a bad quantity, a bad energy, an unknown item or a hand-built composition. After
every call that did something the world must still save and load; after every step every
number it shows must be finite; at the end the loaded copy must hash the same.

Result: 72,000 calls, 7,674 of which did something. **No call crashed and none gave a number
that is not finite. One fault was found:**

- **A belt with an item table took a lot of an item the table does not have** (`PushInput` and
  `PushInputUpTo` did not look), and a save holding that lot was then refused on load: a world
  reached through the public calls that could not be loaded again. `SetItemTable` already
  refused a table smaller than the lots held, so the rule existed; the two push calls now
  apply it. A lot of no item at all (-1) is taken as before. Before the fix the test failed (its
  first twelve failing seeds were among the first 67); it passes after, and a direct check of the
  rule is in the same test.

## Benchmarks: old and new

Old is `main` as this run found it: one run at the start of the night. New is the tip of this
branch: the quietest of several runs. Mean milliseconds per tick over 300 ticks, serial /
parallel. Another agent was using the same PC all night, so timings moved by 10 to 30 % between
runs, and the old figures, being a single run, carry that noise too. The hashes did not move
between runs.

| Benchmark | Old hash | New hash | Changed in | Old ms | New ms | New / old |
|---|---|---|---|---|---|---|
| `hall` 1.0 m | `2ae3e2755276345c` | `48ce0d13b55ac712` | B | 0.176 / 0.116 | 0.139 / 0.076 | 0.79 / 0.66 |
| `hall` 0.5 m | `1e1d42c2028782bd` | `188713924d4397bb` | B | 1.98 / 0.556 | 3.48 / 0.766 | **1.76** / 1.38 |
| `large` 1.0 m | `97b5e833e5b85118` | `924bd0993bce556f` | B | 2.95 / 0.660 | 3.62 / 0.670 | 1.23 / 1.02 |
| `large` 0.5 m | `682ad632cbe4fabe` | `ad1e52559bc36c47` | B | 70.7 / 21.4 | 132 / 31.5 | 1.87 / 1.47 |
| `building` 1.0 m | new | `6adce6645c74d2ab` | C | | 0.067 / 0.042 | |
| `building` 0.5 m | new | `e102d68c6160ff72` | C | | 1.66 / 0.449 | |
| `fluid` | `7c18abd0c275f8c9` | `645d4657e4bfcbfd` | A | 0.55 | 0.54 | 0.98 |
| `fluid-resolve` | (same run) | (same run) | | 7.72 | 7.86 | 1.02 |
| `belt` | `548162e849387aea` | `548162e849387aea` | never | 0.155 | 0.168 | 1.08 |

Serial and parallel give the same hash in every pair. After stage B no hash moved again: walls,
the cold band, items, lot heat, belt tiers, process machines and phase change are each hashed
only where they are used.

**Against the budget of the spec:**
- `large` at 1 m, parallel, at most 1.0 ms: **0.67 ms. Met.**
- `hall` at most 1.5 times its time: at 1 m it is faster than before (0.79 and 0.66). **Met.**
- `hall` at 0.5 m, serial, is **1.76 times** its old time. If the budget was meant for 0.5 m
  as well, **this is over it**; parallel is 1.38. Where it goes: the 0.9 margin the spec asks for
  makes a 0.1 s tick 4 substeps at 0.5 m where it was 3 (a factor of 1.33), and the rest (1.32) is
  a cell that is 22 bytes instead of 18 and a flux worked out in double. At 1 m a tick is one
  substep either way. I did not try to win this back; it is the first question below.

Memory: 22.4 bytes a cell (was 18.4); `large` at 0.5 m 363 MB (was 298).

## API changes

I compared the declarations in `main`'s public headers with this branch by script (those written
on one line, which is nearly all of them): **no public call
changed its signature.** `FAAFluidTable::LoadFromJsonString` and `LoadFromFile` gained an
optional third argument (a component table). New calls were added beside old ones. What did
change is behaviour, listed first.

**Changed behaviour of existing calls**
- `FAAFluidTable::Add` refuses a fluid without a composition, and `fluids.json` must name one
  (A). `SetNodeComposition` refuses an empty composition (A).
- `FAASimWorld::Step`, `FAAHeatWorld::Step`, `FAAFluidSystem::Step`, `FAABeltSystem::Step`
  refuse a step longer than 60 s (the limit was a day), and the heat world one of more than
  1,024 substeps (A).
- `FAAHeatWorld::GetMaxStableDt` includes the 0.9 margin; `GetStabilityLimit` is the bare limit
  (B). `FAAMachine::CarryJoules` is always 0; the profile's buoyancy time is always 0 (one pass
  does everything) (B).
- `FAAHeatWorld::SetMaterial` keeps a cell's temperature, so its energy changes (B).
- `FAAHeatWorld::GetHeatCapacity(Box)` counts a cell of a material that melts as it is now
  (ice or water) (G).
- `FAABeltSystem::PushInput` and `PushInputUpTo` refuse a lot of an item the belts' item table
  does not have (H). Without an item table, or for a lot of no item, nothing changes.
- `FAABeltSystem::PushInput` refuses a lot the first belt will not take (too big for a slot or
  too hot), for belts added with a tier (F). Belts added the old way take what they took.
- `AALots::Merge`, `CanMerge`, `TryMerge` refuse lots of different items; `Split` keeps the item
  and divides the energy (E, F).
- Water in pipes and tanks freezes below 0 C and boils in tanks above 100 C. Anything that
  relied on water as a plain liquid at any temperature now meets ice: `Coupled.NoOvershoot`
  was such a test (G).
- **Save format**: version 9 (was 2 on `main`). 3 in A, 4 in B, 5 in C, 6 in D, 7 in E, 8 in F, 9 in G.
  Every older version is refused.

**New, by header**
- `AASimLimits.h`: `MaxStepSeconds` is 60 (was 86,400); new are `MaxConductionSubsteps`, `MaxComponents`,
  `MaxWallTypes` and wall thickness limits, the process limits (`MaxItems`, `MaxRecipes`, ...),
  belt tier limits, `MinMeltingPoint`, `MaxLatentHeat`.
- `AASimLot.h`: `AALots::TryMerge`; `FAALot::Item`, `FAALot::Energy`; `AALots::Serialize`,
  `AALots::AppendHash`. The old `Merge` is kept and marked as old.
- `AASimHeat.h`:
  energy (`GetEnergy`, `GetCellHeatCapacity`, `GetCellEnergyAt`, `GetBytesPerCell`,
  `StabilityMargin`, `GetStabilityLimit`);
  walls (`FAAWallType`, `FAAWallTable`, `EAAAxis`, `SetWallTypes`, `SetWalls`, `ClearWalls`,
  `SetWall`, `ClearWall`, `GetWall`, `SetWallsAround`, `NumWallFaces`, `GetFaceConductance`);
  cold (`EAAMachineState::Frozen`, `FAAMachineThresholds`, `AddMachine(Box, Watts, Thresholds,
  Body)`, `SetMachineColdBand`, `FAAMachine::TCold`, `TFreeze`, `TFreezeReset`, `HotFactor`,
  `ColdFactor`, `FreezeCount`, `FAAHeatStats::NumFrozen`);
  process heat (`AddMachineHeat`); bodies (`ExchangeWithCell`, `GetEnergyFromBodies`);
  melting (`FAAMaterial::MeltingPoint`, `LatentHeatFusion`, `SolidSpecificHeat`,
  `GetMeltedFraction`).
- `AASimProcess.h` (new file): `FAAItem`, `FAAItemTable`, `FAABuildingType`,
  `FAABuildingTable`, `FAARecipe`, `FAARecipeTable`, `FAAProcessMachine`, `FAAProcessSystem`,
  `EAAProcessState`.
- `AASimBelt.h`: `FAABeltTier`, `FAABeltTierTable`, `AddBelt(From, To, Tier, Length)`,
  `SetItemTable`, `SetComponentCount`, `SetBeltPath`, `GetLotCell`, `GetBeltCapacity`,
  `GetBeltCapacityKgPerMinute`, `GetBeltSlotVolume`, `BeltTakes`, `PushInputUpTo`,
  `ExchangeHeat`. The old `AddBelt(From, To, LotsPerMinute, Length)` is kept.
- `AASimFluid.h`: `FAAFluid::Composition`, `MeltingPoint`, `LatentHeatFusion`, `BoilingPoint`,
  `LatentHeatVaporisation`; `SetComponentCount`; `FAAFluidNode::Frozen`;
  `FAAFluidSegment::Frozen`, `TraceWatts`, `TraceSetpoint`, `IsBlocked`; `AddNodeHeat`,
  `GetNodeHeatCapacity`, `SetSegmentHeatTrace`, `GetEnergyTraced`, `GetVolumeVented`,
  `GetEnergyVented`.
- `AASimWorld.h`: `FAASimWorld::Processes`, `SetComponentTable`. The step order is fluids,
  exchangers, heat, process machines, belts, belt heat.
- `AASimScenarios.h`: `BuildBuilding`, `Build(Name, World, Materials, Walls, Params, Info)`,
  `NightAmbient`, `FAAScenarioInfo::NumWallFaces`.
- Data files: `walls.json`, `machines.json`, `items.json`, `recipes.json`, `belts.json` (new);
  `components.json` (seven added at the end), `fluids.json` (compositions, water's phase
  points), `materials.json` (water).
- Harness: `sim.ps1 -Scenario building`; `sim.json` fields `bytes_per_cell`, `wall_faces`,
  `machines_frozen`; `build.ps1 -Analyze`; `test.ps1 -Stomp`.

## Guesses made

Each stage section has its own list with the reasons. The ones that shape the game most:

1. **Energy in double, temperature in float** (B). 22.4 bytes a cell.
2. **Walls use the same scale factors as materials** (C, as the spec says), and so hardly
   insulate between two air cells; what they do is stop warm air rising.
3. **A frozen machine cannot thaw itself**, and slowing in the cold feeds on itself (D).
4. **`idle_watts` stands in for fuel and power** (E). Without it nothing brings a cold kiln into
   its window.
5. **Parts need not be whole** (E): a batch makes 0.91 of a bloom.
6. **One lot per slot stays** (F), so a lot is at most a slot's volume, and belt throughput by
   volume is slot volume times slots a minute.
7. **Lots exchange heat only while on a belt that has a path** (F); waiting lots and lots in
   machine buffers keep their heat.
8. **Slush flows** and ice does not pile up; a pipe blocks when more than half frozen, as the
   spec says (G).
9. **Water cells have one conductivity and do not convect** (G).
10. **All numbers in the new data files are placeholders**, marked as such in each file.

## Questions for the lead

1. **Does the 1.5x budget for `hall` cover 0.5 m cells?** At 1 m the hall is faster than
   before; at 0.5 m serial it is 1.76x (parallel 1.38x), a third of that from the 0.9 margin
   alone. If it must come down: a margin of 0.93 would give 3 substeps again at 0.5 m; AVX
   would halve the row work; or the budget is for 1 m. Your call.
2. **Should walls be scaled differently from materials?** As built, brick, timber and an
   insulated panel differ by a few percent in what they do to a room, because the air beside
   them is the larger resistance at game scale.
3. **Doors and draughts.** An open door does almost nothing until air moves through openings.
   That is the room-and-opening network, out of scope here; until then doors are decoration.
4. **Fuel.** Is `idle_watts` acceptable as the stand-in, or should the first-hour recipes burn
   charcoal for heat already?
5. **Whole pieces.** Should parts be whole numbers (with the remainder kept in the machine), or
   is 0.91 of a bloom fine?
6. **Waiting lots keep their heat.** Should lots in buffers and at belt ends cool as well? It
   would need a place for each buffer in the cell world.
7. **Belt heat exchange.** 5 W/K per metre of belt heats the air beside a hot belt by hundreds
   of kelvin, because game air holds so little heat. Smaller figure, or exchange with a box of
   cells instead of one?
8. **Old calls.** `AALots::Merge` and the old `AddBelt` are kept so that `main`'s code builds.
   Remove them once 003b is merged?
9. **Cooling ponds.** Water cells do not convect and have one conductivity for ice and water.
   Good enough for the first hour, or should liquid water mix like air does?
10. **Steam.** Boiled-off water is vented and counted. When steam networks come, the vented
    books (`GetVolumeVented`, `GetEnergyVented`) are where they would take over.
11. **The 60 s step limit and its old test**: see the gap in stage H. Are there other places
    where a new, earlier refusal hides an older rule? I looked at the 17 fixes in the undo table
    and found this one only.

## Not done, and what I am less sure of

- **Nothing of the spec was left out.** Stage H was "only if time remains"; it is done.
- **Timings are noisy.** The other agent's work shared the PC. Hashes are exact; milliseconds
  are good to 10 to 30 %.
- **AddressSanitizer still does not watch the heap.** The stomp allocator does, and found
  nothing, but it is a different tool: it sees overruns past the end of a block and use after
  free, not every kind of heap error. I did not retry `-ansimalloc` under AddressSanitizer,
  which 002b found dies while the editor starts.
- **The undo table covers each fix once**, by its most direct undo. A fix with several checks
  (the save loader has dozens) was undone at three of them.
- **Phase change is the newest code.** It was written last, in the shortest time of the big
  stages, and two of the four things stage H found were in it.
  Its tests pass and the differential tests of stage H run melting, freezing and a frozen pipe
  through serial, parallel and save and load, and the sweep and the bad-input test run on a
  world with ice, a frozen pipe and a boiled tank in it. Still: if something in this branch
  deserves a second look in
  review, it is `AASimFluid.cpp`'s `Advect` and the exchanger code on melting cells.
- **The bad-input test is random, not exhaustive.** It makes 72,000 calls over 22 kinds; nine in
  ten are refused, which is the point, but it means the states it reaches are the ones a few
  thousand accepted calls give. Removal in the middle of a flow (belts, pipes, process
  machines) is not among its calls: process machines cannot be removed at all yet.
