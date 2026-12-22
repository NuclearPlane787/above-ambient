# 003b — First-person gray box in a freezing valley: report

Agent b, branch `spec/003b-gray-box`, worktree `C:\Dev\AboveAmbient-wt\b`. Unattended run on Monday
21 December 2026, started 03:05 KST. Hard stop 10:40 KST.

## Summary
- **All stages are done, A to G**, each committed and pushed when its tests passed.
- **All acceptance checks pass through the harness**: `build.ps1`, `build.ps1 -Target Game`,
  `test.ps1` (108 tests: 84 AASim, 24 AboveAmbient), `capture.ps1 -Map Valley`, and the map opens
  in the editor with 0 errors and 0 warnings in its map check.
- **Frame time at 1080p with 50 placed pieces and the visor on: 3.1 ms** (about 320 frames a
  second). Sim: 0.3 to 0.5 ms per tick, never behind. The visor costs under 0.1 ms of GPU time.
- **The two most important findings are about the sim, not the game.** With the sim as it is on
  `main`:
  1. **Walls and doors barely matter.** A closed hut with a 10 kW stove gains 28.9 K in ten sim
     minutes, but opening the door costs 0.05 K. The game only shows a door effect (0.76 K) through
     a labelled stand-in in the heat bridge. Details under stage C.
  2. **The cold night does not reach the base.** The sim couples only the outer faces of its box
     to the ambient temperature. Through the first night the clock's ambient fell to −20 °C, and
     the air 20 m from the hut fell from −5.1 to −8.1 °C. A second stand-in ("wind", **off by
     default**) holds open-sky air at ambient; with it the same hut ends the night 12 K colder.
     Details under stage G.

  Both are under "Requests for the sim".
- **A bug that made the game unplayable was in every commit up to stage F, and is fixed in the
  stage G commit.** The player controller had switched its own tick off, and that tick is where the
  engine processes keys and the mouse: in the running game no key did anything. Every test up to
  then called the functions behind the keys directly, so all of them passed. I found it only when
  I wrote a test that sends key events. Details under stage A.
- Nobody has played it: I cannot hold a mouse. Keys and the mouse are now tested by sending the
  events to the player controller, in a test and in the running game (`input-check.ps1`). That
  leaves out one step: from Windows to the game's viewport. Play in the editor is started and
  stopped twice by `pie-check.ps1`, without errors, but with nobody at the keys.

## How to try it
`Tools\harness\editor.ps1 -Port 8002` opens the editor on the Valley map; press Play. Keys:

| Key | Does |
|---|---|
| W A S D, mouse | move, look |
| Left Shift, Space | sprint, jump |
| 1 to 7 | build menu: foundation, wall, wall with door, roof, stove, bloomery, remove |
| Left mouse | place the piece, or remove the marked one |
| R | rotate a wall (ignored at a foundation, where the wall takes the nearest edge) |
| Q | put the tool away |
| E | open or close the door under the crosshair |
| V | thermal visor |
| F6, F7 | save the placed pieces, load them again |

## Stage A — The player: done
- `AAAPlayerCharacter` (capsule, camera at 1.6 m, no body mesh), `AAAPlayerController`,
  `AAAGameMode`, `AAAHUD`. Enhanced Input, with the actions and the key mapping built in code:
  there are no input assets in `Content/`.
- HUD (canvas, no assets): crosshair; readout of frame ms, sim ms per tick, time of day, ambient
  air temperature and the temperature under the crosshair in °C.
- No fall damage: nothing damages the player yet; a test drops the player 30 m and it lands.

Tests (`AboveAmbient.Player.*`): the player is logged in through the game mode into an in-memory
world with a floor, then walked, turned, sprinted, jumped and dropped.

| Measured | Value |
|---|---|
| Walking, 2 s | 8.54 m (limit 6 to 9.5 m) |
| Sprinting, 2 s | 14.50 m (at least 1.4 x walking) |
| Jump height | 1.03 m (limit 0.6 to 1.5 m) |

### The input bug, and how keys are tested now
`AAAPlayerController`'s constructor had `PrimaryActorTick.bCanEverTick = false`. I wrote it in stage
A, thinking the controller had no per-frame work of its own. But `APlayerController::TickActor` is
where the engine turns key and mouse events into actions, so in the running game nothing
happened on any key. The tests of stages A to F called `MoveInput`, `SelectSlot`, `Toggle` and so on
directly, and checked the key mapping as data; none sent a key. The captures could not show it
either: they place the player with a harness switch.

Fixed by deleting that line. Two checks now send real key and mouse events to
`APlayerController::InputKey`, the call the game viewport makes, so the mapping context, the
actions and their bindings are all exercised:

- `AboveAmbient.Player.KeysDriveThePlayer` (headless): W, S, D, A, Shift with W, Space, the mouse,
  2, R, 7, 5, Q, left mouse (places a stove, then removes it) and V. It failed on every key before
  the fix.
- `Tools\harness\input-check.ps1`: the same idea in the running game, offscreen, in the Valley map,
  with the engine's own loop and a real local player. It also builds, uses the door and saves.
  With the bad line put back for one run it reports 0 cm for W, no turn for the mouse, no slot,
  no visor and no jump, and fails; that is what the game did on every key before the fix.

