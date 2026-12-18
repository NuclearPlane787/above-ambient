# 002 — Simulation core (overnight, staged)

Goal: build the headless simulation core in `AASim`, stage by stage, in the order below. Each
stage is plain C++ with tests and benchmarks. No rendering, no maps, no Content.

Owner: agent a (worktree `C:\Dev\AboveAmbient-wt\a`, branch `spec/002-sim-core`).
Content owner: no.

## How this run works
- **Unattended overnight run. Hard stop: 10:40 KST.** At 10:40, whatever the state, finish the
  report and push. Shane reads it at 11:00.
- Work the stages **in order**. A stage is done when its tests pass through the harness. Commit at
  the end of each finished stage (`Stage X: ...`) and push, so a crash loses at most one stage.
- Do not start a stage you cannot reasonably finish before 10:40. If time runs out mid-stage,
  either finish it cleanly or revert that stage's unfinished code, so the branch always builds and
  every test passes. Describe unfinished work in the report.
- Do not wait for answers. Make the safest reasonable choice, write it under "Guesses made", carry on.
- Everything placeholder (component lists, numbers) is marked as such in code and data: real
  game content comes later from Shane.

## Read first
`AGENTS.md` (all of it, including machine etiquette), `docs/design.md`, `docs/sim-model.md`,
`docs/reports/001-project-setup.md`, `Tools/harness/README.md`.

## May touch
`Source/AASim/**`, `Source/AboveAmbient/Private/AASimRunCommandlet.cpp` and its header, the two
`Source/*.Target.cs` files (step 0 only), `Data/*.json` (new files), `Tools/harness/sim.ps1`,
`Tools/harness/README.md`, `docs/reports/002-sim-core.md`, `docs/reports/002/`.

## Must not touch
Everything else, including `Content/`, `Config/`, `docs/design.md`, `docs/decisions.md`,
`docs/sim-model.md`, `AGENTS.md`.

## Step 0 — Compiler pin
If MSVC 14.50 is installed in Visual Studio 2026, change `CompilerVersion` in both `Target.cs`
files from `"Latest"` to that exact version and confirm the build uses it. If not, leave
`"Latest"` and say so in the report.

## Stages
### Stage A — Heat solver (from `docs/sim-model.md`)
1. **Data model** (`AASim`, Core only, no UObjects):
   - World of chunks, 16 x 16 x 16 cells each, chunks created on demand. Cell size is a world
     parameter: 1.0 m and 0.5 m must both work.
   - Per cell: temperature (kelvin, float) and a material index. Materials load from
     `Data/materials.json`: name, density, specific heat, conductivity, and an `isSolid` flag.
     Start with air, steel, concrete, copper, insulation. Values are game-scaled per `sim-model.md`
     (keep real ratios between materials; document the scale factor in the JSON).
   - Machines: an axis-aligned box of cells, waste heat in watts, `TWarn`, `TTrip`, `TReset`.
     State: running (with a 0..1 speed factor that falls linearly from TWarn to TTrip) or tripped.
     Tripped machines make no heat and restart below `TReset`.
   - Ambient temperature per world (a single value is fine for now).
2. **Step(dt)**, fixed tick, in this order: sources, conduction, buoyancy, ambient loss, machine
   response, exactly as in `sim-model.md`. Explicit conduction with automatic substeps so that
   `dt_sub <= dx^2 / (6 * alpha_max)`. Double-buffer temperatures so the result never depends on
   cell or chunk update order.
3. **Sleeping chunks.** A chunk whose largest change stays below a threshold for N steps sleeps,
   and wakes when a neighbour or a machine in it changes. Sleeping must not change results beyond
   the tolerance stated in the tests.
4. **Parallelism.** Chunks may be stepped with `ParallelFor`, but results must be bitwise identical
   to the serial path (double-buffering makes this possible). Keep a serial switch for tests.
5. **Queries:** temperature at a cell, mean temperature over a box, machine state, total stored
   heat energy.

**Tests** (names start with `AASim.Heat.`)
At least these, each with a stated tolerance:
- Closed insulated box, no losses: total energy is conserved.
- Point source in a symmetric box: the field is symmetric.
- 1D rod between two fixed temperatures: steady state matches the analytic linear profile.
- Stability: 100,000 steps at the largest allowed dt never produce NaN or blow-up.
- Buoyancy: a warm blob's centre of heat moves upward.
- Ambient loss: an open warm region relaxes exponentially toward ambient.
- Trip hysteresis: a machine slows, trips, cools, restarts, and doesn't flicker.
- Sleeping on vs off: same result within tolerance.
- Determinism: two runs are bitwise identical, serial vs parallel too.
- Both cell sizes (1.0 m and 0.5 m) for at least conservation and stability.

