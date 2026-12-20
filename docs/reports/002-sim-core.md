# 002 — Simulation core: report

Agent a, branch `spec/002-sim-core`, night of 2026-12-19.

## Summary
- **All stages finished, A to G**, each committed and pushed. 58 tests pass through the harness and all 11 benchmark runs complete. A review afterwards found 8 bugs, all fixed, one of them by rewriting the first rule of the fluid solver (see "Review after the stages").
- **Step 0:** MSVC 14.50 is not installed in Visual Studio 2026, so `CompilerVersion` stays `"Latest"` (builds with 14.52.37032).
- **A to C (heat, fluids, heat exchange):** `large` at 1.0 m takes 0.68 ms per tick in parallel (target: under 10 ms); 100 fluid networks of 200 segments take 0.52 ms; a coolant loop with a radiator keeps a machine at 308 K that trips without it.
- **D to F (compositions, belts, save and load):** every component is conserved to 7e-15 through 20,000 random operations; 10,000 belt segments carrying 40,000 lots take 0.15 ms; a loaded world continues bit for bit.
- **G (performance pass):** heat is up to 2.2 x faster with the same bits (`large` at 0.5 m in parallel did not improve: it is limited by memory), fluid spikes fell from 28 ms to 5 ms (12 ms after the later solver rewrite). **Cell size: use 1.0 m** (0.5 m costs 31 x the time and 8 x the memory on `large`).

## Step 0 — Compiler pin
`C:\Program Files\Microsoft Visual Studio\18\Community\VC\Tools\MSVC` holds only `14.52.37025`.
Visual Studio 2022 has 14.38 and 14.44. No 14.50 anywhere, so nothing was changed in the two
`Target.cs` files. `build.ps1` reports "Using Visual Studio 14.52.37032 toolchain".

## Stage A — Heat solver

### What is done
Everything in the stage.

- **Data model** (`Source/AASim/Public/AASimHeat.h`). `FAAHeatWorld` is a sparse set of
  16 x 16 x 16 cell chunks, created when a cell is first written. The cell size is a setting;
  1.0 m and 0.5 m are both tested. Each cell has a float temperature in kelvin and a material
  index. Machines are boxes of cells with waste heat, `TWarn`, `TTrip`, `TReset`, a state
  (running or tripped) and a 0..1 speed. One ambient temperature per world.
- **Materials** load from `Data/materials.json` (air, steel, concrete, copper, insulation, plus
  one more placeholder, see Guesses). The file holds real-world values and two scale factors that
  the loader applies; the factors and what they mean are written in the file.
- **Step(dt)** runs sources, conduction, buoyancy, ambient loss, machine response, in that order.
  Conduction is explicit with automatic substeps, `dt_sub <= dx^2 / (6 alpha_max)`. Temperatures
  are double-buffered.
- **Sleeping chunks**, with wake-up by neighbours, machines and any write to the chunk.
- **Parallelism** with `ParallelFor` over chunks, and a serial switch. Same bits either way.
- **Queries:** temperature at a cell, mean over a box, machine state, total stored heat energy,
  plus energy put in by machines and energy lost to ambient.
- **Benchmarks:** `sim.ps1` runs `hall` and `large` at both cell sizes, serial and parallel.
- **Picture:** `sim.ps1 -HeatMap` writes a PNG straight from the sim data.

Not done: nothing from the stage's list. Stage G looked at the hot loop again.

### Harness results
| Check | Result |
|---|---|
| `build.ps1` | BUILD OK (35 s from nothing, 2 to 9 s after a change) |
| `test.ps1 -Filter AASim` | at the end of stage A: 21 run, 21 passed (16 `AASim.Heat.*`, 5 `AASim.World.*`). Now: 58 run, 58 passed, 31 s |
| `sim.ps1` | all runs completed (8 heat runs at the end of stage A; 11 with fluids and belts), `out/sim.json` written, about 1 minute |

### Tests and their tolerances
Measured values are what the tests logged on this PC.

| Test (`AASim.Heat.`) | What it checks | Tolerance | Measured |
|---|---|---|---|
| `EnergyConserved.Cell1m`, `.Cell05m` | Closed insulated box (2 x 2 x 2 chunks, five materials, a hot and a cold blob), 2,000 steps: total energy unchanged | relative change <= 1e-9 | 1.3e-11 (1 m), 1.1e-12 (0.5 m) |
| same | Same box with a 3 kW machine: stored energy rises by what the machine reports | mismatch <= 1e-5 of the heat added | 4.5e-7 (1 m), 1.1e-9 (0.5 m) |
| `PointSourceSymmetric` | Source in the middle of a 32-cell cube: mirror in x, y, z and swap of x and y | none: equal bit for bit | 0 K. With buoyancy on, z is rightly not symmetric (1.0 K) |
| `RodSteadyStateLinear` | Copper rod across two chunks, ends held at 300 K and 400 K | 0.001 K from the straight line | 0.00003 K |
| `Stability.Cell1m`, `.Cell05m` | 100,000 steps at the largest dt that needs one substep (0.1437 s at 1 m, 0.0359 s at 0.5 m), mixed materials, a 20 kW machine | every temperature finite and inside the range the scene started in (180 K to 420 K) | min 263.2 K, max 299.0 K (1 m) and 339.5 K (0.5 m) |
| `BuoyancyMovesHeatUp` | Warm blob in a column of air, 30 s | centre of heat rises >= 1 m; with buoyancy off it moves <= 0.01 m | 2.97 m (1 m cells), 2.96 m (0.5 m cells); 0.00000 m with buoyancy off |
| `AmbientLossExponential` | Block of warm air open on six sides cools like `exp(-t / tau)` over two time constants | within 2 % of the starting excess | 0.5 % at both cell sizes |
| same | Loss in watts is the same at both cell sizes | 0.5 % | 0.19 % |
| `TripHysteresis` | A machine heated by a neighbour slows, trips, stays tripped between `TReset` and `TTrip`, restarts below `TReset` | exactly 2 state changes in the run; at least 200 steps tripped below `TTrip` | 2 changes; 5,405 steps; restart at 319.99 K (`TReset` 320 K) |
| `SleepingMatchesAwake` | 5 x 3 chunks, three machines, 4,000 steps, sleeping on vs off | no cell differs by more than 0.05 K; machines in the same state | 0.0000 K, with 32 % of chunk steps skipped (0.002 K and 51 % before the wake rule was fixed; see the review, 2) |
| `SleepingKeepsSlowDrift` | One machine warms a slab for 1,000 s and cools for 1,000 s, sleeping on vs off | 0.05 K | 0.0000 K (the chunks rightly stay awake) |
| `SleepAndWake` | An idle world sleeps after `SleepAfterSteps`; a write wakes the chunk and its neighbours; spreading heat wakes more; switching a machine on wakes its chunk | exact counts | pass |
| `Deterministic` | `hall` at both cell sizes, sleeping on and off: two parallel runs and one serial run | none: state hashes equal | equal |
| `Substeps` | A step of 4 x the limit takes 4 substeps and gives the same bits as 4 small steps; a 0.1 s tick takes 1 substep at 1 m and 3 at 0.5 m | none: 0 K | 0 K |
| `MaterialsLoad` | The data file loads; ratios between materials are the real ones; broken files are refused with a message | 1e-3 relative | pass |
| `Queries` | Cells outside chunks read as ambient; mean over a box; total energy; chunks at negative coordinates | 1e-3 K, 1e-9 relative | pass |

