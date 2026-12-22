# Agent harness

Build, test, run the sim, capture a frame, and launch the editor, all from the command line.
Every script exits non-zero on failure, has a time cap, and writes its logs to `Tools/harness/out/`
(git-ignored). Nothing here opens a window except `editor.ps1` without `-Headless`.

Run from the repo root with Windows PowerShell. Script execution is off by default on this PC, so:

    powershell -NoProfile -ExecutionPolicy Bypass -File Tools\harness\build.ps1

| Script | What it does | Example |
|---|---|---|
| `build.ps1` | Builds `AboveAmbientEditor` Win64 Development and prints the build time and toolchain. `-Clean` deletes the target's build products first; `-ProjectFiles` also regenerates the Visual Studio files. `-Analyze` runs MSVC static analysis on the project modules instead of building them and lists the warnings (spec 003a); build again without it afterwards. | `build.ps1 -Clean` |
| `test.ps1` | Runs Unreal automation tests headless and prints pass/fail counts. `-Filter` is a name fragment (join several with `+`); the default runs every `AASim` and `AboveAmbient` test. `-Stomp` runs the editor with Unreal's stomp allocator, so a write past the end of a heap block or a use after free crashes the run at once (slower; spec 003a). | `test.ps1 -Filter AASim` |
| `sim.ps1` | Runs the sim benchmarks headless and writes `out/sim.json`: per run the ticks, mean, p50, p99 and max ms per tick, awake and sleeping chunk counts, and memory. The default runs every scenario; `-Scenario` picks one (`hall`, `large`, `building`, `fluid`, `belt`, `stub`). `-Cores N` limits the engine to N CPU cores, for scaling measurements. `-HeatMap <png>` also writes a heat-map picture of the hall straight from the sim data. | `sim.ps1 -Scenario large -CellSize 1 -Parallel 1 -Ticks 600` |
| `capture.ps1` | Renders one frame of a map offscreen (no editor UI, no window) to a PNG, by default `out/capture-<Map>.png`. `-GameArgs` passes extra switches to the game (listed below); `-MaxKB 500` shrinks the picture until the file is at most that size; `-MaxFrames` raises the cap on frames for long scenarios. | `capture.ps1 -Map Valley -GameArgs "-AAHour=0"` |
| `perf.ps1` | Measures the running game offscreen at 1920x1080: frame, GPU, game-thread and render-thread times, sim ms per tick and how often the sim fell behind, each with the thermal visor off and on, and the visor's GPU cost as the difference. Writes `out/perf.json` and `out/perf.png`. `-ExtraPieces` adds placed pieces (33 makes 50 with the hut). | `perf.ps1 -Frames 300` |
| `captures-003b.ps1` | Makes 11 of the 12 pictures of the spec 003b report again, into `docs/reports/003b/`, each at most 500 KB. `-Only` picks pictures by name. The twelfth is `first-night.ps1 -Sheet docs\reports\003b\first-night.png`. | `captures-003b.ps1 -Only heat-spread` |
| `first-night.ps1` | The first night in the running game, offscreen: the hut and its stove from 17:00 for 14 game hours at 10x speed, one picture through the thermal visor and one row of temperatures (ambient, open air, inside the hut, stove) per game hour. Writes `out/night/night-NN.png`, `out/night/night.json` and a sheet of all pictures (`-Sheet`, at most `-MaxKB`). `-Wind` switches the stand-in for wind on. About 4 minutes. | `first-night.ps1 -Wind` |
| `input-check.ps1` | Checks in the running game, offscreen, that keys and the mouse drive the player: the game presses W for a second, moves the mouse, taps 2, Q and V and jumps, then places and removes a stove, opens and shuts the hut door, saves and loads, with the events going in where the viewport hands them to the player controller. Fails if any key does not do its job, or if a key also triggers one of the engine's debug keys. Writes `out/input.json`. | `input-check.ps1` |
| `pie-check.ps1` | Checks "press Play in the editor": starts a headless editor on the given MCP port, starts and stops Play-in-editor through the editor's own MCP tools (`-Sessions` times, `-Seconds` each), stops the editor, and fails if the log has an error, ensure or assertion in that stretch. Refuses to run if something already answers on the port. Nobody is at the keys. | `pie-check.ps1 -Port 8002` |
| `editor.ps1` | Launches the editor for this worktree with its MCP port (a=8001, b=8002, c=8003) and waits until MCP answers. `-Headless` runs it without a window and stops it after `-MaxMinutes`; `-Stop` stops the one it started; `-AllTools` turns the engine's tool search off. | `editor.ps1 -Port 8001 -Headless` |
| `mcp-check.ps1` | Sends MCP `initialize` and `tools/list` to a running editor, prints the tool count and names, writes `out/mcp-<port>.json`. | `mcp-check.ps1 -Port 8001` |
| `make-sandbox-map.ps1` | One-off, Content owner only: builds `Content/Maps/Sandbox.umap` from `make_sandbox_map.py`. Refuses to replace an existing map. | `make-sandbox-map.ps1` |
| `make-valley-map.ps1` | Content owner only: builds `Content/Materials/` from `make_materials.py` and `Content/Maps/Valley.umap` from `make_valley_map.py`, so both can be rebuilt from text. `-Force` replaces an existing map; `-MaterialsOnly` and `-MapOnly` run one half; `-VisorOnly` rebuilds only the thermal visor material. Existing materials are rebuilt in place, so references to them stay valid. Build the project first. | `make-valley-map.ps1 -Force` |

