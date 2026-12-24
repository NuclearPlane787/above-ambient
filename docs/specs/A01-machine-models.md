# A01 — Machine models: one look, a parts kit, Era 1

Goal: Era 1's machines as finished 3D models that look like one family, fit the build grid, and go
from frozen to idle to glowing with one heat value. They are built from code in Blender, so each one
can be rebuilt or restyled at any time, and they are shown working in Unreal.

Owner: agent c (worktree `C:\Dev\AboveAmbient-wt\c`, branch `spec/A01-machine-models`). MCP port: 8003.
Content owner: **no**. You may make new assets under `Content/Machines/` and one new map in your own
worktree, but don't commit them. Commit the scripts that make them. So another agent can own
`Content/` at the same time.

## How this run works
- **Unattended. Hard stop, look (A to D) and number of agents: in Shane's prompt.** At the hard
  stop, whatever the state, finish the report and push.
- Work the stages in order. The main session commits and pushes after every stage and every finished
  machine, naming the files. Never `git add -A`: the assets under `Content/` stay out.
- Don't wait for answers. Make the safest reasonable choice, write it under "Guesses made", carry on.
- The agents of this spec write model code and look at pictures. Only the main session builds C++ or
  starts Unreal, one process at a time. `make.py` lets three Blenders run at once and stops each
  after ten minutes. Leave both limits in.
- Three rounds per machine at most, then go on and list what is still wrong.

## Read first
`AGENTS.md`, `docs/design.md`, `docs/decisions.md`, `Art/machines/README.md` and all of
`Art/machines/`, `Source/AboveAmbient/Public/AABuildTypes.h` (the grid), `Tools/harness/README.md`.

## May touch
`Art/**`, `docs/reports/A01-machine-models.md`, `docs/reports/A01/`, and this spec only to add it to
the branch unchanged. Nothing else is committed.

## What is there, and what nobody has tried yet
`Art/machines/` holds a working kit, four styles, the checks and two samples: the bloomery (19,000
triangles) and a jaw crusher (14,000). It was made on Linux with Blender 5.2.6 as a Python package.
Tested there: the checks, the pictures, the export, and that size, place and vertex colours come out
exactly right in the `.glb`. **Not tried:** Windows, the Blender app, the graphics card, Unreal.

## The contract with the game
| | Rule |
|---|---|
| Size | Whole cells of 1 m. Only a flue or a mast may stand up to 1 m above them |
| Place in Unreal | On x 0 to W, y 0 to D, z 0: the piece's `Origin`, the lowest grid corner. Front faces +y |
| Items in and out | In the middle of a cell's edge, at one height for the whole game: 0.5 m, the top of the belt. **A proposal.** Keep it as one constant in the kit. A machine that is fed from the top gets its own lift |
| Meshes | One, and one more per moving part, with pivot and axis in the `.json`. One material slot |
| Triangles | At most 40,000 a machine, 10,000 to 25,000 is right. Belts at most 1,500 a metre, crates 3,000 |
| Material | One for all machines. Colours come from a small palette, so new colours touch no mesh. Heat and frost are two numbers per instance |
| Collision | 1 to 8 boxes. A player can walk along every side without catching on anything |

## Era 1
Sizes of the stove and the bloomery are the game's. **The others are proposals.**

| Machine | Cells w x d x h | Modelled on | You know it by |
|---|---|---|---|
| Stove | 1 x 1 x 1, flue to 1.9 m | cast-iron box stove | firebox window that glows, damper in the flue |
| Bloomery | 2 x 2 x 3 | sample | tapering shaft, stone arch, glow |
| Crusher | 2 x 3 x 2 | sample, jaw crusher | two flywheels, hopper |
| Kiln | 3 x 3 x 3 | round beehive kiln | low wide dome, iron bands, two fire mouths, chimney |
| Press | 2 x 2 x 3 | friction screw press | big wheel lying flat on top, screw between two columns, a hot bar on the anvil |
| Assembler | 3 x 3 x 2 | fitter's bench | swinging jib, turntable, coil winder, racks of parts. No glow |
| Generator | 2 x 3 x 2 | single-cylinder engine with a water hopper | exhaust stack, one flywheel, round generator with fins. Not to be mistaken for the crusher |
| Belt | 1 m wide: 1 m and 4 m straight, corner, slope, splitter, merger, end | flat belt on rollers | the belt itself is a part of its own, with a second UV channel in metres along it, so the game can make it run |
| Storage | crate 1 x 1 x 1, bin 2 x 2 x 2 | timber with iron corners | how full it is: the contents are a part that slides up |
| Controls | 1 x 1 x 2 | slate switchboard | knife switch, big gauge, thermostat dial, lamps |