"Both cell sizes for at least conservation and stability": conservation, stability, buoyancy,
ambient loss, determinism, substeps and queries all run at 1.0 m and 0.5 m.

### Benchmarks
`sim.ps1` (300 ticks of 0.1 s per run from a cold start, sleeping on, 14 worker threads).
These are the numbers from the end of stage A. Stage G made most of them faster; its section has
the current ones.
Each run has a tick cap and a time cap; the whole process has a timeout.

| Scenario | Cell | Threads | Mean ms/tick | p99 ms/tick | Chunks awake (mean) / total | Asleep at end | Sim memory |
|---|---|---|---|---|---|---|---|
| hall | 1.0 m | serial | 0.27 | 0.36 | 16 / 16 | 0 | 1.2 MB |
| hall | 1.0 m | parallel | 0.15 | 0.22 | 16 / 16 | 0 | 1.2 MB |
| hall | 0.5 m | serial | 3.62 | 4.20 | 128 / 128 | 0 | 9.5 MB |
| hall | 0.5 m | parallel | 0.79 | 1.08 | 128 / 128 | 0 | 9.5 MB |
| large | 1.0 m | serial | 7.27 | 7.78 | 507 / 512 | 0 | 37.8 MB |
| **large** | **1.0 m** | **parallel** | **1.20** | **1.43** | 507 / 512 | 0 | 37.8 MB |
| large | 0.5 m | serial | 97.4 | 109.8 | 3,582 / 4,096 | 255 | 298 MB |
| large | 0.5 m | parallel | 20.9 | 24.1 | 3,582 / 4,096 | 255 | 298 MB |

Target was `large` at 1.0 m under 10 ms per tick in parallel: it took 1.2 ms here, and takes
0.68 ms after stage G.

Notes on reading the table:
- `large` has 2.1 million cells at 1.0 m and 16.8 million at 0.5 m.
- At 0.5 m a 0.1 s tick needs 3 conduction substeps (copper sets the limit), so 0.5 m costs
  8 x the cells times about 2 x the passes: 17 x in parallel, 13 x serial.
- Memory is what the sim allocated, counted by the sim itself (75 KB per chunk). The process
  figure in `sim.json` is not reliable, because the allocator reuses memory between runs.
- From a cold start nearly every chunk of `large` is awake: the 40 machine clusters cover most of
  the map and all of them are warming up. Sleeping pays off in idle regions (see
  `SleepingMatchesAwake`, where it skips a third of the work), not in this scene.

### Heat map
A horizontal slice through the machines of `hall`, 1.5 m above the ground, after 6,000 ticks
(10 minutes of sim time). Made by
`sim.ps1 -Scenario stub -Ticks 100 -HeatMap docs\reports\002\hall-slice-05m.png -HeatMapCell 0.5 -HeatMapTicks 6000`,
straight from the sim's temperatures. Colours run from ambient 263 K (dark blue) to the trip
temperature 363 K (pale yellow), as on the bar along the bottom. Machines have five power levels
from 10 to 42 kW, which is why they differ.

0.5 m cells:

![Hall slice, 0.5 m cells](002/hall-slice-05m.png)

1.0 m cells:

![Hall slice, 1.0 m cells](002/hall-slice-1m.png)

After those 10 minutes:

| | 1.0 m cells | 0.5 m cells |
|---|---|---|
| Machine temperature, min / mean / max | 287.6 / 322.7 / 347.6 K | 283.7 / 315.5 / 344.8 K |
| Machines slowed (above `TWarn` 343 K) | 20 of 50 | 10 of 50 |
| Machines tripped | 0 | 0 |
| Mean temperature of the whole hall | 271.1 K | 271.6 K |

### Cell size: recommendation
**Use 1.0 m.** The numbers (after stage G):
- Cost: 0.5 m is 31 x slower in parallel on `large` (21.5 ms against 0.68 ms per tick) and takes
  8 x the memory (298 MB against 38 MB). 21.5 ms is a fifth of a 10 Hz tick for heat alone on
  one scene. At 1.0 m the same scene uses 0.7 % of the tick.
- 0.5 m does not get cheaper by adding cores: at `large` scale it is limited by how fast the PC
  can move memory, not by arithmetic (stage G, core-scaling table). It also needs three
  conduction substeps per tick where 1.0 m needs one.
- Accuracy: the two sizes agree on bulk behaviour (hall mean 271.1 K against 271.6 K; buoyant rise
  2.97 m against 2.96 m; ambient loss within 0.2 %). They differ near machines: a 2 m machine is
  only 2 cells wide at 1.0 m, and its temperature rise after 10 minutes comes out 12 % higher
  than at 0.5 m (mean 59.5 K against 52.3 K above ambient). That decides whether a machine near
  its limit slows or not (20 against 10 slowed machines).
- So 1.0 m is cheap and right in bulk, and runs hot by roughly a tenth close to small machines.
  Since every constant is a placeholder that will be tuned for feel anyway, tuning at 1.0 m absorbs
  that offset. 0.5 m would buy finer patterns at a cost the CPU cannot pay at `large` scale; it is
  a question to reopen when the GPU version exists.
- For a single hall, 0.5 m is affordable (0.56 ms per tick). If small rooms ever need the finer
  grid, the code runs either size; only the world-wide choice has to be 1.0 m.

## Stage B — Fluid networks

### What is done
Everything in the stage (`Source/AASim/Public/AASimFluid.h`).

- **Graph:** junctions, sources, sinks, buffers (tanks), pipes and pumps. A pipe has a capacity
  (m3/min), a length and a height change; a pump is a one-way segment with a rate and a head.
  Fluids load from `Data/fluids.json` (water, coolant oil; placeholder values).
- **Solve, per network and tick.** Not a pressure simulation. Four rules, worked out exactly:
  1. *Head:* head is how high fluid can get, and it belongs to the fluid that has it. Source
     water gets head from sources that are making something, tank water from tanks that hold
     something; a pump lifts whatever reaches it. Each kind of water goes from A to B only if its
     own head at A reaches the height of B. (This is the rule as rewritten after the review; the
     first version had one head for everything, see "Review after the stages", 8.)
  2. *Capacity:* no pipe or pump carries more than its capacity.
  3. *Consumers first, fair shares, sources before tanks:* source water is shared out among the
     sinks first, then tank water on top. If there is not enough, every sink gets the same
     amount, except that one asking for less gets what it asks, and one that the water cannot
     reach, or only through a bottleneck, gets what gets through. If tanks gave anything, the
     source water is shared out once more, so that it goes first to sinks only it can reach.
     What sources can still make then fills the tanks their water can reach.
  4. *Pumps circulate:* a pump with capacity to spare turns any closed loop through itself.
  The flows are a pure function of the layout and the current limits. A network whose limits did
  not change is not solved again, and a solve from scratch gives the same bits anyway.
