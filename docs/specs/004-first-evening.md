# 004: The first evening

Goal: Shane plays the first evening of Era 1 in Unreal, from dusk to the next morning, with the real
machine models. The night slows every machine that stands outside. Walls, a roof and a shut door keep
one bloomery's heat in; a second bloomery is too much for a small hut. A frozen machine looks frozen.

One session leads this run, in three worktrees:

| Part | Worktree, branch | What | MCP port |
|---|---|---|---|
| A, heat that matters | `a`, `spec/004a-heat` | the sim | 8001 |
| B, the evening | `b`, `spec/004-first-evening` | the game. **Shane merges this branch only** | 8002 |
| C, frost | `c`, `spec/004c-frost` | how frozen machines look | 8003 |
| D, the map, only if there is time | `c` after part C, `spec/004d-map` | a first try at map F in Unreal | 8003 |

Content owner: part B for `Content/Maps` and `Content/Materials`. `Content/Machines` is built by script
and never committed.

## How this run works
- Unattended. **Hard stop: the time in Shane's prompt.** By then the report is written and every
  branch is pushed, whatever the state.
- Work the stages in order. A stage is done when its tests pass through the harness; commit and push then.
  If time runs short, leave out whole stages from the end of the list, not the tests of earlier ones.
- **Parts A and B come first.** B9, C4 and part D are for time that is left over, or for agents with nothing else
  to do. They never hold up a build, a test or a measurement of A or B. If all of it is done early, stop early.
- **Bringing parts together:** `git merge` is blocked for agents. Take finished commits of A and C into
  B's branch with `git cherry-pick`, first after A3 and C1, then again after A6 and at the end. Never
  touch `main`.
- Agents: at most as many as the prompt says. Builds of all worktrees share one engine and run one at a
  time, so more than one agent building per worktree only waits. Use the others for tests, reading code,
  pictures and trying things out.
- **Only the leading session edits `Tools/harness/README.md`**, once, at the end.
- Don't wait for answers. Take the safest choice, list it under "Guesses made", go on.
- Clean room, public repository, count cap and time cap on every run, stop processes only by PID:
  `AGENTS.md`, all of it.

## Read first
`AGENTS.md`, `docs/design.md`, `docs/decisions.md`, `docs/reports/003a-sim-first-hour.md` ("API changes"
and "Questions for the lead"), `docs/reports/003b-gray-box.md` ("Requests for the sim"),
`docs/reports/A02-machine-models-2.md`, `Art/machines/README.md`, `Tools/harness/README.md`.

## May touch
- A: `Source/AASim/**`, `Data/*.json`, `Source/AboveAmbient/**/AASimRunCommandlet.*`, `Tools/harness/sim.ps1`.
- B: `Source/AboveAmbient/**` except `AASimRunCommandlet.*`, `Config/**`, `Content/Maps`, `Content/Materials`,
  `AboveAmbient.uproject` (plugins only), `Tools/harness/**` except `sim.ps1`.
- C: `Art/machines/**`.
- D: `Tools/world/**`, `docs/reports/004d-map.md`, `docs/reports/004d/`. `Content/Maps/World*` is built, not committed.
- The leading session: `docs/reports/004-first-evening.md` and `docs/reports/004/`.

Nothing else. No agent edits `docs/specs`, `docs/decisions.md`, `docs/design.md` or an older report.

---

## Part A: heat that matters

**Why.** Spec 003a multiplied every conductivity by 100 and divided every heat capacity by 100. That was
the lead's mistake: still air then insulates better than any wall, so walls and doors change almost
nothing. The rules below are real building physics on the game's clock. The lead has tested them in a
program of his own, cell by cell; its results are the targets in A3.

### A1: the scale
- Heat runs on the game clock. **Conductivities and walls are real. Only heat capacity is scaled, by 1/36**
  (a 24-hour day passes in 40 real minutes). Specific heats, latent heats and recipe heats all use it.
- One place for the number: `Data/scale.json`, `{ "time": 36 }`. The `scale` blocks in the other files go.
  The game logs an error if `DayLengthMinutes` x 36 isn't 1,440.
- Old tests that only encode the old scale may change; list each one and why. Never weaken a test of
  conservation, determinism, saving or bad input.