`_common.ps1` holds what the scripts share: finding the engine, and running a process with a log,
a time cap and a kill by PID. It is not run by itself.

## Game switches for `capture.ps1 -GameArgs`
| Switch | What it does |
|---|---|
| `-AAHour=22.5` | Starts the game clock at that hour (default 16.5, from `Config/DefaultGame.ini`). |
| `-AAGameSpeed=10` | Game speed: the clock and the heat sim run that many times faster. 0 holds the clock still. |
| `-AAView=x,y,z,pitch,yaw` | Puts the player's feet at x, y, z (metres) and turns the view (degrees; pitch up is positive, yaw 0 looks east). |
| `-AABuildSlot=N` | Selects build slot N (1 to 7), so the ghost and the build menu show. |
| `-AADoorOpen=1` | Opens every door (0 closes them). |
| `-AAStove=0` | Removes every stove. |
| `-AAExtraPieces=N` | Places N more pieces in rows of small rooms east of the hut, for frame-time numbers. |
| `-AASimAdvance=S` | Runs the heat sim S seconds ahead at once before the capture (caps: 100,000 steps and 120 s). |
| `-AAVisor=1` | Switches the thermal visor on and brings its texture up to date at once. |
| `-AAHud=0` | Hides the HUD. |
| `-AAPerfOut=<file.json>` | Measures before the picture is taken (used by `perf.ps1`): `-AAPerfFrames=N` frames with the visor off, then N with it on. |
| `-AAOutdoorAir=1` | Switches the heat bridge's stand-in for wind on for this run (0: off), whatever the config says: air with open sky above it is held at the ambient temperature. |
| `-AANightOut=<folder>` | The first-night scenario (used by `first-night.ps1`), with `-AANightStart=H`, `-AANightHours=N` and `-AANightSpeed=S`. |
| `-AAInputProbeOut=<file.json>` | The key and mouse check (used by `input-check.ps1`). |
| `-AAQuickSave=<file.json>` | Where the save key writes and the load key reads in this run, in place of `Saved/SaveGames/pieces.json`. Read in any run. |

A material that is drawn for the first time on this PC compiles its shaders in the background and is
invisible until they are ready (a few seconds, once). If a capture lacks the build ghost or the
visor, run it again or give it `-WarmupFrames 900`.

## Notes
- The engine is found from `EngineAssociation` in `AboveAmbient.uproject` (registry, then the
  launcher's install list). Set `AA_UE_ROOT` to an engine folder to override.
- Test names start with their module (`AASim.World.StepAdvancesTick`), so a filter on the module
  name selects that module's tests.
- With tool search on (the engine default), MCP `tools/list` returns 4 meta-tools (`list_toolsets`,
  `describe_toolsets`, `describe_tools`, `call_tool`) and the real tools are reached through them.
- On a timeout a script stops the process it started, and that process's children, by PID.
  It never kills by name, and it leaves the shared `zenserver` and `UnrealTraceServer` alone.
- Builds from all worktrees share one engine install, and the engine's `Build.bat` takes a lock per
  install, so builds run one at a time and may wait for another agent's build. The time cap
  includes that wait.
- `sim.ps1` scenarios hold placeholder content only. Heat scenarios (`hall`, `large`, `building`) run at 1.0 m
  and 0.5 m cells, serial and parallel, unless `-CellSize` or `-Parallel` narrow that down. Every
  run has a count cap (`-Ticks`) and a time cap (`-MaxSecondsPerRun`), and the whole process has
  `-TimeoutSec`. `sim.ps1 -Scenario stub -Ticks 10000` is the old empty-world run.