- **Heat:** every pipe and tank is a mixed volume with a temperature; junctions mix what flows in.
- **Networks** are found again whenever a pipe or node is added or removed, so they merge and split.

Not done, on purpose: friction and real pressures (so no sloshing, and pipe length does not cost
head), partly filled pipes, and balancing between sources (see Guesses).

### Tests and their tolerances
| Test (`AASim.Fluid.`) | What it checks | Tolerance | Measured |
|---|---|---|---|
| `MassConserved` | 3,000 ticks with a source, a tank in a loop and three sinks, limits changed twice: in = out at every node each tick; produced - consumed = change of stored volume | 1e-9 m3/min per node; 1e-9 relative overall | 7e-15 m3/min; 1e-10 m3 of 900 m3 |
| `CapacityLimits` | A narrow pipe passes exactly its capacity; a second pipe beside it doubles it; no segment of the benchmark network is ever over capacity; pumps never run backwards | 1e-9 m3/min | pass |
| `BufferFillsThenDrains` | Source 120, 10 m3 tank, sink 60: full after 100 ticks, source then held back to 60; with the source off, empty after 100 ticks, then the sink gets nothing | +-1 tick; 1e-9 on rates | 100 and 100 ticks |
| `PumpLiftsFluid` | 5 m of head cannot climb 25 m; a 20 m pump cannot; a 25 m or 30 m pump can; a pump limits flow to its rate; two pumps stack by position; a closed loop turns at the pump's rate and stops when broken | 1e-9 m3/min | pass |
| `SplitSharesEvenly` | 60 into two sinks gives 30 and 30, into three gives 20 each, whatever order things were built in; demands 10/60/60 get 10/25/25; a sink behind a 20 m3/min pipe gets 20 and the other 80; sinks come before tanks | none for the even splits (exact); 1e-9 otherwise | exact |
| `SteadyStateStaysSteady` | 100,000 ticks: every flow bit for bit the same on every tick, also when every tick is solved from scratch | none (0) | 0; 1 solve and 100,000 reuses |
| `NetworksMergeAndSplit` | Network count and flows as pipes and nodes are added and removed; pipes between different fluids are refused | exact | pass |
| `PipesMoveHeat` | Equal flows of 300 K and 400 K mix to 350 K and arrive at the sink; the near pipe warms before the far one; heat in - heat out = heat stored; a tank smooths a temperature step | 1e-6 K; 1e-9 relative | 350.000000 K; 7e-14 |
| `Deterministic` | Benchmark network, 400 ticks with a source switched off and on: two runs, and a run that solves every tick | none (hashes equal) | equal |
| `FluidsLoad` | The data file loads and its scale factor is applied | 1e-9 | pass |
| `RandomNetworksKeepTheRules` (added after stage G) | 40 scenes of 8 random networks each (3 to 14 nodes, pipes, pumps, tanks, loops, doubled pipes, different heights), 200 ticks, with nodes switched, rates changed, pipes and nodes removed and added. After every tick: no pipe or pump over capacity, no pump backwards; at every node what arrives through pipes is what the node takes or gives; sources and sinks within 0..rate, tanks within 0..capacity; nothing flows higher than any head in its network; temperatures inside the range of what was put in; volume made - used = change of volume held. Each scene again with reuse of steady solutions and with networks solved one after another. Scenes without tanks: the same flows on every tick | 1e-9 m3/min; 1e-6 K; 1e-9 relative on volume; none on the repeats (hashes equal, flows bit for bit) | no rule broken in 75,060 network solves; fluid moved in 44 % of all segment-ticks and uphill in 14 %; volume books 9.5e-15 |

### Benchmark
`sim.ps1 -Scenario fluid`: 100 separate networks of exactly 200 segments each (a trunk with a
pump and a 15 m lift, 20 branches with consumers, a tank, a second source, two bypass loops),
300 ticks from a cold start.

| Run | Mean ms/tick | p50 | p99 | Network solves |
|---|---|---|---|---|
| `fluid` (steady solutions reused) | 0.95 | 0.74 | 11.5 | 340 of 30,000 |
| `fluid-resolve` (every network solved every tick) | 29.3 | 29.8 | 31.3 | 30,000 |

Solving one 200-segment network from scratch costs 0.29 ms; moving the fluid and its heat costs
0.74 ms per tick for all 20,000 segments (0.3 ms in fact, see below). The p99 of the first run is the ticks where many
networks change at once (the start, and when tanks fill up).

The table is from a run made during stage B, and its steady figures (mean 0.95, p50 0.74) are
out of date. The code as committed for stage B already ran a steady tick in 0.31 ms: that is
what the run just before stage G measured, and no fluid code changed in between. Most likely I
made the table before a last change in stage B (keeping each network's node numbering between
ticks instead of rebuilding it every tick) and did not measure again. My mistake; the solve
figures (0.29 ms per network, p99 11.5, 29.3) were confirmed by that later run.

Numbers after stage G (three runs, all alike): `fluid` mean 0.37 ms, p50 0.29, p99 2.7, worst
tick 5.3; `fluid-resolve` 4.5 ms. The drop in the worst ticks and in `fluid-resolve` is stage G.

Current numbers, after the solver was rewritten for the review (head per kind of fluid, see
"Review after the stages", 8): `fluid` mean 0.52 ms, p50 0.28, p99 6.0, worst tick 12.1;
`fluid-resolve` 7.8 ms. A solve now does about 1.7 x the work (three head fields, and the sharing
out runs up to four times instead of once). The steady tick is unchanged.

## Stage C — Heat exchange between fluids and the world

### What is done
Everything in the stage (`FAASimWorld` in `Source/AASim/Public/AASimWorld.h`).

- `AddHeatExchanger(pipe segment, box of cells, U, A)` links the fluid in one pipe to a box of
  cells in the heat world. `AddRadiator(pipe segment, U, A)` links it to the outside air at the
  world's ambient temperature. Heat moves by `Q = U x A x (T_cell - T_fluid)`, where `T_cell` is
  the temperature of the box taken as one lump (mean weighted by heat capacity).
- A world step is now: fluids (flows, then moving the fluid and its heat), exchangers, heat.
- The exchange is `Q` integrated exactly over the tick for the two heat capacities involved, so
  a very strong exchanger brings the two sides to a common temperature and never past it.
- The fluid receives exactly the heat the cells gave up, so nothing is made or lost in between.
  Heat given to the outside air by radiators is counted (`GetEnergyRadiated`).