### A2: what heat passes through
| | Value |
|---|---|
| Air in a room | conductivity 40 W/(m K): moving air, not still air. `BuoyancyDiffusivity` stays 1.0. One substep at 10 Hz and 1 m cells |
| Mixing | each air cell moves towards its room's mean temperature with a time constant of 30 s |
| Surface film on a wall | 0.13 m² K/W on a side that faces a room, a machine or a floor; 0.04 on a side that faces outdoors |
| Walls | hold heat now: 4 layers in series, sheet steel 1. What they store, before the 1/36, in kJ/(m² K): brick 363, timber plank 40, sheet steel 7.7, insulated panel 8.4. Thickness and conductivity stay as in `walls.json` |
| Machine bodies | conductivity 5 W/(m K). Heat capacity: the machine's `heat_mass_kg` x 490 J/(kg K), spread over its cells |
| Foundations | concrete again, with a floor on top: 2.4 m² K/W between the slab and the room (the film on top of that), or between the slab and a machine standing on it |
| The ground | not simulated. A foundation loses heat through 1.5 m² K/W to deep ground at -12 °C (in config) |
| Outdoor air | not simulated. It always has the clock's temperature |

`heat_mass_kg`, the part of a machine that warms and cools with the room: stove 100, bloomery 600, kiln
1,000, crusher 1,200, press 1,600, assembler 600.

Only what is built needs chunks: foundations, rooms and machines. A changing outdoor temperature must not
wake a sleeping chunk until it has moved 0.05 K since the chunk fell asleep. The old way, with every cell
simulated, stays as a setting so that older tests still run.

### A3: rooms and openings
- **A room** is a set of air cells closed in on every side by walls, foundations, floors, roofs, or doors
  and vents, whether those are open or shut. A machine inside takes up room but doesn't divide it.
  Everything else is outdoors. After a change to a piece, work out again only what it can have changed.
- **An opening** has an area, a height, the height of its middle, and joins a room with outdoors or with
  another room. Shut, it is a wall of its own type.
- **Outdoor air through a room's open openings:** cut each one into strips no taller than 0.125 m. Find the
  height at which as much flows in below as out above. The flow is 0.6 x the sum over the strips above it
  of A x sqrt(2 x 9.81 x h x dT / T): h is the strip's height above that level, T the mean of the two
  temperatures in kelvin, dT between the room's mean and outdoors. This one rule gives a door's own exchange
  (0.2 A sqrt(g H dT / T) each way) and the draught between a low and a high opening. Don't add the two.
- The flow replaces a share of the room's air: every air cell moves the same fraction of the way to the
  outdoor temperature. Fraction per step = flow x step x 36 / volume, times the air's density over 1.2.
- **Between two rooms:** 0.2 A sqrt(g H dT / T) each way, both sides booked, so no heat is lost.
- Energy books cover walls, floors, openings and flues, and close to 1e-9 as before.

**Targets.** Mean air temperature of the room, °C, from the lead's own program. "Heater": constant heat
into a machine's cells. Walls and roof are of one material. The inside sizes are given.

*1. Settled, -20 °C outside and in the deep ground. Room 6 x 6 x 4 m, a 1 m³ heater of 10 kW (heat mass
100 kg) at cell (2, 2, 0). Within 1.5 K.*

| | Shut | Door open (1 x 2 m) |
|---|---|---|
| Brick | 20.2 | -7.1 |
| Timber | 22.9 | -6.9 |
| Sheet steel | -4.0 | -10.5 |
| Insulated panel | 143.5 | -4.6 |

*2. The same room through the first night: everything at the outdoor temperature at 17:00, then the clock's
curve, deep ground at -12 °C. Within 1.5 K.*

| | 18:00 | 22:00 | 05:00 |
|---|---|---|---|
| Brick | 10.8 | 17.7 | 21.1 |
| Timber | 16.5 | 30.8 | 25.2 |
| Sheet steel | 8.4 | 3.6 | -3.7 |

*3. Settled, brick, 12 x 12 x 6 m, -20 °C outside and in the deep ground, heaters of 2 x 2 x 3 m, 60 kW and
600 kg each, at (2, 2) and (7, 7). Within 5 % of the rise above outdoors.* One, shut: 53. One, with the door and a 2 m² roof vent open:
-3.6. Two, shut: 129. Two, with door and vent: 7.8.

