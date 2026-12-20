# 003a — Simulation for the first hour (overnight, staged)

Goal: the sim features the first playable hour needs (exact energy books, walls on cell faces,
machines that slow in the cold, Era 1 recipes, belts by volume, hot lots, phase change), plus the
carry-overs from the 002c review. Plain C++ in `AASim` with tests and benchmarks. No rendering,
no maps, no Content.

Owner: agent a (worktree `C:\Dev\AboveAmbient-wt\a`, branch `spec/003a-sim-first-hour`).
Content owner: no. MCP: not needed (port 8001 if you ever start the editor).

## How this run works
- **Unattended overnight run. Hard stop: the time in Shane's prompt (default 10:40 KST, Monday
  21 December 2026).** At the hard stop, whatever the state, finish the report and push.
- Work the stages **in order**. A stage is done when its tests pass through the harness. Commit at
  the end of each finished stage (`Stage X: ...`) and push, so a crash or a usage limit loses at
  most one stage.
- Do not start a stage you cannot reasonably finish before the hard stop. If time runs out
  mid-stage, finish it cleanly or revert that stage's unfinished code, so the branch always builds
  and every test passes. Describe unfinished work in the report.
- Do not wait for answers. Make the safest reasonable choice, write it under "Guesses made", carry on.
- Placeholder numbers are marked as such in code and data; real content comes later from Shane.
- Tests first for every change; failing first where it is a fix.
- **Agent b works on spec 003b at the same time**, writing game code against the AASim API as it is
  on `main`. Keep that API working where you can: add calls rather than change old ones. Every
  change to a public call goes in the report under "API changes", with its replacement.

## Read first
`AGENTS.md` (all of it), `docs/design.md`, `docs/decisions.md` (the entries of 2026-12-20),
`docs/sim-model.md`, `docs/reports/002-sim-core.md`, `docs/reports/002b-sim-verification.md`,
`docs/reports/002c-sim-fixes.md`, `Tools/harness/README.md`.

## May touch
`Source/AASim/**`, `Source/AboveAmbient/Private/AASimRunCommandlet.cpp` and its header,
`Data/*.json`, `Tools/harness/build.ps1`, `test.ps1` and `sim.ps1` and their rows in
`Tools/harness/README.md`, `docs/reports/003a-sim-first-hour.md`, `docs/reports/003a/`.

## Must not touch
Everything else: the rest of `Source/AboveAmbient/`, `Content/`, `Config/`, the other harness
scripts (including `_common.ps1`), `docs/` apart from your report, `AGENTS.md`, agent b's worktree.

## Stages

### Stage A — Carry-overs from the 002c review (lead's answers: implement them)
1. Fluid above zero volume must have a valid composition, or it is refused (the rule for lots).
2. A composition may name only components in the component table; the table holds at most 1,024.
3. `AALots::Merge` must say when it refuses: add a call that reports merged or refused (for example
   `bool TryMerge(const FAALot& A, const FAALot& B, FAALot& Out)`) and move every caller to it, so
   no caller can drop a lot by accident.
4. A step is at most 60 s and needs at most 1,024 conduction substeps; a step that would need more
   is refused and changes nothing.
5. Keep the 1e6 K stop and negative machine watts (both are now decisions).

### Stage B — Energy-based heat solver with exact books
- Cells store energy (joules above 0 K), not temperature; temperature is derived from it. Keep
  energy in double unless you can show float keeps the books (at typical cell energies a small
  flux vanishes in float). Report memory per cell and speed for your choice.
- Conduction moves heat in joules across each face: one coefficient per material pair (the two
  half-cells in series), the same amount taken from one cell and given to the other. Put the
  heat-world and whole-world tolerances back to 1e-9 relative, or the tightest that holds, with
  the reason.
- Choose the substep with a margin (0.9) under the stability limit, so conduction alone can never
  take a cell below 0 K; test at the margin.
- Every heat hash changes once: list old and new. Serial and parallel stay bitwise identical.
  Results need not match across different PCs (decision of 2026-12-20).
- Perf budget: `large` at 1 m, parallel, at most 1.0 ms per tick (about 0.67 now); `hall` at most
  1.5x its current time.

### Stage C — Walls on cell faces
- Any face between two cells can carry a wall. Wall types load from a new `Data/walls.json`
  (placeholders, game-scaled with the same factors as materials: brick 240 mm, timber plank 50 mm,
  sheet steel 2 mm, insulated panel 100 mm), each with thickness and conductivity.
- A wall conducts across its face in series with the two half-cells and blocks buoyancy through
  that face. In this stage a wall is a resistance only; its heat capacity can come later (say so).
- Floors and roofs are walls on Z faces. A face with no wall is open, as now. Calls to set and
  clear one face and a rectangle of faces (a 4 x 4 m wall is 16 faces).
- Walls are saved, checked on load and hashed.
- Tests: steady heat through each wall type matches U x A x dT within 5%; a closed 4 x 4 x 3 m room
  with a 10 kW machine at -15 °C ambient reaches the temperature a hand calculation from the
  model's coefficients predicts, within 10%; one face opened (a door) lowers it; warm air does not
  rise through a wall on a Z face.
- New benchmark: a small walled building at night.