### Tests and their tolerances
| Test (`AASim.Coupled.`) | What it checks | Tolerance | Measured |
|---|---|---|---|
| `EnergyConserved` | A 500 K steel block in an insulated room heats a coolant loop through an exchanger, 3,000 steps, without and with a radiator: heat-world energy + fluid energy + heat radiated stays the same | 1e-9 of the total | 1.5e-10 both times (37 MJ and 42 MJ moved) |
| `CoolantLoopPreventsTrip` | A 20 kW machine with no slow-down band, 20 minutes. Without the loop it trips; with exchanger, pump and radiator it does not | at least 1 trip without; 0 trips and 10 K of margin with; energy books within 1e-6 of the machine's heat | 3 trips without. With: 0 trips, hottest 315.9 K, settles at 308.3 K (`TTrip` 363.15 K); books within 1.7e-8 without the loop and 3e-9 with it |
| same | Two cooled runs | none (hashes equal) | equal |
| `NoOvershoot` | An absurdly strong exchanger (1e12 W/K) on still fluid; a strong radiator | fluid within 1e-4 K of the common temperature after one step and inside the starting range for 200 more; radiator stops at ambient within 1e-9 K | 384.47159 K against 384.47159 K; ambient exactly |

No separate benchmark: an exchanger costs one mean over its box and one write per tick.

## Stage D — Materials as compositions

### What is done
Everything in the stage, data model only (`Source/AASim/Public/AASimLot.h`).

- **`FAALot`**: a quantity plus an `FAAComposition`, a short sorted list of (component, fraction)
  that sums to 1. Components and grade bands load from `Data/components.json` (ten placeholder
  minerals, elements and water; six placeholder grade bands).
- **Operations:** `Merge` (weighted average), `Split` (both parts keep the composition),
  `Separate` (input lot plus a recovery rate per component gives a product lot and a tailings
  lot, conserving every component), `GetNines` (99.9 % gives 3), `FindGradeBand`.
- **Nothing is ever exactly 100 %.** No fraction may exceed twelve nines (`1 - 1e-12`). A
  composition made from a single component gets a trace of component 0, "trace" (unidentified
  impurities). A separator whose rates would give a purer output keeps the smallest possible
  amount of the other components with it, taken from the other output, so every component is
  still conserved exactly.
- **Fluids carry a composition too.** Sources can be given one; pipes, tanks and junctions mix
  it by volume exactly as they mix temperature. An empty composition means "not specified" and
  costs nothing.

### Tests and their tolerances
| Test (`AASim.Lot.`) | What it checks | Tolerance | Measured |
|---|---|---|---|
| `ConservedPerComponent` | Merge, split and separation each conserve every component; recovery rates are honoured; fractions sum to 1 | 1e-12 of the amounts; 1e-12 on sums | pass |
| same | 20,000 random merges, splits and separations over 8 lots and 10 components | every component within 1e-9 of its starting amount; sums within 1e-12 | 7e-15; 1e-16 |
| `NeverExactlyPure` | A "pure" composition, a merge of two at the limit, 60 "perfect" separations of their own product, and a clean 50/50 cut: no fraction reaches 1 or passes twelve nines; iron and quartz conserved | strictly below 1; limit + 1e-15; 1e-9 relative | purity 0.999999999998 (11 nines) after 60 rounds |
| `Nines` | 90 % gives 1, 99 % gives 2, 99.9 % gives 3, 99.95 % gives 3, up to 12 | exact | pass |
| `Deterministic` | 5,000 operations twice; `Merge(A, B)` against `Merge(B, A)` | none (bits equal) | equal |
| `FluidsMixAtJunctions` | 60 m3/min of hard water and 20 of sour water through a junction and a tank: what arrives is the volume-weighted mix | 1e-9 on fractions; 1e-12 on sums | calcite 0.015000000, sulfur 0.025000000 |
| `ComponentsLoad` | The data file loads; grade bands group lots; a table not starting with "trace" is refused | exact | pass |

## Stage E — Item transport (belts)

### What is done
Everything in the stage (`Source/AASim/Public/AASimBelt.h`).

- **Graph:** belt segments with a speed (lots per minute) and a length, between nodes: inputs,
  outputs, junctions, splitters and mergers. A segment holds one lot per metre.
- **Belts carry lots** (stage D), first in first out. Lots never overtake.
- **Backpressure.** A lot leaves a segment when it has reached the end and the next thing has
  room. If not, it waits, the segment fills behind it, and the blockage reaches back to the
  input, which then refuses new lots. Nothing is ever dropped.
- **Splitters** give lots to their outputs in turn, skipping an output that has no room.
  **Mergers** take from their inputs in turn.
- **Exact timing.** Each lot carries the sim time at which it reaches the end of its segment, and
  a hand-over worked out a tick late is still stamped with the time it could really happen. A line
  therefore delivers exactly its slowest segment's rate, whatever the tick length. The cost per
  tick depends on the number of nodes and hand-overs, not on the number of lots lying on belts.

### Tests and their tolerances
| Test (`AASim.Belt.`) | What it checks | Tolerance | Measured |
|---|---|---|---|
| `ThroughputEqualsSlowest` | Three belts in a row, six sets of speeds, count delivered in 10 minutes after warm-up. Includes rates that do not fit a 0.1 s tick (70, 90 per minute), a 0.25 s tick, and more than one lot per tick | slowest rate x 10 minutes, +-1 lot | 600, 900, 700, 1,500, 900, 6,000: all exact |
| same | A lone lot on belts of 5 s, 10 s and 2.5 s transit | stamped arrival 17.5 s within 1e-9 s | pass |
| `SplittersAlternate` | Two and three outputs: lot n goes to output n mod 2 (or 3); a second run gives the same lots to the same outputs; one branch blocked, then opened; a merger of two full belts | none (exact pattern); merger shares within 1 lot | exact; merger 296 and 295 of 591, strictly alternating |
| `BackpressureAndOrder` | A blocked line holds exactly its 25 slots plus 2 at the input, the input refuses more, nothing moves for 500 ticks; unblocked, all 27 lots arrive in order with the quantity and composition they were sent with; an output that is not emptied blocks the same way; removing a belt hands its lots back | none (exact counts and bits) | pass |
| `Deterministic` | Bad layouts are refused; the benchmark layout run twice | none (hashes equal) | equal |
| `RandomLayoutsKeepTheRules` (added after stage G) | 60 random layouts (1 to 3 inputs and outputs, 2 to 10 junctions, splitters and mergers, loops), 600 ticks at a tick of 0.05, 0.1 or 0.25 s, outputs blocked and opened at random, a belt removed half-way in every second layout. Every lot is always on a belt, in a buffer, taken out or handed back, and comes out unchanged and once; no belt over its room; lots get onto a belt, and arrive at an output fed by one belt, no closer together than the belt's headway and never stamped in the future; layouts with no belt removed run completely empty once the inputs stop; a layout run twice, and one saved and loaded half-way, give the same bits | none on counts, contents and repeats; 1e-9 s on times. Caps: 600 ticks, and 60,000 ticks to run empty | no rule broken; 9,607 lots in, 8,612 out (the rest handed back or still on belts in the layouts that lose a belt); slowest layout empty after 2,495 ticks |