*4. The first evening's huts: timber, 4 m high, from 17:00 like table 2. Machines at the cells given, all on
from the start: bloomery (0, 0) 18 kW, crusher (w-2, 0) 0.75 kW, press (0, d-3) 4.8 kW, assembler (w-3, d-3)
1.2 kW, a second bloomery at (w/2-1, 0) 18 kW. Sizes as in the models. Within 2.5 K.*

| Hut | Bloomeries | Openings | 18:00 | 22:00 | 05:00 | 14:00 |
|---|---|---|---|---|---|---|
| 8 x 8 m | one | shut | 12 | 41 | 46 | 54 |
| 8 x 8 m | two | shut | 26 | 79 | 95 | 105 |
| 8 x 8 m | two | door open | 14 | 21 | 13 | 29 |
| 8 x 12 m | one | shut | 8 | 28 | 28 | 36 |
| 8 x 12 m | one | door open | 4 | 7 | 0 | 14 |
| 8 x 12 m | two | shut | 18 | 56 | 64 | 73 |
| 8 x 12 m | two | door open | 10 | 18 | 10 | 25 |
| 8 x 12 m | two | door and 2 m² roof vent | 4 | 3 | -5 | 11 |
| 12 x 12 m | one | shut | 4 | 19 | 16 | 25 |
| 12 x 12 m | two | shut | 14 | 42 | 44 | 53 |

If your numbers differ by more, find out which of us is wrong before you tune anything, and say so.

### A4: machines feel the air around them
- A machine responds to the mean temperature of the air cells that touch its sides or top with no wall
  between; an outdoor cell counts with the outdoor temperature. If it touches no air, to its own cells.
  Its thresholds stay as they are.
- What it gives off still goes into its own cells and from there into the air.
- A stove, kiln or bloomery has no hot or cold limit at all.
- `RemoveMachine`: the index is free again and the cells turn back into air.

### A5: fires
A stove, kiln or bloomery burns fuel. Real heat values, before the 1/36: timber 15 MJ/kg, charcoal 30,
coal 25. Timber goes first where both are there.

| | Stove | Kiln | Bloomery |
|---|---|---|---|
| Fuel | timber, charcoal, coal | timber, charcoal, coal | charcoal only |
| Most it burns, kW | 10 | 50 | 70 |
| Share lost up the flue at once | 0 | 0.3 | 0 |
| Hearth: heat capacity, already scaled, J/K | none: heats its body | 1,000 | 4,000 |
| Shell: from hearth to body, W/K | – | 16.7 | 15.6 |

- The **hearth** is one temperature inside the machine. Recipe windows go by it, not by the body. It aims at
  the middle of the recipe's window: recipe heat comes first, then the fire adds what is missing, and heat
  beyond that goes up the flue and is booked. The visor shows a warm shell, not a white-hot block.
- The fire burns while there is a batch in hand or one waiting, and goes out otherwise. A stove burns while
  it is switched on and has fuel.
- `idle_watts` goes.

What this comes to in the lead's own program, in a room at 10 °C (within 10 %):

| At work | Hot after | Room gets | Burns besides its recipe |
|---|---|---|---|
| Bloomery | 72 s, 6 kg charcoal | 19 kW | nothing |
| Kiln, bricks | 34 s, 4 kg timber | 17 kW | 4.0 kg timber a minute |
| Kiln, quicklime | the same | 17 kW | 6.1 kg timber a minute |
| Kiln, charcoal | 9 s, 1 kg timber | 8 kW | nothing: the batch heats itself |