**Benchmarks** (`sim.ps1`, extend it)
Scenarios, each run at 1.0 m and 0.5 m cells, serial and parallel:
- `hall`: a 64 x 64 x 16 m hall, concrete floor, steel walls, 50 machines.
- `large`: 256 x 256 x 32 m, 1,000 machines spread in clusters, with open sky above.
Report mean and p99 ms per tick, active vs sleeping chunk counts, and memory. Every benchmark
run has a tick cap and a timeout (AGENTS.md). Target, to compare against, not to fail on:
`large` at 1.0 m under 10 ms per tick parallel.

**Stage A acceptance**
- `build.ps1` passes. `test.ps1 -Filter AASim` passes, all tests listed above included.
- `sim.ps1` runs all benchmark scenarios and writes `out/sim.json`.
- One picture for the report: a horizontal slice through the `hall` scenario after warm-up,
  written as a PNG heat map straight from the sim data (no Unreal rendering needed), into `docs/reports/002/`.


### Stage B — Fluid networks
Pipes like a factory game's, but solved properly (Satisfactory's fluids are known for sloshing and
unpredictable throughput; ours must be deterministic and explainable).
- A fluid network is a graph: pipe segments (capacity in m3/min, length, height change), junctions,
  sources (extractors), sinks (consumers), pumps (add head), and buffers (tanks with volume).
- Each tick, solve flows per network: respect pipe capacities, fill and drain buffers, and limit
  upward flow by available head. Same inputs give the same flows; no oscillation in steady state.
- A fluid carries a temperature, so pipes move heat. Fluids are defined in `Data/fluids.json`
  (water, coolant oil; density, specific heat; placeholder values).
- Tests (`AASim.Fluid.`): mass conservation; capacity limits; a buffer fills then drains; a pump
  lifting fluid up a height; a split junction shares flow evenly and deterministically; steady state
  stays steady over 100,000 ticks; networks merge and split when pipes are added or removed.
- Benchmark: 100 networks of 200 segments each.

### Stage C — Heat exchange between fluids and the world
- A heat exchanger links a fluid network to a box of cells in the heat world (and a radiator
  links one to the outside air). Heat moves by `Q = U * A * (T_cell - T_fluid)`.
- Tests (`AASim.Coupled.`): energy is conserved across the two systems; a coolant loop with a
  radiator keeps a machine below `TTrip` when the same machine without it trips.

### Stage D — Materials as compositions
The purity system from `docs/design.md` notes, data model only.
- A `Lot` is a quantity plus a composition: a small sparse list of (component id, fraction) that
  sums to 1. Components are defined in `Data/components.json` (a handful of placeholder Earth
  minerals and elements, marked placeholder).
- Operations: merge lots (weighted average), split a lot, a separator step (input lot plus per-
  component recovery rates gives a product lot and a tailings lot, with mass conserved per
  component), "nines" of purity for a component (e.g. 99.9% gives 3), and grade bands for grouping.
- Fluids from Stage B may carry a composition too (mixing at junctions).
- Tests (`AASim.Lot.`): conservation per component through merge, split and separation; fractions
  always sum to 1 within tolerance; nothing ever reaches exactly 100%; determinism.

### Stage E — Item transport (belts)
- Belts as a graph of segments with speed (items/min) and length; splitters, mergers, inputs,
  outputs. Belts carry lots (Stage D), in order, with backpressure when an output is blocked.
- Tests (`AASim.Belt.`): throughput equals the slowest segment; splitters alternate fairly and
  deterministically; backpressure stops upstream; lots arrive in the order they entered.
- Benchmark: 10,000 belt segments carrying lots.

### Stage F — Save and load
- Serialize the whole `AASim` world (heat cells, machines, fluid networks, belts, lots) to a
  versioned binary format, and load it back.
- Tests (`AASim.Save.`): save, load, then step N ticks gives bitwise the same result as stepping
  N ticks without saving; loading an unknown version fails cleanly.

### Stage G — Performance pass
Only if time is left: profile the heat solver and optimize the hot loop (memory layout, SIMD,
sleeping). Results must stay bitwise identical to before; record before and after in the report.

## Out of scope
GPU, real airflow (fans, air pressure), rendering, gameplay, Content, real game data (all data files are placeholders).

## Report
`docs/reports/002-sim-core.md`, updated at the end of every finished stage: per stage what's done
and not done, test list with tolerances, benchmark tables, the heat-map picture, problems, guesses,
and a recommendation on cell size backed by the numbers. Start the report with a five-line summary
of which stages finished.