### Benchmark
`sim.ps1 -Scenario belt`: 200 separate lines of 50 segments (20 belts, a splitter into two
branches of 10, a merger, 10 more belts): 10,000 segments. Inputs are kept supplied and outputs
emptied every tick. After a warm-up of 3,000 ticks, which is not timed, 300 ticks are timed.

| Run | Mean ms/tick | p50 | p99 | Lots on belts | Lots delivered in 300 ticks |
|---|---|---|---|---|---|
| `belt` | 0.15 | 0.14 | 0.31 | 40,200 | 15,000 (the exact rate of the 200 lines) |

## Stage F — Save and load

### What is done
Everything in the stage (`FAASimWorld::Save`, `Load`, `SaveToFile`, `LoadFromFile`).

- **One binary format for the whole world:** heat cells (temperature, rounding remainder,
  material), chunk sleep state, machines, materials and settings; fluid nodes, pipes, pumps and
  tanks with their temperatures and compositions; heat exchangers and radiators; belts, their
  nodes, and every lot on them with its composition and timing.
- **Layout:** the tag `AASW`, a 32-bit version (1), the length of the body, the body, and a
  64-bit FNV-1a checksum of the body. Little-endian.
- **Load checks the tag, the version, the length and the checksum before reading anything**, then
  checks the contents as it reads them (index ranges, counts, kinds). On any problem it returns
  false with a reason and leaves the world empty and usable.
- **A loaded world continues exactly as the saved one would have.** Caches are not saved; they
  are rebuilt to the same values.

### Tests and their tolerances
| Test (`AASim.Save.`) | What it checks | Tolerance | Measured |
|---|---|---|---|
| `ContinuesBitwise` | A scene using every part at once (12 chunks, 4 of them asleep; 3 machines, one tripping and restarting; a coolant loop with exchanger and radiator; a water line with a tank and a composition; belts with a splitter, a blocked output and 25 lots in transit). Saved after 400 ticks, loaded into a new world, both run to 1,000 ticks | none: state hashes equal, and a save taken at the end is byte for byte the same | equal; 447 KB save |
| same | The loaded world saved again gives the same bytes; a run that never saved ends in the same state | none | equal |
| `RefusesBadData` | Unknown versions (0, 2, 999, 4294967295); empty data, a wrong tag, a text file; a save cut short at 12 different lengths; one extra byte; one bit flipped at 6 places | Load returns false with a reason (naming the version, or "damaged"), the world is empty and still steps; a good save loads afterwards | pass |
| `FileRoundTrip` | Save to a file, load it, both worlds stay in step for 120 more ticks; an empty world round-trips; a missing file is refused | none (hashes equal) | equal |
| `SurvivesDamagedContents` (added after stage G) | 20,000 saves of a small world, each changed in one to three places (a flipped bit; a count, index or number replaced by an extreme value, infinity or NaN; the body cut short) and then given a correct length and checksum again, so only the checks behind the checksum can catch them | no crash, no hang; every refusal gives a reason and leaves an empty world; every accepted save can be stepped twice and saved again. Caps: 20,000 saves, 60 s | 10,798 refused, 9,202 loaded and stepped, 2.0 s. A one-off run of 400,000 gave the same outcome |

## Stage G — Performance pass

### What is done
- **Profile.** `FAAHeatWorld::Step` now times its five phases (`GetProfile`), and `sim.json` has
  them per run (`phase_*_ms`). Conduction and the buoyancy-and-loss pass each take about half of
  a tick at 1.0 m; at 0.5 m conduction takes more, because it runs three substeps. Sources,
  machine response and sleep bookkeeping together are under a tenth.
- **Hot loop: whole rows at once (SIMD).** For every row of 16 cells a chunk now knows whether the
  row is one material and each of the four rows next to it is one material too. Such a row has
  one coefficient per direction, so it is stepped four cells at a time with no table look-ups.
  Open air, air lying on a floor, and the inside of slabs and walls all qualify; rows touching a
  machine or a wall edge go through the old one-cell-at-a-time code. Rows inside solids skip the
  buoyancy arithmetic. The sleep test (largest distance from the reference) is four-wide as well.
- **Fluids: networks that need a new solve are solved side by side** on several threads. Networks
  share nothing, so the result is the same bits. This was not on the stage's list (which names
  the heat solver); I did it because the fluid step had 28 ms spikes when many networks changed
  on the same tick.
- **`sim.ps1 -Cores N`** limits the engine to N CPU cores, to measure scaling.

### Same bits as before
- The state hash of every one of the 11 benchmark runs is the same before and after
  (`2ae3e2755276345c` hall 1.0 m, `1e1d42c2028782bd` hall 0.5 m, `89def4364c64267a` large 1.0 m,
  `62a4c63ac786bf0f` large 0.5 m, `f48d7141faa0e743` both fluid runs, `319e372c5d7dbe6a` belts).
- New test `AASim.Heat.FastKernelsMatchReference`: `hall` and a cluttered five-material box, at
  both cell sizes, with the fast rows on and off (`bUseFastKernels`). Tolerance none: hashes equal.
- `AASim.Fluid.Deterministic` now also compares side-by-side solving with one-after-another
  (`SetParallel`), on 12 networks, with and without reuse of steady solutions. Hashes equal.
- All 48 tests passed at the end of this stage (51 now, with three randomized tests added afterwards).

### Before and after
`sim.ps1`, 300 ticks per run, same PC (Ryzen 7 9800X3D, 8 cores), same session. Mean ms per tick.

| Scenario | Cell | Serial before | Serial after | Parallel before | Parallel after |
|---|---|---|---|---|---|
| hall | 1.0 m | 0.27 | 0.18 | 0.15 | 0.12 |
| hall | 0.5 m | 3.57 | 2.04 | 0.78 | 0.56 |
| **large** | **1.0 m** | 6.95 | 3.22 | **1.14** | **0.68** |
| large | 0.5 m | 97.3 | 70.0 | 20.9 | 21.5 |

| Fluid run (100 networks x 200 segments) | Mean before | Mean after | p99 before | p99 after | Worst tick before | Worst tick after |
|---|---|---|---|---|---|---|
| `fluid` (steady solutions reused) | 0.66 | 0.38 | 11.4 | 2.5 | 27.7 | 5.3 |
| `fluid-resolve` (every network, every tick) | 29.0 | 4.5 | 32.0 | 5.2 | 44.5 | 5.6 |

Belts were not touched (0.15 ms).

Where a tick of `large` goes now, in parallel (ms):

| Cell | Wake-ups, lists, reference copies | Sources | Conduction | Buoyancy, loss, sleep test | Machines, sleep rules |
|---|---|---|---|---|---|
| 1.0 m | 0.09 | 0.05 | 0.24 | 0.25 | 0.05 |
| 0.5 m | 2.39 | 0.49 | 13.08 | 5.13 | 0.35 |

There is no such table for "before": the phase timers were added during this pass.