Not here: the field station. It is a building and needs its own design.

## Stages

### Stage 0 — Tools (main session alone)
`test_bars` and both samples build, pass, render and export on this PC with the Blender app, on the
graphics card. Fix what Windows or the app breaks. Note the seconds per picture.

### Stage 1 — The way into Unreal (main session alone, before any new machine)
- `Art/machines/unreal/`: a script that imports every `.glb` with its `.json` (Nanite, collision
  boxes, pivots), makes the shared material and builds a map with the machines in rows. It can run
  again at any time. `make-valley-map.ps1` shows how scripts run headless here.
- Prove it with `test_bars`: exactly 100 units wide, the posts stand low to high from x 10 to 90 at
  the front, and each one's vertex colour arrives as 0, 0.25, 0.5, 0.75 and 1. If the import changes
  the numbers, undo that in the material and write down how.
- Then the two samples: frozen, idle and hot side by side, by day and by night, in one picture.

### Stage 2 — Style sheet and kit (at most three agents)
- `Art/machines/STYLE.md`, one page, for the style in the prompt: proportions and working heights
  for a 1.8 m person, how much detail and where, which material for what, one colour for each kind of
  work, what glows, what frosts. **Red, orange and yellow belong to heat, never to paint.**
- What all machines share goes in the kit: one shape for each kind of port (items, power, later
  pipes), feet, nameplate, frame profiles, motor, belt drive, flywheel, door, lamp, chain, lift.
- Give both samples a lift and ports at belt height. Add to `check.py`: port height and place, and
  that moving parts hit nothing in any position.

### Stage 3 — The machines (a workflow, one agent for each)
1. Find out how the real machine works. Write it at the top of the file in up to ten lines, and what
   each visible part does. **Every part has a job.** Real machines are the reference: manuals,
   museums, patents. Never another game's models.
2. Build it, pass the checks, take all five pictures, look at them, fix.
3. A fresh agent gets the pictures only, without the name. It says what the machine does and where
   things go in and out, then lists what is broken (floating, gaps, parts through each other) and
   what looks like a placeholder. The builder fixes; three rounds at most.
- Machine agents change only their own file. What two machines need moves into the kit between
  rounds, by the main session, which then rebuilds all of them.

### Stage 4 — One family
- All machines in one picture by day, running at night, and frozen; and as black outlines. A fresh
  agent matches the outlines to the names. Change the ones it mixes up.
- One agent looks only for what doesn't belong: wrong scale, other edges, other amount of detail.

### Stage 5 — All of it in Unreal (main session alone)
- The whole set in the map: day, night, frozen, hot. Moving parts turn about their pivots.
- 200 machines in view at 1920 x 1080: frame time and GPU time. The target is an RTX 3060-class
  card, so say what the 4090's numbers would mean there, and that it is an estimate.

### If time is left
The items of the Era 1 recipes as small models, at most 500 triangles each: timber, clay, limestone,
native copper, iron ore, crushed ore, charcoal, bricks, quicklime, bloom, bar, plate, rod, soft
copper, wire, frame, coil. No Era 2 machines: their sizes aren't agreed.

## Acceptance
- Every machine passes `check.py`, and the fresh agent named its kind from the pictures.
- No machine has a fault from the "broken" list, or it is in the report.
- `test_bars` passes in Unreal. Every machine stands inside its cells there, and its size is the one
  Blender had, to 1 cm.
- At least nine of ten outlines are matched to the right name.
- A clean checkout rebuilds everything with one command, which has a time cap.

## Report
First the picture of all machines, then: a table (cells, triangles, rounds, last faults), numbers
from Unreal, guesses made, and questions for the lead: belt height, sizes, anything the game code
needs before it can use these. Pictures as `.jpg`, at most 500 KB each, at most 15.

## Out of scope
Game code, `AAAPieceRenderer`, sounds, smoke and steam, the field station, Eras 2 and up. No
downloaded models or textures, no mesh or image generators.
