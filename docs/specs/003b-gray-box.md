# 003b — First-person gray box in a freezing valley (overnight, staged)

Goal: the first walkable build. A first-person player in a gray-box valley at dusk, with day and
night; a build tool for foundations, walls, doors, roofs, a stove and a bloomery; the heat sim
running under it; and a thermal visor. Gray box only: simple shapes and flat materials made for
this project.

Owner: agent b (worktree `C:\Dev\AboveAmbient-wt\b`, branch `spec/003b-gray-box`).
Content owner: **yes** (the only one tonight). MCP port: 8002.

## How this run works
- **Unattended overnight run. Hard stop: the time in Shane's prompt (default 10:40 KST, Monday
  21 December 2026).** At the hard stop, whatever the state, finish the report and push.
- Work the stages **in order**. A stage is done when its tests pass through the harness. Commit at
  the end of each finished stage (`Stage X: ...`) and push, so a crash or a usage limit loses at
  most one stage.
- Do not start a stage you cannot reasonably finish before the hard stop. If time runs out
  mid-stage, finish it cleanly or revert that stage's unfinished work, so the branch always builds
  and every test passes. Describe unfinished work in the report.
- Do not wait for answers. Make the safest reasonable choice, write it under "Guesses made", carry on.
- Placeholder numbers are marked as such in code and config; real content comes later from Shane.
- **Agent a works on spec 003a at the same time**, changing `AASim`. Code against the AASim API as
  it is on `main`. Keep every AASim call in one place (the heat bridge, stage C), so the merge
  tomorrow touches only that class. If the sim lacks something, write it under "Requests for the
  sim" in your report; do not work around it inside `AASim`.
- Builds from both worktrees share one engine install and run one at a time; expect waits.
- Prefer C++ over Blueprints. Make Content assets (the map, materials, a post-process material)
  with scripts checked into `Tools/harness/` where you can, so they can be rebuilt; otherwise say
  in the report how each one was made. Engine basic shapes are fine; nothing from Fab or the
  Marketplace.
- Headless where possible (offscreen captures, `-unattended`). Every run has a count cap and a time
  cap. Stop only processes you started, by PID.

## Read first
`AGENTS.md` (all of it), `docs/design.md`, `docs/decisions.md` (the entries of 2026-12-20),
`docs/sim-model.md`, `docs/reports/001-project-setup.md`, `docs/reports/002-sim-core.md` (the sim
API), `docs/reports/002c-sim-fixes.md` (input limits), `Tools/harness/README.md`.

## May touch
`Source/AboveAmbient/**` except `AASimRunCommandlet.*`; `Source/AboveAmbient/AboveAmbient.Build.cs`;
`AboveAmbient.uproject` (plugins only); `Config/DefaultEngine.ini`, `DefaultGame.ini`,
`DefaultInput.ini`; `Content/**`; `Tools/harness/capture.ps1`, `editor.ps1`, new scripts under
`Tools/harness/` and their rows in its README; `docs/reports/003b-gray-box.md`, `docs/reports/003b/`.

## Must not touch
`Source/AASim/**`, `Data/*.json`, `build.ps1`, `test.ps1`, `sim.ps1`, `_common.ps1`, `docs/` apart
from your report, `AGENTS.md`, agent a's worktree.

## Stages

### Stage A — The player
- A first-person character in C++ with Enhanced Input: WASD, mouse look, sprint (Shift), jump
  (Space), no fall damage. A game mode, player controller and HUD: a crosshair and a small readout
  of frame time, sim ms per tick, time of day, and the temperature at the crosshair in °C.
- An automation test spawns the player in a test map and moves it.

### Stage B — The valley
- `Content/Maps/Valley.umap`, built by a script (`make_valley_map.py` plus a `.ps1` runner) so it
  can be rebuilt: a valley floor about 512 x 512 m with ridges on two sides, a frozen lake, rocks
  and trees as simple shapes, snow-white and gray materials made for this project, sky and fog. A
  field station hut near the spawn, built from the same pieces as the build tool. Make it the
  default game map.
- Day and night: the sun follows a clock; a full day takes 40 real minutes by default (config);
  the game starts at 16:30 game time, before dusk. Nights are dark but playable.
- Ambient temperature follows the clock: a placeholder curve, high -4 °C at 14:00 and low -20 °C at
  05:00, in config, fed to the sim every tick.

### Stage C — The heat bridge
- One world subsystem owns the `FAASimWorld` for a box around the base: 8 x 8 x 2 chunks
  (128 x 128 x 32 m) at 1 m cells, aligned with the build grid. Air above ground; the ground layer
  uses the concrete placeholder until real materials exist.
- The sim steps at a fixed 10 Hz, apart from rendering, with a time cap per frame: if it falls
  behind it runs slow, it never stalls a frame. Report how often it fell behind.
- Mapping, all in this one class: foundations and roofs fill their cells with a solid placeholder;
  walls fill the 1 m cells along their inside face with the insulation or concrete placeholder.
  That is temporary: walls move onto cell faces once spec 003a (stage C) merges. Doors are
  openings. A stove is a machine of 10 kW and the bloomery one of 60 kW (placeholders).
- Tests: a closed hut with a stove warms inside over ten sim minutes; the same hut with its door
  open warms less.

### Stage D — The build tool
- A build menu on the number keys: foundation (4 x 4 m), wall (4 m wide, 4 m high), wall with a
  door (a 1 x 2 m opening), roof (4 x 4 m), stove, bloomery (a gray-box shaft furnace), and remove.
  A ghost preview (green fits, red blocked), R to rotate, 1 m snapping on the heat grid, walls on
  cell faces and foundation edges. No cost or inventory yet.
- Placed pieces live in one C++ manager as data, not as ticking actors.
- Tests: grid snapping and alignment with the sim, wall placement on faces, blocked placement.

### Stage E — The thermal visor
- V toggles a thermal-camera view: surfaces coloured by the sim temperature. Preferred: upload the
  sim box as a 3D texture each sim tick (changed chunks only) and colour each pixel in a
  post-process material from its world position. Fallback: translucent instanced cubes for cells
  away from ambient. Say which you built and why.
- A colour-blind-safe palette (perceptually uniform, such as inferno), range -30 °C to 60 °C by
  default, a legend bar in °C, and the crosshair readout in °C.
- Perf: no hitch above 5 ms from the upload.

### Stage F — Captures and numbers
- With `capture.ps1`: the valley at dusk; the hut with its stove after ten sim minutes, normal and
  through the visor; a night shot; eight frames of heat spreading, through the visor. PNGs in
  `docs/reports/003b/`, at most 500 KB each and 12 files in all.
- Frame time at 1080p on the 4090 with the visor on and 50 placed pieces; sim ms per tick; GPU ms
  of the visor.

### Stage G — The first night (only if time remains)
- A test scenario: the hut with its stove at dusk, then the night at 10x speed; one capture per game
  hour through the visor; inside and outside temperatures in the report.
- Save and load placed pieces.

## Out of scope
Recipes, items, belts and phase change in the game (they arrive with 003a), real art, sound,
menus, inventory and costs.

## Acceptance
`build.ps1` and `build.ps1 -Target Game` pass; `test.ps1` passes (AASim and AboveAmbient tests);
`capture.ps1 -Map Valley` renders; the map opens in the editor with no errors in the log.

## Report
`docs/reports/003b-gray-box.md`: each stage done, partial or not started; how each Content asset was
made; frame and sim numbers; requests for the sim; guesses made; questions for the lead.