### Why `large` at 0.5 m did not get faster in parallel
Its arithmetic got faster (serial 97 to 70 ms), but in parallel it is held back by memory, not by
arithmetic. `sim.ps1 -Scenario large -Parallel 1 -Cores N`, 200 ticks, mean ms per tick:

| `-Cores` | Worker threads the engine made | 1.0 m | 0.5 m |
|---|---|---|---|
| 1 | 2 | 2.96 | 67.8 |
| 2 | 2 | 2.59 | 50.2 |
| 4 | 3 | 1.49 | 29.5 |
| 8 | 7 | 0.89 | 22.2 |
| no limit (300 ticks) | 14 | 0.68 | 21.5 |

At 1.0 m the scene is 38 MB and fits in the CPU's 96 MB cache; more cores keep helping. At
0.5 m it is 298 MB, and going from 4 to 8 cores gains only a quarter, from 8 cores to all 16
threads nothing. Each tick goes through the whole scene four times (three conduction
substeps and the buoyancy pass). My estimate, not a measurement: about 1.3 GB of memory traffic
per tick, which at 21 ms is about 60 GB/s, roughly what this PC's memory can move.

### Not done
- **Doing the three substeps on one chunk before moving on** (so the data is read from memory
  once per tick, not three times). This is the change that would help 0.5 m. It needs a deeper
  border around each chunk and is a rewrite of the kernel; too risky for the end of this run.
- **8-wide SIMD (AVX2).** The project builds for the engine's default CPU level. Raising it is
  a project decision, and at 0.5 m it would not help while memory is the limit.
- **Substeps per chunk** (only chunks holding copper need three). Would change results, so it is
  outside this stage.
- **The fluid solver itself** (0.29 ms per 200-segment network on one core) is unchanged; only
  the spikes are spread over cores now. Moving fluid along pipes (0.3 ms per tick) is unchanged.

## Review after the stages
With time left, I had a second agent read the sim code (not the tests) for bugs, and checked each
thing it reported by writing a test that fails before the fix. The tests are in
`Source/AASim/Private/Tests/AASimReviewTests.cpp`.

| # | What was wrong | Test that showed it | Before the fix | After |
|---|---|---|---|---|
| 1 | **A heat exchanger on a box of mixed materials overshot.** It took the plain mean temperature of the box and gave every cell the same joules, so a light cell beside a heavy one was thrown far past the fluid temperature | `AASim.Coupled.MixedBoxNoOvershoot`: a steel cell and an air cell at 263 K, still water at 293 K, 200 ticks. Nothing may leave 263..293 K (1e-3 K); energy conserved (1e-9) | a strong exchanger ran to NaN; a normal one (800 W/K) pushed the air cell to 339 K | 270.7 to 290.6 K and 263.2 to 293.1 K; energy 3e-12. The exchanger now sees its box as one lump: mean weighted by heat capacity, and every cell changes by the same kelvin |
| 2 | **Waking a chunk that was already awake threw away its sleep reference.** Heat added from outside every tick (an exchanger does that) renewed the reference every tick, so slow warming was never noticed and sleeping neighbours were never woken | `AASim.Heat.SlowOutsideHeatWakesNeighbours`: 1 J per tick into one chunk for 2,000 s, sleeping on vs off. 0.05 K; at least 95 % of the heat added is in the world | 0.196 K apart; the second chunk never woke; 21 % of the heat was there | 0.0000 K; 100 % |
| 3 | **A reused fluid solution could differ from a fresh one**: switching off a source that was making nothing changes where fluid can climb, but did not count as a change | `AASim.Fluid.ReuseMatchesFreshSolve`. None (flows and hash equal) | sink got 30 with reuse, 0 without | 0 and 0 |
| 4 | **A belt that a lot crosses in less than a tick carried only one belt-full per tick** | `AASim.Belt.ShortBeltsKeepTheirRate`: 1 m belts at 600 to 1,200 per minute, ticks of 0.1 to 0.5 s. Rate x 1 minute, +-1 | 600 of 1,200; 240 of 600; 240 of 900 | 1,200; 599; 900. The belt step makes another pass over the nodes when, and only when, something is left that can still happen in the tick |
| 5 | **Separating a lot that is already at the purity limit gave an exactly pure product**: the two piles each took the trace back from the other | `AASim.Lot.SeparateAtThePurityLimit`: a "pure" lot cut at 8 recovery rates. Limit + 1e-15, and below 1 | exactly 1.0 at rates up to 0.5 | 0.999999999999 (the limit) |
| 6 | **A tick too long for the heat solver was refused by heat only**; fluids, belts, exchangers and the tick count still moved | `AASim.World.TooLongStepIsRefused`. None (hash equal) | world changed | whole step refused |
| 7 | **The flow solver called itself once per pipe along a path**, so a single line of many thousands of pipes could overflow the stack (not reproduced; the reviewer was unsure) | covered by the existing fluid tests: same flows, bit for bit (benchmark hash unchanged) | recursion | a loop with its own list |

Fix 2 changes which chunks sleep, so the state hashes of the two `large` heat benchmarks changed
(`97b5e833e5b85118` at 1.0 m, `682ad632cbe4fabe` at 0.5 m; serial and parallel still agree). The
hall and belt hashes are the same as under stage G (the fluid hash changed later, with fix 8).
Timings did not move (large 1.0 m
parallel 0.67 ms).

The reviewer found no data race in the parallel passes, and nothing in machine logic, removal of
pipes, nodes and belts, or the JSON reader.

### 8. A tank's head let other fluid climb (the fluid solver's first rule, rewritten)
The reviewer's fifth finding was not a slip but a hole in the model. Head was worked out per
place, not per fluid. A tank 100 m up gives head 100 at its own node; that head spread down the
pipe; and a source with no head of its own could then "fill" the tank without a pump. The same
way, a sink next to a tank on a hill was fed for ever by a source that could never reach it, and
a source's head carried tank water uphill. A tank on a hill made pumps pointless.

Test `AASim.Fluid.HeadBelongsToTheFluid` (1e-9 m3/min, 1e-6 m3):

| Case | Before | After |
|---|---|---|
| A. Source without head, pipe, tank 100 m up | tank filled at 60 m3/min | 0 |
| B. Source without head; sink and a tank holding 3 m3, both 10 m up | sink fed for ever by the source; tank never drained | sink gets the tank's 3 m3, then nothing; source makes nothing |
| C. Water tower: source, pump with 35 m of head, tank and sink 30 m up | (worked) | pump serves the sink and fills the tank; with the source off the tank serves the sink |
| D. Source making 10 with 30 m of head, tank on the ground, sink 20 m up asking for 30 | sink got 30 (20 of it tank water) | sink gets 10; tank gives nothing |
| E. The same with a second sink on the ground, source making 20 | both got 30 | high sink 20 (all the source makes), ground sink 30 (from the tank) |

What changed in the solver (`FAAFluidSystem::SolveNetwork`):
- Head is worked out separately for source water (from sources that are making something) and
  for tank water (from tanks that hold something). A pump lifts only water that reaches it.