### A6: recipes and goods
- **Slower, or the first night costs nothing** (the mockup's scripted player showed it): wrought iron 90 s,
  plate and rod 60 s, frame 90 s. The others stay.
- **Whole pieces.** A machine hands out only whole parts; the rest stays in it for the next batch. Allow 1e-6
  for rounding. New piece masses so that a batch gives whole pieces: bloom 18 kg, bar 7.5, plate 3.75, rod 0.75,
  frame 10.5, coil 6.75. The others stay.
- **Stores.** A store holds goods of any kind. A machine linked to one takes its inputs and its fuel from it
  and puts its products there. This stands in for belts until spec 005.
- A machine's recipe can be changed while it runs: the batch in hand is given back. It can also be given a
  list, and then does the first one it has the goods for (a press: plates before bars).

### A7: calls the game needs
Names may change if you tell part B at once. Part B writes against these from the start.
```cpp
// openings and rooms
int32 AddOpening(const FAAOpening& Opening);          // cells on both sides, area, height, middle, wall type when shut
void  SetOpeningOpen(int32 Opening, bool bOpen);      void RemoveOpening(int32 Opening);
int32 GetRoomAt(const FIntVector& Cell) const;        // -1: outdoors
const FAARoom& GetRoom(int32 Room) const;             // cells, mean kelvin; watts from machines, through walls, floor and openings; m3/s of outdoor air
bool  FindWayOut(const FIntVector& Cell, TArray<FIntVector>& OutPath) const;   // why this is no room: the shortest way outdoors
// machines and stores
void  RemoveMachine(int32 Machine);                   bool SetRecipes(int32 Machine, TConstArrayView<int32> Recipes);
int32 AddStore();  double Put(int32 Store, FAALot& Lot);  FAALot Take(int32 Store, int32 Item, double Quantity);  double Count(int32 Store, int32 Item) const;
bool  LinkStore(int32 Machine, int32 Store);
// reading in bulk
bool   CopyChunk(const FIntVector& Chunk, TArrayView<float> OutKelvin) const;  // 4,096 values, x fastest
uint32 GetChunkRevision(const FIntVector& Chunk) const;                        // goes up when a cell has moved by 0.02 K
```
Remove the old `Merge` and the old `AddBelt`. Save format 10 holds all of it.

### A8: speed
A new `sim.ps1` scenario `workshops`: 12 huts of 8 x 12 m with 5 machines each and doors that open and shut.
At most 1 ms a step on average on this PC, and at most 2 ms for the rooms after one piece changes.

---

## Part B: the evening

### B1: a game that runs by itself
- `Tools/harness/package.ps1` builds, cooks and stages a Development game into `Saved/Package/`, with
  `Data/`, the materials, the machines and the engine shapes it uses. Then it starts that game offscreen, runs
  `input-check` in it and fails if anything is missing.
- If `Content/Machines` is empty, it is built first (`Art/machines/build.ps1 -Unreal`).
- A frame-rate limit of 120 by default, in the settings.

### B2: the real machines
- Stove, bloomery, crusher, kiln, press, assembler and store (the `bin` model) replace the gray boxes. One
  instanced mesh for each body and each moving part; collision from the `.json`.
- Moving parts follow the `.json` in C++ (`kit/motion.py` and `unreal/showroom.py` show how each kind moves).
- R turns a machine by a quarter. The game turns ports and collision with it.
- The four numbers: **heat**, for a hearth 0 at 450 °C to 1 at 1,200 °C; **frost**, from the machine's
  own cells, so that one that works or burns stays clear: 0 at -2 °C to 1 at -12 °C, rising from 0 to 1 in no
  less than 90 s and falling in no less than 30 s;
  **run** and **phase** as in `Art/machines/README.md`.
- Without `Content/Machines` the gray boxes come back, with one line on the HUD that says how to build it.

### B3: the bridge
- Walls, roofs and doors on cell faces, vents as openings, foundations as concrete. The doorway and wind
  stand-ins go. `AAHeatBridgeSubsystem.cpp` stays the only file that calls AASim.
- The visor reads with `CopyChunk` and `GetChunkRevision`. Outdoors shows the clock's temperature. It keeps faint
  outlines of the normal picture, so that you can find your way with it on.
- New pieces: brick wall, roof with a vent (2 m²), wall vent (1 m²). E opens and shuts doors and vents.
- The field station becomes a 4 x 4 m hut with only the store and the board in it, no stove. It must not be a
  ready-made shelter for machines.

### B4: building costs something
- B opens a build menu with every piece, machine and price. Every one is two key presses or clicks away.
- Goods come from the nearest store within 40 m; the field station has one. Removing gives everything back.

| | Costs |
|---|---|
| Foundation | 16 kg timber |
| Timber wall or roof, 1 m² | 3 kg timber |
| Brick wall, 1 m² | 0.25 bricks, 0.4 kg quicklime |
| Door; roof vent; wall vent (on top of the wall or roof) | 10, 8 and 5 kg timber; 2, 2 and 1 rods |
| Store | 60 kg timber, 4 rods |
| Stove; kiln; bloomery | 6 bricks, 2 plates; 18 bricks, 30 kg clay; 27 bricks, 40 kg clay, 4 rods |
| Crusher; press; assembler | 2 frames, 2 plates; 3 frames, 1 coil; 2 frames, 2 coils |

- You arrive with one of each machine in a crate and, in the station's store, 1,000 kg timber, 260 kg ore,
  80 kg crushed ore, 150 kg charcoal and 24 rods. Every morning at 07:30 a sledge brings 900 kg timber, 300 kg
  ore, 100 kg clay, 60 kg limestone and 40 kg copper: a stand-in until there is mining.

### B5: seeing what is going on
- **E at a machine:** what it makes and what it could make, progress, speed, **why it is slow or stopped** ("too
  cold: -14 °C, stops at -20 °C", "no charcoal"), the temperature it feels, fuel, its store.
- **In a room, on the HUD:** its temperature and where the heat goes: from machines, through walls, floor and
  openings. Outdoors it says "Outdoors". Under a roof that isn't closed in, it says so and marks the gap
  (`FindWayOut`).
- F speeds time up to 8 times while held, and lets go by itself when a machine stops.
- Text goes through `NSLOCTEXT`, so that Korean can follow. No text on the models.

### B6: the night's test
The rules are the mockup's. From 17:30 to 07:30: iron is being made for 97 % of the time, at least 3 frames are
made, and no machine with work to do falls below 80 % speed. In the morning a board shows pass or fail, a strip
per machine, and what went wrong first, with its time and temperature. Orders: make iron; ten frames (thanks: a
second bloomery, a second press, 600 kg timber); twenty more within at least 30 hours.

### B7: saving
F6 and F7 save and load everything: pieces, sim, goods, clock, orders, player. Version 2.

### B8: proof
- **Four scripted evenings**, headless, from arrival to 07:30, with what the player has (a second bloomery is
  given for 3 and 4). The hut stands by 17:30:
  1. Everything outdoors: the night is failed, and the board names the cold.
  2. An 8 x 12 m timber hut, one bloomery, door shut: passed.
  3. An 8 x 8 m timber hut with two bloomeries, shut: the crusher passes 90 °C soon after midnight, the press
     before morning.
  4. The third again, with the door opened at 05:00: within two minutes what stopped runs again, and nothing
     freezes.
- `input-check.ps1` covers every new key, also in the packaged game. `pie-check.ps1` passes.
- **A pair of hands** for agents, `hands.ps1`: sends real key and mouse events to the running game and writes
  the picture after each. Three fresh agents who know only the list of keys play until the first morning. Write
  down where each got stuck, and fix what stopped two of them.
- Frame time as in 003b, but with 60 machines and without the frame-rate limit: at most 8.3 ms at 1080p on this PC,
  visor on or off.

### B9: long runs, if there is time
- Evening 2 goes on for ten game days at the highest speed that stays exact, with the sledge coming every morning.
  Nothing leaks, drifts or slows down; the heat and mass books still close.
- 40 random players with 500 actions each (place, remove, turn, open, change recipes, save, load) on fixed seeds.
  No crash, no lost kilogram, and a loaded game goes on exactly like the one that was saved.
- Fix what breaks, and say what it was.

---

## Part C: frost that looks like frost

**Why.** Shane took the frozen machines for worn-out, rusty ones. `material.py` cuts one coarse noise at a hard
threshold: white patches 10 cm wide, with brown brick, timber and ore between them. The new look is made and
tested, in `Art/machines/frost/` and `docs/specs/004/`:

![Now and proposed](004/frost-before-after.jpg)

![From no frost to all of it](004/frost-stages.jpg)

### C1: the material
- Put `frost/frost.hlsl` into `SHADE` in place of the old frost, with the inputs it lists, and import
  `frost/T_Frost.png` (`grow_frost.py` makes it again). It must look like the pictures; the light may differ.
- If gradients aren't allowed inside the branch, take them before it. If `fwidth` fails with Nanite, bake how
  edgy a face is into the mesh, or leave `edge` out, and say so.
- It costs at most 0.2 ms more with 200 frozen machines, and nothing for a machine without frost.

### C2: icicles
- One more mesh per machine, `<machine>__ice`, made by the kit. Icicles hang along lower edges: on faces whose
  normal points down and outwards (z from -0.97 to -0.30), along their lowest edge, if it is 5 cm or longer and there
  are at least 16 cm of air below. About 9 for each metre of edge, 3 to 20 cm long, most of them short, in
  groups; 5 sides, 20 triangles each, at most 700 on a machine. None on parts whose frost number is below 0.6.
- Clear, slightly blue ice. The game draws the mesh only above frost 0.7 and lets it grow from the top down to
  full length at 1.0. Moving parts carry none.

### C3: the showroom
- The rows: at rest, frost 0.35, frost 0.65, frozen, running. Labels large enough to read from 15 m.
- **The test:** six agents who haven't read this spec each see pictures of eight machines at frost 1 from 6 m and
  25 m, and are asked "What has happened to this machine?" At least 9 of 10 answers say frozen, iced or frosted. None
  says rust, dirt, mould or worn paint. Show them the old pictures too, as a check of the question.
- The Blender pictures (`kit/look.py`) needn't match; leave the frozen shot out.

### C4: if there is time
The ten small flaws under "Known and left" in report A02, then a last look at assembler, drill, ropeway and tanks.

---

## Part D: map F in Unreal, a first try

Only if there is time, in worktree `c` once part C is finished, on `spec/004d-map` from `main`. **It stays out of B's
branch**; Shane merges it on its own, or not at all. It is a test of the way in, not a playable world. Nobody has tried
it yet.

- **Data:** `git clone --depth 1` of github.com/NuclearPlane787/above-ambient-mockup (Shane's own) into `Saved/world/`,
  which git ignores. Everything needed is in `world/export/`: `height.png`, `layers/`, `formations/`, `world.json`. The
  steps are in that repository's `world/WORLD.md`, "Importing into Unreal" and "Into Unreal". Write down the commit.
  Commit none of the data.
- **D1: one command**, `Tools/world/build-world.ps1`, headless, at most 45 minutes, from those files to
  `Content/Maps/World.umap`: the landscape (2,017 x 2,017 heights, X and Y 400, Z 292.97, actor Z 69,001 cm); one flat
  colour for each of the 21 kinds of country from the masks; the sea, lakes and rivers as plain surfaces; the 47
  formations that have a mesh, with collision; the sky and clock of 003b; the player at the field station
  (-2740, 2280). No trees and no machines.
- **D2: checks**, by script against `world.json`. The ground is within 0.5 m of the given height at all sites and
  deposits. Every formation stands on the ground and faces the right way (The Anvil's long horn is the test). With
  walkable ground set to 35 degrees, the player walks the trails from the station to the West valley flat and the
  Steelworks flat.
- **D3: numbers and pictures.** Build time, size on disk, load time, memory, and frame time at 1080p at the station,
  Saltgrass, Windpan and Long Strand. Eight pictures at eye height, 480 KB at most.
- Known: the rock of The Trunk and The Causeway ends about 3 m under water, 14 to 19 m above the sea bed. Leave it, and
  list whatever else is wrong with the export.

---

## Out of scope
Belts in the game (spec 005), power, water, mining, playing on the world map, sound, menus, climbing.

## Acceptance
`build.ps1`, `build.ps1 -Target Game`, `test.ps1`, `input-check.ps1`, `pie-check.ps1` and `package.ps1` pass on
B's branch, with A and C in it. The tables in A3 hold. The four evenings of B8 end as written. The test of C3 passes.

## Report
`docs/reports/004-first-evening.md`, at most 12 pictures of at most 480 KB. First: **how Shane plays it**, in five lines,
with the path of the packaged game. Then: what is done, partly done or left out; the tables of A3, target and
measured; the four evenings; what the three fresh players got stuck on; frame and sim times; guesses made;
questions for the lead.