### Stage D — Machines feel the cold
- Each machine gets a cold band beside the hot one: below `TCold` it slows linearly, at `TFreeze` it
  stops, and it restarts only above `TFreeze` plus a reset margin (hysteresis, like the hot side).
  Speed = hot factor x cold factor, exposed as 0..1. Placeholder defaults in data.
- Tests: the speed curve, hysteresis, and a machine in a room that cools overnight slowing, then
  recovering when heated.

### Stage E — Items and Era 1 recipes
- An item table (`Data/items.json`): each item is bulk (quantity in kg, with a bulk density) or a
  part (quantity in pieces, with mass and volume per piece). A lot carries its item, quantity,
  composition and (stage F) temperature. Placeholder items for Era 1.
- A recipe (`Data/recipes.json`) is a process step: building type, inputs (item and amount per
  batch), a temperature window at the machine, batch time, outputs and byproducts, and heat per
  batch (joules; negative takes heat). Mass is conserved by component; vented gases are booked.
- A process machine has input and output buffers of lots. It runs batches while its inputs are
  there, its temperature is in the window and there is room for outputs; its speed follows the
  machine speed factor and its heat follows the recipe.
- The Era 1 recipes, with placeholder numbers (ore names may change later):

  | Recipe | Building | In | Out | Heat |
  |---|---|---|---|---|
  | Charcoal | Kiln | timber | charcoal + wood gas | gives off heat |
  | Bricks | Kiln | clay | bricks | long, steady firing |
  | Quicklime | Kiln | limestone | quicklime + CO2 | takes heat; needs fuel |
  | Crushed ore | Crusher | hematite | crushed hematite | |
  | Iron bloom | Shaft furnace (bloomery) | crushed hematite + charcoal | iron bloom + slag | biggest heat source; works around 1,200 °C |
  | Wrought iron | Press | iron bloom | wrought iron bar | hammering squeezes out slag: the first purity step |
  | Iron plate and rod | Press | wrought iron bar | plate, rod | slower when cold |
  | Annealed copper | Kiln | native copper | soft copper | |
  | Copper wire | Press | soft copper | wire | hardens it again: an anneal loop |
  | Frame | Assembler | plate + rod | frame | |
  | Coil | Assembler | wire + plate | coil | |

- Tests: mass books close for every recipe; a line of crusher, bloomery and press makes wrought
  iron from hematite and charcoal; a cold machine runs slower; outside its window a machine stops.

### Stage F — Belts by volume, and hot lots
- A belt tier has a cross-section (m3 of load per metre) and a speed (m/min); its capacity is their
  product in m3/min. Bulk lots take mass / bulk density; parts take pieces x volume per piece.
  Report capacity as kg/min of a given item. Redo the belt limits in `AASimLimits.h` in these units.
- Lots carry temperature (as energy). A lot on a belt exchanges heat with the cells it passes
  (placeholder U x A per metre); a lot entering a machine brings its heat in (hot charging).
- Each belt tier has a maximum lot temperature; a hotter lot is not taken onto it and waits.
  Placeholder tiers: a normal belt (max 80 °C) and a hot belt (max 700 °C).
- Tests: the same belt moves close to ten times the mass of crushed hematite as of charcoal; a hot
  bloom warms the cells along a hot belt; a normal belt refuses it.

### Stage G — Phase change, water first
- Materials and fluids may have a melting point and latent heat of fusion; fluids also a boiling
  point and latent heat of vaporisation. Latent heats use the same game factor as specific heat.
- Water as cell material (ice, water) and as a fluid: in a pipe or tank, water below 0 °C freezes
  as energy leaves; a segment more than half frozen blocks flow until it thaws; heat on a segment
  (heat tracing) keeps it liquid. Water above 100 °C in a tank turns to steam as energy enters; for
  now the steam is vented and booked (no steam networks yet).
- Tests: melting a 1 m3 ice block takes exactly the latent plus sensible heat; a pipe at -15 °C
  freezes and blocks; a heat-traced pipe keeps flowing; a tank boils and vents with the books closed.

### Stage H — Verification (only if time remains)
- 002b method 2 (differential: serial vs parallel bitwise, sleeping vs not within tolerance,
  1 m vs 0.5 m on a smooth case within a stated tolerance) and method 4 (extremes: 0 K, very hot
  sources, a single cell, a world spanning many chunks in every direction).
- MSVC static analysis on `AASim`; fix real warnings.
- AddressSanitizer on heap memory (for example with the engine's ANSI allocator); report whether
  heap errors are now caught.
- For the 002c fixes whose code still exists after stage B (lots, fluids, belts, saves): undo each
  fix locally, run its test, confirm it fails, restore. Report the table; commit nothing of the undo.

## Out of scope
The room-and-opening airflow network (it gets its own spec), steam networks, geology, structural
load, GPU work, any game code, maps or Content.

## Acceptance (for every finished stage)
`build.ps1` and `build.ps1 -Target Game` pass; `test.ps1` passes with nothing compiled out;
`sim.ps1` runs every benchmark, including the new ones; at the end the AddressSanitizer run is
clean. Saves get a new version where the format changes; older versions are refused (allowed until
the first build players touch, decision of 2026-12-20).

## Report
`docs/reports/003a-sim-first-hour.md`: each stage done, partial or not started; tests; a benchmark
table (old and new hashes and timings); API changes; guesses made; questions for the lead.