- Every pipe direction is marked with the kinds of water that may use it. Source water and
  tank water are routed one after the other through the same pipes, sharing the capacity, each
  only where its own head lets it go.
- Fair shares are worked out for source water first, then for tank water on top, then once more
  for source water knowing what the tanks bring (that is what gives case E its 20).
- Closed loops driven by a pump work as before.

How I checked it:
- All the earlier fluid tests pass unchanged (exact splits, 100,000 steady ticks, mass books).
- `AASim.Fluid.RandomNetworksKeepTheRules` got four more rules, worked out by the test itself
  and not with the solver's code: a sink that neither kind of water can reach gets nothing; a
  tank is filled only by source water that can reach it; sinks only tank water reaches get no
  more than the tanks give; sinks only source water reaches get no more than the sources make.
  **The old solver fails these on the first tick of three of the first six random scenes** (I
  ran it once to see that the new rules catch something); the new one passes all 75,060 solves.

What it costs: a solve takes about 1.7 x as long (`fluid-resolve` 4.5 to 7.8 ms; worst tick of
`fluid` 5.3 to 12.1 ms). The fluid benchmark's state hash is now `8bdcb68a27ffd849`.

What is still approximate, on purpose:
- **Within one kind, head is shared.** A source with 30 m of head lends it to water from a
  source with none that joins it. Telling every source apart would need a much heavier solver.
- **The second sharing-out runs once**, not until nothing changes. In a layout with several
  tanks and sources reaching different sinks, the split can be a little short of the best one.
  It never sends water where its head cannot take it.
- **Loops driven by a pump** still use one head for everything, as before.


## Final checks
Run at 04:14 KST, before the review fixes. After the last code change, at 05:05: `build.ps1 -Clean` BUILD OK with no warnings, `test.ps1` 58 run, 58 passed, `sim.ps1` SIM OK with 11 runs.

| Check | Result |
|---|---|
| `build.ps1 -Clean` | BUILD OK in 32 s, no warnings |
| `test.ps1` (every project test, `AASim` and `AboveAmbient`) | 51 run, 51 passed, 28 s (58 of 58 at 05:01) |
| `sim.ps1` | SIM OK, 11 runs, 40 s; state hashes as listed under stage G (the `large` and fluid hashes changed with the review fixes: see that section) |
| Heat maps made again with the latest build (`sim.ps1 ... -HeatMap`, 6,000 ticks, both cell sizes), at 04:14 and again at 05:03 after the review fixes | byte for byte the same PNG files as the ones committed in stage A |
| Files changed on the branch | only ones on the spec's "may touch" list (`git diff --name-status main...HEAD`) |

Not checked:
- **Only the editor target was built.** The harness builds `AboveAmbientEditor` and nothing else,
  so the game target (and a packaged build) has not compiled this code yet.
- **One PC, one compiler.** The bitwise guarantees were checked on this machine with MSVC
  14.52. Another compiler or CPU type may give other bits (still the same on every run there).
- **No run longer than 100,000 ticks**, and no test with all systems together at `large` scale.
- **A scratch file (`e.awk`) got into one commit by mistake** and was removed in the next. It
  is in the branch history, not in the tree; the squash will drop it.

## Problems
1. **Float temperatures dropped small heat flows.** A float near 263 K has steps of 0.00003 K.
   A heavy cell, such as 1 m3 of concrete, changes by less than half a step when it takes in a
   few watts for a tick, so the heat was rounded away: the first conservation test lost 3 % of a
   machine's heat, and a concrete floor would have ignored anything under about 3 W per cell.
   Fix: every cell keeps the rounding error of its last update in a second float and adds it back
   on the next one (an error-free "two-sum"). Temperatures are still float kelvin; small flows now
   add up instead of vanishing, and conservation went from 1e-5 to 1e-11. Cost: 16 KB more per chunk.
2. **Sleeping by change-per-step froze slow drift.** With the rule exactly as written, a chunk
   that warms slower than the threshold per step goes to sleep, although over an hour it would
   still warm by several kelvin. Fix: a chunk measures how far it has moved from a kept reference
   copy, and the reference is renewed only when the chunk counts as changed. A slow drift adds up
   against the old reference and keeps the chunk awake; a truly steady chunk sleeps.
   Defaults: threshold 0.0001 K, 64 steps.
3. **A solid steel machine takes most of an hour to warm up** at the chosen scale, because real
   ratios make steel heavy. Machines are therefore built from a lighter placeholder material
   (see Guesses).
4. **A machine cannot trip from its own heat alone.** Its heat falls linearly to zero at `TTrip`,
   so alone it settles somewhere between `TWarn` and `TTrip`. It trips only when something else
   heats it too. This follows from the model as written; the trip test uses a second heat source.
5. **A machine on a concrete floor dumps most of its heat into the floor.** With real ratios,
   concrete conducts 54 x better than air. In `hall` the slab is the main heat store for the first
   minutes. Worth knowing when tuning.
6. **A damaged save could pass the checksum check and still bring the sim down.** The first
   version of the save tests only damaged saves in ways the checksum catches. A test that
   repairs the checksum after the damage (`AASim.Save.SurvivesDamagedContents`) crashed the
   editor on its first run: a heat exchanger whose box had become enormous made the heat world
   create chunks until the next save passed 2 GB. Reading the loaders again also showed that a
   belt list could point at a belt that does not exist. Fixed: loaders now check links, number
   ranges and list lengths against what is left in the file; machine and exchanger boxes have a
   size limit; a box query no longer loops over more positions than the world has chunks.

## Guesses made
- **Where I worked.** The session was started in `C:\Dev\AboveAmbient` with `spec/002-sim-core`
  already checked out there. `C:\Dev\AboveAmbient-wt\a` exists but is an empty folder, not a
  worktree, and a branch can be checked out in one place only. I worked in the main copy.
- **Game scale.** Conductivity x 100, specific heat x 0.01, for every material alike, so ratios
  stay real. Diffusivity is real x 10,000: heat crosses a few metres of air in about a minute.
  Chosen so that copper, the fastest material, needs one conduction substep per 10 Hz tick at 1.0 m.
- **`machine_body`, a sixth placeholder material**: a tenth of steel's density and conductivity,
  standing for a casing and frame that fill a tenth of the machine's box. A 2 m machine then
  responds in minutes.
- **Ambient loss is per face.** A cell face on the edge of the simulated region loses
  `coefficient x area x (T - T_amb)` watts (default 5 W/m2K). That is the `dT = -h (T - T_amb) dt`
  of the model with `h = faces x coefficient / (rho c dx)`, so the loss in watts does not depend
  on the cell size. Every outer face of the region counts, including the top ("open sky") and the
  bottom (ground); a mask can switch faces off.
- **No conduction across the edge of the region.** Cells in no chunk conduct nothing; the edge
  exchanges heat only through the ambient loss above.