| `input-check.ps1`, in the running game | Result |
|---|---|
| W held for 1 s | 417 cm forward, 0 cm sideways, stops on release |
| Mouse 200 counts right, 100 forward | yaw +8.4 degrees, pitch +4.2 degrees (looks up) |
| 2, then Q | build slot 2, then none |
| V, then V | visor on, then off |
| Space | jumped 103 cm |
| 5 and left mouse, looking at the snow beside the hut | 17 pieces, then 18: a stove is placed |
| 7 and left mouse, looking at that stove | 17 pieces again |
| E, then E, looking at the hut's door | door open, then shut |
| F6 | the save file is written; the HUD says "Saved 17 pieces" |
| One more stove, then F7 | 18 pieces, then 17; the HUD says "Loaded 17 pieces" |
| The engine's view mode before and after | unchanged |

The headless test world needed one more change to make this testable: the controller now asks
Enhanced Input to build its key mappings at once when it adds its mapping context, not at Enhanced
Input's next tick (a tick the test world does not run).

**A second catch, from looking at the picture that run leaves behind:** saving was first on F5,
and the picture came out as the engine's shader-complexity debug view. In development builds the
engine binds F1 to F5, F9 and F11 to debug commands of its own, and F5 is "viewmode
shadercomplexity": every save would have turned the screen green. Saving and loading moved to
F6 and F7 (the commit "Stage G" itself still has F5 and F6), and `input-check.ps1` now fails if the
view mode changes during the run.

**A third catch, from an independent read of the code** (a second agent, read-only, asked to look
for faults that tests calling functions directly would miss): W and S held together did not
cancel, and neither did A and D. Enhanced Input's default takes the largest value of the keys on
an action, so one key won: W with S walked 404 cm in a second. The move action now adds its keys
up, and the key test holds opposite keys together. The same read found no fault in object
lifetime, the visor's render-thread code, subsystem order or tick settings; its other two
findings are under stage G (loading a large base) and "Not checked" (packaging).

Not pressed by either check: 1, 3, 4 and 6. They go through the same mapping and
binding code as the keys that were pressed, and the mapping is checked as data.

Mouse speed: 0.042 degrees per mouse count (`LookSensitivity` 0.6 in config, times the engine's
default mouse scale of 0.07). A placeholder; nobody has felt it.

## Stage B — The valley: done
- `Content/Maps/Valley.umap`, built by `make-valley-map.ps1` (`make_materials.py`, then
  `make_valley_map.py`). 823 actors: a snow floor, two ridges of cones 256 m north and south of
  the middle (so the floor between them is 512 m wide), a higher row behind each, low hills far up
  and down the valley, a frozen lake, 70 rocks, 204 trees (trunk, cone, snow cap). Everything is
  an engine basic shape with a flat material of this project; a test checks that.
- Sky: one C++ actor (`AAAEnvironment`) with sun, moon, sky atmosphere, sky light, fog and
  exposure limits. It follows the game clock.
- Clock (`UAATimeOfDaySubsystem`): a day takes 40 real minutes, start 16:30, sunrise 07:30, sunset
  17:30, all in `Config/DefaultGame.ini`. Nights are moonlit: dark, and everything can be seen.
- Ambient temperature: a placeholder curve, two half cosines through −20 °C at 05:00 and −4 °C
  at 14:00, in config. At the 16:30 start it is −5.1 °C, at midnight −16.0 °C.
- The field station hut is not in the map file. An `AAAFieldStation` actor marks its place, and
  when play begins it asks the build manager for 17 pieces (4 foundations, 7 walls, 1 wall with a
  door, 4 roofs, 1 stove): the same pieces the build tool places, seen by the sim the same way.
  For that, the piece data and the manager were written in this stage, not in stage D.
- Valley is the default game map and the editor startup map.

Tests: `AboveAmbient.TimeOfDay.Clock`, `.AmbientAndSun`, `AboveAmbient.Valley.DayAndNightLights`,
`.MapContents` (loads the .umap and counts what is in it), `.FieldStationHut` (a player inside is
held by the closed door, walks out through the open one, and is stopped by a wall).

![The valley at dusk](003b/valley-dusk.png)

![Night, the hut's door open](003b/night.png)

## Stage C — The heat bridge: done
`UAAHeatBridgeSubsystem` owns the `FAASimWorld`. **`AAHeatBridgeSubsystem.cpp` is the only file of
the game module that includes AASim**; everything else asks the bridge.

- Box: 8 x 8 x 2 chunks, 128 x 128 x 32 cells of 1 m, x and y from −64 to 64 m around the world
  origin, z from −2 to 30 m. Sim cell = build-grid cell + (64, 64, 2). The lowest two layers are
  ground (concrete placeholder), the rest air.
- Stepping: 10 Hz of sim time, from an accumulator, apart from rendering. Two caps per frame: 64
  steps and 4 ms (config). One step per frame is always allowed. If steps are still owed after
  that, they are dropped and counted: the sim runs slow, the frame is not held up.
- Before every step the clock's ambient temperature goes into the sim.
- Mapping: foundations, roofs and walls fill their cells with the insulation placeholder (see
  below why not concrete); a wall fills the 1 m cells along its inside face (temporary, as the
  spec says); a door's two cells are air while it is open and wall while it is closed; a stove is
  a 10 kW machine in one cell, a bloomery a 60 kW machine in 2 x 2 x 3 cells.
- Two stand-ins for physics the sim does not have yet live in the bridge, both labelled and both
  switchable in config: air through an open doorway (on; see below) and wind over open ground
  (off; see stage G).

### Tests and numbers
`AboveAmbient.Heat.HutWarmsAndOpenDoorWarmsLess`: the field station hut (8 x 8 m, air inside
6 x 6 x 4 m), its stove, ten sim minutes (6,000 steps), ambient held at −5.07 °C.

| | Inside air, mean | Gain |
|---|---|---|
| Start | −5.07 °C | |
| Door closed, after 10 sim minutes | 23.83 °C | 28.90 K (test asks for at least 5 K) |
| Door open, after 10 sim minutes | 23.07 °C | 28.14 K: 0.76 K less (test asks for at least 0.25 K less) |
| Open air 20 m from the hut | −5.06 °C | |
| Stove | 408 °C | |

`AboveAmbient.Heat.PiecesMapToSimCells` checks cell by cell that foundations, roofs, walls, the
door (closed and open), the stove and a bloomery are where the grid says, that removing a wall
keeps the corner cell it shares with another wall, that removing the stove stops its heat, and
that the clock's ambient reaches the sim.

`AboveAmbient.Heat.FixedStepAndFrameBudget`:

| Check | Result |
|---|---|
| Three seconds at 60, 30 and 144 frames a second | 30 steps each time, give or take one |
| Three seconds at game speed 10 | 300 steps, give or take two |
| Normal play | never behind |
| Overload on purpose (speed 1,000, 0.1 s frames: 1,000 steps asked per frame, 20 frames) | 430 to 439 steps taken over the runs, behind in 20 of 20 frames, 1,956 to 1,957 sim seconds dropped and counted, worst frame 4.3 to 4.5 ms |

**How often the sim fell behind:** never in any normal run. All three `perf.ps1` runs (900 frames each
at about 325 frames a second, 50 pieces, 4 stoves) report 0 frames behind, and so do the two
first-night runs at ten times game speed (47,399 and 47,401 frames, 14,000 steps each). It fell
behind only in the test above that asks for 1,000 x speed.

Sim cost: 0.11 ms per step headless with the hut alone; 0.30 to 0.48 ms per tick in the running
game at 1080p with 50 pieces and 4 stoves.

### What the sim on `main` does with a hut (please read)
I measured three things while making the test pass. They are the reason for two choices below.

1. **With concrete foundations the hut gains only 4.08 K** in ten sim minutes (−5.07 to −1.00 °C)
   and the stove stays at 55 °C: the stove's heat goes into the slab, as report 002 warned
   (its problem 5). With the insulation placeholder under it, the hut gains 28.90 K and the stove
   runs at 408 °C. So foundations use insulation for now; the material of each kind of cell is a
   line in `Config/DefaultGame.ini`.
2. **A door makes almost no difference: 0.05 K.** With no stand-in, or with one that only mixes
   the cells next to the doorway, the closed hut ended at 23.83 °C and the open one at 23.78 °C.
3. **Walls barely hold heat in.** Air temperatures along a line through the hut at head height
   after ten minutes, door closed, in °C (the wall cells are at −4 and 3):

   | x (m) | −6 | −5 | −4 wall | −3 | −2 | −1 | 0 | 1 | 2 | 3 wall | 4 | 5 |
   |---|---|---|---|---|---|---|---|---|---|---|---|---|
   | °C | −4.2 | −3.8 | −3.1 | −1.0 | 2.3 | 6.6 | 11.1 | 13.4 | 9.3 | 3.9 | 1.0 | −1.3 |

   The curve runs through the walls without a step. Two causes, both in the sim's numbers:
   game-scaled insulation conducts better (4 W/m K) than game-scaled still air (2.6 W/m K), so a
   metre of wall is a worse barrier than a metre of air; and nothing moves air, so a room does
   not mix and a doorway does not exchange. What a hut does today is stop warm air rising (the
   roof). The "28.9 K" is the mean of a steep gradient around the stove.

Because of 2, the bridge has a **stand-in for air moving through an open doorway**
(`MixOpenings`, `OpeningMixPerStep` in config, 0 switches it off): every step the air in an open
doorway and the air within 3 m on either side move half of the way to their common temperature.
It moves heat, it never makes any. It is a placeholder to be deleted when spec 003a's rooms and
openings arrive. Even so the door costs only 0.76 K, because at game scale air holds very little
heat (specific heat x 0.01) next to what conduction carries (conductivity x 100).

## Stage D — The build tool: done
- Number keys select: 1 foundation (4 x 4 m), 2 wall (4 x 4 m), 3 wall with a door (1 x 2 m
  doorway, the second metre along the wall), 4 roof (4 x 4 m), 5 stove, 6 bloomery (a shaft furnace:
  square base, round shaft, narrower throat), 7 remove.
- The tool follows the crosshair (reach 12 m), snaps to the 1 m heat grid and shows a ghost:
  green fits, red blocked, with the reason in the HUD. R rotates walls. A wall aimed at a foundation
  takes the nearest edge and faces outwards; elsewhere it lies on the nearest cell face. A wall
  aimed at the top of a wall stacks on it; a roof aimed over a foundation covers that foundation.
- Pieces are plain data (`FAAPiece`: type, grid origin, rotation, door state) in one manager,
  `UAABuildSubsystem`. No piece is an actor and nothing ticks for them. One renderer actor draws
  them all as instanced meshes with collision.
- Blocked: overlapping cells; a second wall on the same stretch of a cell face (whichever way it
  faces); anything through a machine; outside the build area (the sim box); below the ground; where
  the player stands. Walls may share a corner cell and may stack.
- No cost and no inventory.

Tests: `AboveAmbient.Build.SnapsToTheHeatGrid` (a stove lands in the cell under the crosshair
and the sim cell of the same number becomes the machine, also at the corner of the sim box; 1 m
steps; levels), `.WallsSitOnCellFaces` (four facings in the open, four edges of a foundation,
from outside the edge, stacking, the doorway), `.BlockedPlacement` (45 checks),
`.ToolPlacesRotatesAndRemoves` (a logged-in player selects slots, aims, places, is refused, opens
a door with E, removes).

## Stage E — The thermal visor: done, the preferred way
**Built: the 3D texture and the post-process material**, not the cube fallback. It worked on the
first render, so there was no reason to fall back.

- The sim box is kept in a 128 x 128 x 32 volume texture, one 32-bit float per cell, in kelvin
  (2 MB). `M_AA_ThermalVisor` is a post-process material after the tone mapper. For each pixel it
  takes the world position, steps 5 cm behind the surface along the normal (so a wall shows the
  wall's temperature, not the air's), reads the texture there, exactly one cell deep along the
  axis the surface faces and smoothed across the other two, and colours it.
- Palette: inferno, ten stops, −30 °C to 60 °C (config). A test checks that lightness rises with
  every degree (CIE L* from 0.1 to 98.0), which is what makes it readable without colour vision.
  A little shading from the normal keeps shapes apart.
- Legend: a bar on the right in °C with a marker at the crosshair temperature. The crosshair
  readout in °C is in the top-left box ("aim").
- Building with the visor on: the visor replaces the whole picture, and that hid the translucent
  build preview. While the visor is on, the HUD draws the preview as outlines instead (green fits,
  red blocked or marked for removal). Checked by eye on a capture, not by a test.
- Upload: the visor reads the sim through the heat bridge a few layers per frame within a time
  budget (1.5 ms while on), compares with what the texture holds, and uploads only the 16-cell
  chunks in which a cell moved more than 0.02 K. While the visor is off it keeps the texture fresh
  at a lower budget (0.4 ms), so switching on shows current temperatures at once.

| Measured (`AboveAmbient.Visor.TextureFollowsTheSim`, headless) | Value |
|---|---|
| First pass | 128 of 128 chunks |
| One sim second later, one stove burning | 4 of 128 chunks |
| A whole pass over the box | 12.4 ms of game-thread time, spread over 8 frames |
| Most that one frame spent on the visor | 1.9 to 2.1 ms over three runs (limit 5 ms) |
| Passes in 4 s at 60 frames a second | 28 or 29 (7 a second) |
| Texture against sim after a pass | within 0.02 K at 4,000 cells |

In the running game (`perf.ps1`, below) the worst frame spent 2.0 ms on it. The GPU side of an
upload is at most 6 chunks of 16 KB in these scenes. The worst frame of the three runs was 4.37 ms
with the visor on and 4.23 ms with it off.

The pass costs 12 ms because the bridge can only read the sim one cell at a time (see "Requests
for the sim", 5).

The hut after ten sim minutes:

![Inside, normal view](003b/hut-stove-normal.png)

![Inside, through the visor, after ten sim minutes](003b/heat-spread-8-600s.png)

## Stage F — Captures and numbers: done
12 pictures in `docs/reports/003b/`, the largest 499 KB (498,784 bytes): 11 made by
`Tools\harness\captures-003b.ps1` and the sheet of the first night by `first-night.ps1` (both call
`capture.ps1`). The three normal views were shrunk
from 1280 x 720 to fit 500 KB; the visor views are 1280 x 720.

Heat spreading from a cold start, through the visor, 2 s, 5 s, 15 s, 30 s, 60 s, 2 min, 5 min and
10 min of sim time (the last one is above):

![2 s](003b/heat-spread-1-2s.png)
![5 s](003b/heat-spread-2-5s.png)
![15 s](003b/heat-spread-3-15s.png)
![30 s](003b/heat-spread-4-30s.png)
![60 s](003b/heat-spread-5-60s.png)
![2 min](003b/heat-spread-6-120s.png)
![5 min](003b/heat-spread-7-300s.png)

### Frame and sim numbers
`Tools\harness\perf.ps1`: Valley, 1920 x 1080, offscreen, RTX 4090, 50 placed pieces (the hut's 17
and 33 more in rooms east of it, 4 stoves in all), sim run 120 s ahead first, 300 frames with the
visor off and then 300 with it on. Three runs: the first two after stage F, the third (after the
slash) after stage G's last code change. Another agent was building and testing on the same PC
during all of them.

| | Visor off | Visor on |
|---|---|---|
| Frame ms, mean | 3.02 (3.04) / 3.06 | 3.04 (3.08) / 3.15 |
| Frame ms, 99th percentile | 3.81 (3.94) / 3.80 | 3.75 (4.24) / 3.94 |
| Frame ms, worst | 4.21 (4.06) / 4.23 | 4.26 (4.36) / 4.37 |
| GPU ms, mean | 2.41 (2.41) / 2.42 | 2.43 (2.43) / 2.45 |
| Game thread ms, mean | 1.11 (1.12) / 1.14 | 1.26 (1.25) / 1.36 |
| Sim ms per tick, mean | 0.327 (0.306) / 0.366 | 0.295 (0.335) / 0.483 |
| Sim ms per tick, worst | 0.395 (0.371) / 0.419 | 0.410 (0.467) / 0.635 |
| Frames the sim fell behind | 0 (0) / 0 | 0 (0) / 0 |
| Visor read-and-upload, ms per frame, mean | 0.45 (0.46) / 0.47 | 1.67 (1.68) / 1.71 |
| Visor read-and-upload, ms, worst frame | 0.88 (0.83) / 0.91 | 1.91 (1.81) / 1.97 |

- **Frame time with the visor on and 50 pieces: 3.04, 3.08 and 3.15 ms** (about 320 frames a second).
- **Sim: 0.30 to 0.48 ms per tick**, under 0.5 % of a 100 ms tick. All 128 chunks are awake all the time
  (see "Requests for the sim", 6).
- **GPU ms of the visor: 0.02 to 0.03 ms** (mean GPU frame time on minus off). That is at the
  edge of what this measurement can tell apart; "under 0.1 ms" is the safe reading.
- The frame is limited by the render thread (3.0 ms), not by the game thread or the sim.

Four times the pieces (`perf.ps1 -ExtraPieces 183 -Frames 2000`: 200 pieces, 18 stoves, 2,000 frames
with the visor off and 2,000 with it on):

| 200 pieces, 18 stoves | Visor off | Visor on |
|---|---|---|
| Frame ms, mean | 3.45 | 3.42 |
| Frame ms, 99th percentile | 4.74 | 4.49 |
| Frame ms, worst | 17.57 | 5.01 |
| GPU ms, mean | 2.55 | 2.56 |
| Sim ms per tick, mean (worst) | 0.407 (0.695) | 0.412 (0.663) |
| Frames the sim fell behind | 0 | 0 |
| Visor read-and-upload, ms, worst frame | 3.91 | 2.53 |

One frame of the 4,000 took 17.6 ms, in the half with the visor off; I do not know why. The
visor's own worst in that half was 3.9 ms, against a budget of 0.4 ms. Its budget is checked
between layers, so it cannot stop inside one; whether that was one slow layer read or the same
stalled frame as the 17.6 ms one, I did not find out. Both are under the 5 ms limit for the
upload, but 3.9 ms is closer to it than the 50-piece runs suggest.

## Stage G — The first night, and saving: done
### The first night
`Tools\harness\first-night.ps1` runs it in the real game, offscreen: the Valley map, the field
station hut with its stove burning and its door shut, the clock set to 17:00 (half an hour before
sunset), then 14 game hours at ten times game speed, to 07:00. Each game hour the clock stops, the
visor's texture is brought up to date, one picture is taken through the visor from inside the hut,
and the temperatures are read. One game hour is 100 s of sim time (a day is 40 real minutes), so
the night is 1,400 s of sim time: 14,000 steps. It takes 140 s.

The same scenario runs headless under `test.ps1` as `AboveAmbient.Night.FirstNightAtTenTimesSpeed`
(60 frames a second, 8,400 frames). It ends on the same temperatures as the run in the game, to
0.1 K.

One picture per game hour, with the sim as it is on `main` (mean air inside, and open air 20 m
from the hut):

![The first night, one picture per game hour](003b/first-night.png)

Temperatures in °C. "Open air" is the mean of the lowest 4 m, 20 m east of the hut. "Coldest" is
the coldest air cell inside the hut.

| Clock | Ambient (clock) | Sim as it is: open air | inside, mean | inside, coldest | With wind stand-in: open air | inside, mean | inside, coldest |
|---|---|---|---|---|---|---|---|
| 17:00 | −5.5 | −5.1 | −5.1 | −5.1 | −5.1 | −5.1 | −5.1 |
| 18:00 | −6.7 | −5.1 | 4.4 | −4.9 | −6.6 | 4.1 | −5.1 |
| 19:00 | −8.0 | −5.2 | 11.3 | −4.6 | −7.9 | 10.4 | −5.4 |
| 20:00 | −9.5 | −5.4 | 16.1 | −4.4 | −9.3 | 14.3 | −6.0 |
| 21:00 | −11.2 | −5.6 | 19.5 | −4.2 | −10.9 | 16.4 | −6.7 |
| 22:00 | −12.8 | −5.9 | 21.9 | −4.0 | −12.5 | 17.5 | −7.6 |
| 23:00 | −14.5 | −6.1 | 23.3 | −3.8 | −14.0 | 17.5 | −8.7 |
| 00:00 | −16.0 | −6.4 | 24.2 | −3.8 | −15.5 | 17.1 | −9.8 |
| 01:00 | −17.4 | −6.7 | 24.8 | −3.7 | −16.8 | 16.4 | −11.0 |
| 02:00 | −18.5 | −7.0 | 25.2 | −3.7 | −17.9 | 15.6 | −12.1 |
| 03:00 | −19.3 | −7.3 | 25.5 | −3.8 | −18.7 | 14.9 | −13.1 |
| 04:00 | −19.8 | −7.6 | 25.6 | −3.8 | −19.2 | 14.3 | −13.9 |
| 05:00 | −20.0 | −7.8 | 25.7 | −3.9 | −19.4 | 13.8 | −14.6 |
| 06:00 | −19.5 | −8.0 | 25.7 | −4.0 | −18.9 | 13.4 | −14.9 |
| 07:00 | −18.1 | −8.1 | 25.7 | −4.1 | −17.6 | 13.4 | −14.9 |

| | Sim as it is | With wind stand-in |
|---|---|---|
| Sim steps | 14,000 | 14,000 |
| Sim ms per tick, mean (worst) | 0.235 (0.86) | 0.318 (1.70) |
| Frames the sim fell behind | 0 of 47,399 | 0 of 47,401 |
| Stove at 07:00 | 410 °C | 407 °C |
| Hottest air cell inside at 07:00 | 150 °C | 138 °C |

What the night shows:

1. **With the sim as it is, the night is not cold.** The clock's ambient temperature falls 15 K;
   the open air near the hut falls 3 K. The sim loses heat to ambient only through the outer faces
   of its box, 60 m away, and the ground (2 m of concrete placeholder, set to the ambient
   temperature of the moment play begins) holds the air above it where it was. A test shows the same
   in two sim minutes: ambient set to −20 °C, open air near the ground still at −6.0 °C, air 20 m
   up at −12.4 °C. So the hut's night is ten minutes of warming up and then a steady state, and
   the HUD shows two different outside temperatures: "air" (the clock's) and "aim" (the sim's).
2. **With the wind stand-in the night arrives.** Open air follows the clock to within 0.6 K. The
   hut peaks at 17.5 °C at 22:00 to 23:00 and then loses 4 K as the night deepens, ending 12 K
   colder than without wind.
3. **Either way the room is not one temperature.** After a whole night with a 10 kW stove, the air
   next to the stove is at 138 to 150 °C and the coldest air cell in the same room is below freezing
   (−4 °C as the sim is, −15 °C with wind). A mean of 25.7 °C hides that. Nothing mixes the air of a
   room. A player standing by the door would freeze beside a stove at 400 °C.

**The wind stand-in** (`ApplyOutdoorAir` in the heat bridge; `bOutdoorAirFollowsAmbient` in
`Config/DefaultGame.ini`, **off by default**; `-AAOutdoorAir=1` for one harness run): every 5 sim
steps, every air cell that has only air above it up to the top of the box is set to the ambient
temperature. Air under a roof is left to the sim; take the roof off and the room goes to ambient
(`AboveAmbient.Heat.OutdoorAirStandIn`). It costs 0.02 ms per sim step in the test and 0.08 ms in
the night run. It is off by default so that every other number in this report is the sim as it is,
and because it is a second piece of made-up physics in the bridge. Whether it should be on for the
first play is question 1 for the lead.

The first two runs of the night each counted one frame in which the sim fell behind (1.4 and 1.7
sim seconds dropped). It was the frame in which the harness wrote a picture to disk, counted as
game time at ten times speed. The scenario now lets two frames pass before the clock runs again,
and both runs above report 0.

### Saving and loading placed pieces
- F6 saves, F7 loads; the HUD says what happened ("Saved 17 pieces"). Not F5 and F9: the engine
  uses those for debug commands in development builds (see stage A). The file is
  `Saved/SaveGames/pieces.json`: text, with a format name and a version (1).
- Saved per piece: type (by a fixed name), grid position, rotation, door open or shut, in the
  order placed. **Not saved: temperatures, the clock, the player.** After a load the pieces start at
  the ambient temperature, as newly placed ones do.
- Loading replaces everything placed. The whole file is checked first: if it is not a save of
  this version, or any entry is malformed, nothing changes and the HUD gives the reason. A
  well-formed piece that does not fit (outside the build area, or in the way of an earlier one) is
  left out and counted.

Loading a large base: every change to the pieces used to rebuild everything drawn, so loading
1,000 pieces with drawing on took 4.97 s of frozen game. A load (and the field station hut) now
rebuilds what is drawn once: 0.04 s (`AboveAmbient.Save.LargeBaseLoadsQuickly`). Placing by hand
still rebuilds everything drawn on each click. Placing the 1,000 one by one took 3.9 s in the
headless test, which works out at roughly 8 ms for a click at 1,000 pieces and 1.6 ms at 200 if
the cost grows evenly; I did not time single clicks. It is one long frame per click, and it
grows with the base.

Tests: `AboveAmbient.Save.PiecesRoundTrip` (a base of 23 pieces, door open, walls in all four
rotations, one piece at the edge of the build area: saved, emptied, loaded, and every piece is back;
the sim sees the loaded stove, doorway and bloomery, and the stove heats; through a file as well;
an empty base), `.DamagedSavesAreRefused` (22 damaged texts, from empty to "rotation 4", each
refused with a reason and the base untouched; then a save with two misfits), `.Keys` (F6, F7, the
path). The tests never write the player's own quick-save file, and neither does `input-check.ps1`:
its run is told to use `Tools/harness/out/input-quicksave.json` (`-AAQuickSave=`).

## How each Content asset was made
All of `Content/` is built by scripts from text. Nothing is from Fab, the Marketplace or another
game; the meshes are the engine's own basic shapes, referenced, not copied.

| Asset | Made by | What it is |
|---|---|---|
| `Content/Materials/M_AA_Flat` | `make_materials.py` | One flat colour: parameters Color and Roughness. Pieces use it with colours set in C++ |
| `MI_AA_Snow`, `MI_AA_Rock`, `MI_AA_Ice`, `MI_AA_Trunk`, `MI_AA_Canopy` | `make_materials.py` | Instances of `M_AA_Flat` for the map: placeholder snow-white and grays |
| `M_AA_Ghost` | `make_materials.py` | Translucent, unlit: the build preview |
| `M_AA_ThermalVisor` | `make_materials.py` | The visor's post-process material; its pixel code is in the script |
| `Content/Maps/Valley.umap` | `make_valley_map.py` | The valley. Seeded, so a rebuild gives the same layout |

Run `Tools\harness\make-valley-map.ps1 -Force` to rebuild all of it (`-MaterialsOnly`, `-MapOnly`
and `-VisorOnly` do parts). Materials are rebuilt in place, so the map keeps its references. The
materials script needs a renderer for the shader compile and runs the commandlet with
`-AllowCommandletRendering`; it opens no window.

`Content/Maps/Sandbox.umap` is untouched.

## Harness changes
- `capture.ps1`: `-GameArgs` (switches for the game), `-MaxKB` (shrink for reports; a KB is 1,000
  bytes here) and `-MaxFrames` (a higher frame cap for long scenarios).
- New: `make-valley-map.ps1`, `make_materials.py`, `make_valley_map.py`, `perf.ps1`,
  `captures-003b.ps1`, `first-night.ps1`, `input-check.ps1`, `pie-check.ps1`. Rows and the list of game
  switches are in `Tools/harness/README.md`.
- The game switches (`-AAView`, `-AAHour`, `-AASimAdvance`, `-AAVisor` and others) only do
  something in a run started by `capture.ps1`, except `-AAHour` and `-AAGameSpeed` (read by the
  clock) and `-AAQuickSave` (the save file's path), which work in any run.
- `editor.ps1` is unchanged.

## Final checks
Run after the last code change of the branch.

| Check | Result |
|---|---|
| `build.ps1` | BUILD OK |
| `build.ps1 -Target Game` | BUILD OK |
| `test.ps1` | 108 run, 108 passed (84 AASim, 24 AboveAmbient), 56 s |
| `input-check.ps1` | INPUT OK |
| `capture.ps1 -Map Valley` | CAPTURE OK |
| Map in the editor (`editor.ps1 -Port 8002 -Headless`, then `-Stop`) | Map check: 0 errors, 0 warnings. MCP answered on 8002 |
| `pie-check.ps1 -Port 8002`: Play in the editor, two sessions of 10 s, through the editor's MCP tools `StartPIE` and `StopPIE` | PIE OK: the Valley is brought up for play twice (0.18 s to start), the hut's 17 pieces are placed, both sessions stop cleanly, 0 error lines. Two warnings, both the editor's own about its window layout version |
| Files changed | only ones on the spec's "may touch" list |

The editor log has 14 lines "LogAutomationTest: Error: Condition failed". They are printed before
"Initializing Engine", next to the engine's own error self-tests, before any map is loaded or any
game code runs, and they are in every editor run of this branch (the test runs too; the offscreen
game runs have none). I did not check whether a build of `main` prints them.

## Requests for the sim
1. **Rooms and openings (the airflow of spec 003a).** Until air moves, a door changes a hut by
   0.05 K, and a heated room is not one temperature: after a night with a 10 kW stove the air
   beside the stove is at 150 °C and the coldest air in the same 6 x 6 m room is at −4 °C. The
   bridge's stand-in (`MixOpenings`) should be deleted when rooms arrive. What the game needs
   from the sim: the air of a room mixes, and an open doorway cools a heated room by an amount a
   player notices within a minute or two.
2. **Open air that follows the ambient temperature.** The sim loses heat to ambient only through
   the outer faces of the simulated region. With the whole 128 m box simulated, as spec 003b
   asks, the air around a base does not follow the clock: ambient fell 15 K through the night and
   the air near the hut fell 3 K. Wanted: air that is open to the sky is held at, or pulled
   towards, ambient by the sim itself (wind), and the same for the ground's surface if that is
   meant. The bridge's stand-in (`ApplyOutdoorAir`, off by default) shows the effect and should
   then be deleted.
3. **Walls that insulate.** On `main` a metre of the insulation placeholder is a worse barrier
   than a metre of still air (4 against 2.6 W/m K after scaling). When walls move onto cell faces,
   a wall's conductance needs to be well below that of the air it replaces, or a hut still will
   not hold heat.
4. **A call to remove a machine.** There is none. The bridge switches a removed stove off and
   leaves its entry in the sim; entries pile up as the player builds and removes, and would be
   written into saves.
5. **Reading temperatures in bulk, and which chunks changed.** The visor needs the whole box.
   `CopySlice` looks every cell up by hash: 0.39 ms per 128 x 128 layer, 12 ms for the box, which
   the visor has to spread over 8 frames. Wanted: copy one chunk's temperatures in one call, and a
   per-chunk "changed since step N" (or "awake") query. Then the visor could refresh every tick
   for a fraction of a millisecond.
6. **A changing ambient temperature wakes every chunk, every tick.** `SetAmbientTemperature`
   wakes all chunks whenever the value changes, and the clock changes it every step. In the game
   128 of 128 chunks are awake all the time; sleeping never happens. It costs little at this size
   (0.3 ms) but defeats sleeping at scale.
7. **The floor as a heat sink** (report 002, problem 5): with concrete under a stove the hut gains
   4 K, with insulation 29 K. A decision on floor materials, or on how a machine couples to what
   it stands on, would let foundations be concrete again.
8. **A heater that is not a tripping machine.** A stove is given limits of 400 / 600 / 300 °C so
   that it keeps burning; with the sim's placeholder limits (70 / 90 / 50 °C) it would throttle
   itself at 70 °C. A heat source without warn and trip temperatures would say what is meant.

## What changes in the bridge when spec 003a merges
Only `Source/AboveAmbient/Private/AAHeatBridgeSubsystem.cpp` calls AASim. The places to touch:
`Initialize` (materials, `Heat.Init`), `RefreshCells` (walls onto cell faces instead of cells),
`MixOpenings` (delete when rooms exist), `ApplyOutdoorAir` and `UpdateSkyFloor` (delete when the
sim handles open air), `HandlePieceChanged` (`AddMachine`, removing machines),
`StepOnce` (`SetAmbientTemperature`, `Step`), and the read functions (`GetTemperature`,
`GetMaterial`, `CopySlice`). `AAThermalVisorComponent.cpp` reads through the bridge's
`CopyLayerKelvin`.

## Guesses made
- **Foundations are sunk.** A foundation's top is at its grid level and it fills the cell layer
  below (on the ground: the top layer of the ground). It is drawn 5 cm proud, so the player can
  walk onto it. The alternative, a slab 1 m high on the ground, cannot be stepped onto.
- **Sim materials:** insulation placeholder for foundations, roofs and walls; concrete for the
  ground. See stage C for why foundations are not concrete.
- **A roof fills a 1 m cell layer but is drawn 0.3 m thick**; a wall fills a 1 m row of cells but
  is drawn 0.2 m thick, just inside its cell face. The drawn shapes are what walls will be once
  they sit on faces.
- **Doors open and close** (E). The spec says "doors are openings"; its test needs both states.
- **The build area is the sim box.** Placing outside it is refused ("outside the build area").
- **The sim box is fixed around the world origin**, and the hut and the player start are there.
  The lake, the ridges and most trees are outside it and read as ambient in the visor.
- **Ground: 2 m of concrete placeholder**, with the sim's default heat loss on all six faces of
  the box, the bottom included.
- **New material arrives at the ambient temperature**: placing a wall, roof or machine sets its
  cells to ambient. A foundation keeps the ground's temperature.
- **Stove and bloomery limits** 400 / 600 / 300 °C (warn, trip, reset), in config.
- **The doorway stand-in**, and its strength of one half per step over 3 m.
- **The wind stand-in is off by default**, so the game shows the sim as it is. On, it sets
  open-sky air to ambient every 5 steps; the ground is left to the sim.
- **The clock runs on frame time and the sim on its own accumulator**, both times game speed. If
  the sim ever falls behind, the clock runs ahead of it by the dropped time.
- **Day:** sunrise 07:30, sunset 17:30, sun 28 degrees up at midday, east is +X. The moon stands
  still and fades in as the sun sets. Light levels and exposure limits were set by looking at
  captures.
- **Valley layout:** ridges north and south, the valley running east to west; the floor is a
  3 km slab so nobody walks off an edge; the numbers of rocks and trees.
- **Valley is also the editor startup map**, so every headless test run loads it.
- **The player test's "test map" is a world made in memory** with the project's game mode and a
  floor, not a .umap: nothing to keep in `Content/`, and the test logs a real player in.
- **Extra keys** the spec does not name: left mouse (place, remove), Q (put away), E (door).
- **A wall at a foundation ignores R** and faces outwards on the nearest edge.
- **A piece cannot be placed where the player stands** (foundations excepted).
- **A warm light on every stove and bloomery.** Not asked for; without it a closed hut is black
  in the normal view.
- **Visor details:** 5 cm behind the surface; smoothing across cells in the surface's plane;
  0.02 K change threshold; the texture is kept fresh while the visor is off.
- **The sky shows as ambient in the visor**, like everything outside the sim box.
- **The first night runs from 17:00 to 07:00** with the door shut, starting from a cold hut with
  the stove just lit, and is seen from inside the hut.
- **Saving:** a text file of pieces only, on F6 and F7, one quick-save slot. A load replaces
  everything placed. Temperatures, the clock and the player are not saved.
- **`.uproject` is unchanged**: Enhanced Input is enabled by default in the engine.

## Not checked, or weaker than it looks
- **Not played by a person.** Keys and the mouse were sent to the player controller by code, not
  pressed: the step from Windows to the game's viewport (focus, mouse capture) is untested. Mouse
  speed and all movement speeds are untried by a hand.
- **Tests run headless without a renderer.** The ghost, the visor's picture and the HUD were
  checked by eye on captures, not by a test.
- **A material's first use compiles shaders in the background** (a few seconds, once per PC):
  until then the ghost or the visor is invisible. Captures use a longer warm-up for that.
- **The visor lags the sim by up to one pass** (about 0.15 s).
- **The 28.9 K is a mean over a steep gradient**, not a room at one temperature (stage C).
- **GPU time of the visor** is a difference of two means that differ by 0.02 to 0.03 ms.
- **Keys 1, 3, 4 and 6 were not pressed**, by code or by hand.
- **A packaged game was not built or tried, and would not work as it is.** The visor and ghost
  materials and the engine's basic shapes are loaded by path, and `Data/materials.json` is read
  from the project folder; nothing tells the cooker to include them. In a packaged game the
  heat sim would be off and V would do nothing. Running from the editor or with `-game` is not
  affected. Found by reading, not by packaging.
- **Loading does not move the player.** If a loaded piece appears where the player stands, the
  player is inside it.
- **A load leaves the old stoves' machines in the sim**, switched off (request 4).
- **All timings were taken while another agent built and tested on the same PC.**

## Questions for the lead
1. The wind stand-in: should it be on for the first play (`bOutdoorAirFollowsAmbient=True`)?
   Off, the night is not cold in the sim and the HUD's "air" and "aim" disagree outdoors. On,
   the night is cold, by physics made up in the bridge.
2. Foundations as insulation in the sim: acceptable until floors get real materials, or should
   they be concrete and the hut stay cold (4 K in ten minutes)?
3. Keep the doorway stand-in until 003a merges, or switch it off (`OpeningMixPerStep=0`) so the
   first play shows the sim exactly as it is?
4. Should the player be able to build outside the 128 m box? That needs the box to grow or move.
5. The visor shows temperature only. A person may want some of the normal picture mixed in, to
   find their way with the visor on. Which?
6. A roof is 1 m thick in the sim and 0.3 m on screen until walls and slabs sit on faces. Leave it?
7. Is the night too bright or too dark? See `003b/night.png`.
8. `input-check.ps1` and `pie-check.ps1` each found or guard against a fault the acceptance list
   in the spec could not see (dead input; a game key on an engine debug key; Play in the editor).
   Should they join the checks every game-side spec must pass?