- **Buoyancy.** Where an air cell is warmer than the air cell above it, the fraction
  `D x dt / dx^2` of the difference moves up (default D = 1 m2/s, capped at half). Written as a
  diffusivity so the upward flow does not depend on the cell size. Solids take no part.
- **`alpha_max`** is the largest `k_ij / (rho_i c_i)` over all pairs of materials, with `k_ij`
  the harmonic mean. That is never below the plain largest diffusivity, so the substep rule holds
  and a cell next to a much better conductor is still stable.
- **A step that would need more than 4,096 substeps is refused** (nothing changes).
- **Machines that span several chunks** keep those chunks awake or asleep together.
- **A sleeping chunk's machine** adds no heat and loses none: the chunk is frozen in a state where
  the two balance. The energy counters do not advance for it.
- **Placeholder numbers:** ambient 263.15 K; `TWarn` 343.15 K, `TTrip` 363.15 K, `TReset` 323.15 K;
  machines 2 x 2 x 2 m at 10 to 42 kW.
- **Own JSON reader in `AASim`**, because the module may depend on `Core` only and the engine's
  JSON module is separate.
- **`AASim` asks for precise float semantics** in its `Build.cs`. Game targets default to
  imprecise on MSVC, which lets the compiler reorder float sums; the bitwise guarantees need the
  order kept.
- **`sim.ps1` changed its interface.** It now runs the benchmark suite by default (`-Ticks`
  defaults to 300 per run). The old empty-world run is `sim.ps1 -Scenario stub -Ticks 10000`.
- **The heat-map PNG is written by the commandlet** with the engine's PNG encoder. No rendering.
- **Fluids: heights live on the nodes.** Every node has an elevation, and a pipe's height change
  is the difference between its two ends. Storing a height change on each pipe could describe a
  loop that climbs all the way round.
- **Fluids: no friction.** Head is not used up along a pipe. Length only sets how much fluid a
  pipe holds. This is what makes the flows exact and free of oscillation.
- **Fluids: a pump is a one-way segment** with a rate and a head. It lifts fluid to "pump height
  + pump head". Pumps do not add to the head that arrives; they stack by being placed higher up.
- **Fluids: fair shares are per consumer, not per junction.** With 60 m3/min arriving at a
  junction that feeds one sink directly and two more through a side pipe, each of the three sinks
  gets 20. A rule that halves the flow at each junction would give 30, 15, 15. Per consumer is
  well defined on any layout, including loops; per junction is not.
- **Fluids: sources and tanks are not balanced against each other.** When two sources could both
  serve a demand, which one gives how much is fixed and repeatable but not even. Same for which
  tank fills first. Only consumers are shared fairly.
- **Fluids: pipes are always full**, and a pipe holds `capacity / 120 x length` m3 unless told
  otherwise (as wide as needed to carry its capacity at 2 m/s). A new pipe starts at the
  temperature of the node it was attached to first.
- **Fluids: one fluid per network.** A pipe between nodes of different fluids is refused.
- **Fluids: specific heats are scaled by the same 0.01 as materials** (stated in `fluids.json`),
  so a cubic metre of coolant holds the right amount of heat next to a cubic metre of steel.
- **Fluids: a flow below 1e-9 m3/min counts as none.**
- **Composition type written early.** `AASimLot.h` (stage D's data model) already exists, because
  pipes and tanks carry an optional composition. Its tests come with stage D.
- **Exchangers: exact integration instead of `Q x dt`.** For small `U x A x dt` the two are the
  same; for large values the plain product would overshoot and oscillate.
- **Exchangers attach to one pipe segment**, and take or give heat evenly over the cells of
  their box. A radiator uses the heat world's ambient temperature.
- **The trip test's machine has `TWarn = TTrip`**, because a machine with a slow-down band cannot
  trip from its own heat (Problems, 4).
- **Lots: the purity limit is twelve nines**, a placeholder. It leaves room below 1 that a
  double can still tell apart.
- **Lots: component 0 is "trace"**, unidentified impurities, and must come first in
  `components.json`. A composition of nothing but trace counts as "not specified".
- **Lots: a quantity has no unit of its own** (kg for solids, m3 for fluids); the caller keeps
  it consistent.
- **Lots: mixing a fluid that has a composition with one that has none** gives the specified
  composition. A network should give all its sources one, or none.
- **Belts: one lot per metre** (`SlotLength`, a setting). A belt's speed is the number of lots
  that pass a point per minute when it is full; a lot crosses a belt of N slots in N / speed minutes.
- **Belts: lots are whole.** A belt moves lots as they were pushed in; it never splits or merges them.
- **Belts: one node type under three names.** Junctions, splitters and mergers all take from
  their inputs in turn and give to their outputs in turn.
- **Belts: inputs and outputs have small buffers.** `PushInput` returns false when the input is
  full; an output holds lots until `PopOutput` takes them, or can be blocked outright.
- **Save: a checksum on top of the version.** The spec asks only for the version check; the
  checksum makes a cut-off or damaged file fail at once instead of half-loading.
- **Save: the file is not portable between byte orders**, and floats are stored as they are in
  memory. Fine for one PC; a cross-platform format would need more care.
- **Save: material and fluid tables are stored inside the save**, so a save keeps running with
  the numbers it was made with even if the data files change later.
- **Save: still version 1 after stage G**, although stage G added one setting (fast rows on or
  off) to what is saved. No save exists outside the tests, so version 1 is simply what this
  branch ends with.
- **Limits added while hardening the loader.** A machine's or exchanger's box may touch at most
  512 chunks (a 128 m cube at 1 m cells); one call may create at most about a million chunks; a
  belt holds at most 65,536 lots. Larger requests are refused. All three are far above anything
  in the benchmarks and exist so that a wrong number cannot eat all memory.
- **Exchangers see their box as one lump** (after the review): its temperature is the mean
  weighted by heat capacity, and heat taken or given changes every cell by the same kelvin. A
  cell far from the lump's mean keeps its distance from it; the exchanger does not even them out.
- **Fluids: head per kind of fluid, two kinds** (after the review): source water and tank water.
  Not per source and per tank; see "Review after the stages", 8, for what that leaves approximate.
- **Fluids: a source that is switched on but making nothing gives no head to anything it feeds.**
  A tank that is empty gives none either.
- **Belts: a step may pass over the nodes more than once** (after the review), at most 1,024
  times, when lots can cross a belt in less than a tick.
- **A tick too long for the heat solver is refused by the whole world** (after the review):
  nothing moves and the tick count stays. Before, only heat stood still.
- **Sleeping: waking a chunk that is awake only restarts its quiet count** (after the review);
  its reference is kept.
- **Order of a world step** (`FAASimWorld::Step`): fluids, then exchangers, then heat, then belts.

## Questions for the lead
1. Are the scale factors (x 100, x 0.01) the feel you want? They set how fast everything happens
   and they cap the cell size: at 0.5 m they already cost three substeps.
2. Should a machine be able to trip from its own heat? As written it cannot (Problems, 4).
3. `Data/` is read from the project folder at run time. A packaged game will need it staged.
