# Agent harness

Build, test, run the sim, capture a frame, play and package the game, and launch the editor, all from the command line.
Every script exits non-zero on failure, has a time cap, and writes its logs to `Tools/harness/out/`
(git-ignored). Nothing here opens a window except `editor.ps1` without `-Headless`.

Run from the repo root with Windows PowerShell. Script execution is off by default on this PC, so:

    powershell -NoProfile -ExecutionPolicy Bypass -File Tools\harness\build.ps1

| Script | What it does | Example |
|---|---|---|
| `build.ps1` | Builds `AboveAmbientEditor` Win64 Development and prints the build time and toolchain. `-Target Game` builds the game without the editor. `-Clean` deletes the target's build products first; `-ProjectFiles` also regenerates the Visual Studio files. `-Analyze` runs MSVC static analysis on the project modules instead of building them and lists the warnings (spec 003a); build again without it afterwards. | `build.ps1 -Clean` |
| `test.ps1` | Runs Unreal automation tests headless and prints pass/fail counts. `-Filter` is a name fragment (join several with `+`); the default runs every `AASim` and `AboveAmbient` test, in five processes side by side. `-Stomp` runs the editor with Unreal's stomp allocator, so a write past the end of a heap block or a use after free crashes the run at once (slower; spec 003a). | `test.ps1 -Filter AASim` |
| `sim.ps1` | Runs the sim benchmarks headless and writes `out/sim.json`: per run the ticks, mean, p50, p99 and max ms per tick, awake and sleeping chunk counts, and memory. The default runs every scenario but `workshops`; `-Scenario` picks one (`hall`, `large`, `building`, `fluid`, `belt`, `stub`, `workshops`). `-Cores N` limits the engine to N CPU cores, for scaling measurements. `-HeatMap <png>` also writes a heat-map picture of the hall straight from the sim data. | `sim.ps1 -Scenario large -CellSize 1 -Parallel 1 -Ticks 600` |
| `sim.ps1 -Scenario workshops` | An evening in twelve huts with five machines each (spec 004, A8), five times and once on one thread, then 600 pieces changed one by one. Fails if the mean step is over `-MaxStepMs` (1), the worst change over `-MaxChangeMs` (2), or two runs differ in one bit. Also prints, without a limit, the same huts on one platform and 48 huts. `-Huts`, `-Repeats`, `-Changes`. About half a minute. | `sim.ps1 -Scenario workshops` |
| `capture.ps1` | Renders one frame of a map offscreen (no editor UI, no window) to a PNG, by default `out/capture-<Map>.png`. `-GameArgs` passes extra switches to the game (listed below); `-Exe` takes the picture in a packaged game; `-MaxKB 500` shrinks the picture until the file is at most that size; `-MaxFrames` raises the cap on frames for long scenarios. One capture at a time in each checkout, and none beside `input-check.ps1`: they share a log. | `capture.ps1 -Map Valley -GameArgs "-AAHour=0"` |
| `perf.ps1` | Measures the running game offscreen at 1920x1080 (`-Width`, `-Height`): frame, GPU, game-thread and render-thread times, sim ms per tick and how often the sim fell behind, each with the thermal visor off and on, and the visor's GPU cost as the difference. Writes `out/perf.json` and `out/perf.png` (the scene with the visor on). `-ExtraPieces` adds placed pieces (33 makes 41 with the station); `-Machines N` adds N machines at work, every seventh of them a store (70 for 60 machines); `-FrameLimit` is the most frames a second (0, no limit, by default); `-Exe` measures a packaged game. | `perf.ps1 -Machines 60 -SimAdvance 600 -View '0,-9,3,-14,-90'` |
| `package.ps1` | Makes the game into a program without the editor, `Saved\Package\AboveAmbient.exe`, and checks it there (`input-check.ps1`, `window-check.ps1`); if that fails, the package before comes back. Beside the game lies `AboveAmbient-at-14.cmd`: the same game from 14:00 on, six minutes before the night's test and not 100 seconds. `-Machines` builds the machine models (`Content/Machines`) again first, `-Fresh` cooks everything again, `-SkipCheck` checks nothing. 2 to 5 minutes; the models take 6 to 14 more. | `package.ps1` |
| `prepare-machines.ps1` | Gives the built machine meshes (`Content/Machines`) the triangles that the crosshair goes by in a packaged game. `package.ps1` calls it; the editor and the tests don't need it. | `prepare-machines.ps1` |
| `window-check.ps1` | Checks what a person gets who starts the packaged game with a double click, on a Windows desktop that nobody sees: a window over the whole screen, the map, a log without errors, Alt+F4. | `window-check.ps1` |
| `hands.ps1` | A pair of hands: plays the game by keys and mouse and gives a picture after each action. `-Start` starts it offscreen, `-Do "W 1.5; mouse 300 -40; E"` acts, `-Stop` ends it, `-Help` lists all actions. The game stands still between actions; after a click it goes on for at least 0.3 s, so that a second click is not taken for a double one. `-Session <name>` keeps several games apart (`out/hands/<name>`); `-Exe` plays a packaged game. It never touches the player's saves. To begin from a saved game put its `quick.json` into `out/hands/<name>/`, start with `-KeepSave` and press F7. | `hands.ps1 -Start -Session p1` |
| `input-check.ps1` | Presses every key of the game the way Windows would and checks what happened: walking, tools, every tile of the build menu by key, by click and by its key without the menu, windows, E at every kind of thing, recipes, rows, fast time, save and load with the whole state compared. A new key of the game needs a check in `AAInputProbe.cpp`, or the run fails. `-Exe` checks a packaged game. Writes `out/input.json`. One to two minutes. | `input-check.ps1` |
| `evenings.ps1` | The four scripted evenings of spec 004 (B8), headless and side by side: a player arrives at 16:30 on the Valley map, builds, sets the machines to work and leaves them alone until 07:30. Prints what was built when, a table by the hour, the board's text in the morning and whether it came as the spec says; writes `out/evenings/evening-N.json`. `-Evening 3,4` plays only these, `-CrateOnly` gives the second bloomery without ore and charcoal for its night, `-PressBetween` puts the press between the two bloomeries, `-Quiet` leaves out the tables, `-Pictures <folder>` takes five pictures instead. Exit code 0 only if every evening ended as the spec says, 2 if one came out otherwise (at present evening 3), 1 if a run failed. | `evenings.ps1 -Evening 3` |
| `random-players.ps1` | Forty players who do 500 things each at random, the same for the same number (spec 004, B9), and the whole world looked over after each: pieces, goods, joules, rooms, nights, saves, the screen. Two to five minutes; `-Jobs 3` splits them over processes. `-First 17 -Players 1` plays number 17 again; a fault prints the last twenty things; `-Careful` compares with a loaded copy after every one of them. Logs: `out/random-N.log` for part N. `-Days 10` instead leaves the base of the second evening alone for ten days, one line a day; it fails too if a step takes more than twice as long on the last three days as on the first three. Exit code 0 only without a fault. | `random-players.ps1 -Jobs 3` |
| `pie-check.ps1` | Checks "press Play in the editor": starts a headless editor on the given MCP port, starts and stops Play-in-editor through the editor's own MCP tools (`-Sessions` times, `-Seconds` each), stops the editor, and fails if the log has an error, ensure or assertion in that stretch. Refuses to run if something already answers on the port: a checkout other than a, b or c takes a free one of its own, say 8037. Nobody is at the keys. | `pie-check.ps1 -Port 8002` |
| `editor.ps1` | Launches the editor for this worktree with its MCP port (a=8001, b=8002, c=8003) and waits until MCP answers. `-Headless` runs it without a window and stops it after `-MaxMinutes`; `-Stop` stops the one it started; `-AllTools` turns the engine's tool search off. | `editor.ps1 -Port 8001 -Headless` |
| `mcp-check.ps1` | Sends MCP `initialize` and `tools/list` to a running editor, prints the tool count and names, writes `out/mcp-<port>.json`. | `mcp-check.ps1 -Port 8001` |
| `make-sandbox-map.ps1` | One-off, Content owner only: builds `Content/Maps/Sandbox.umap` from `make_sandbox_map.py`. Refuses to replace an existing map. | `make-sandbox-map.ps1` |
| `make-valley-map.ps1` | Content owner only: builds `Content/Materials/` from `make_materials.py` and `Content/Maps/Valley.umap` from `make_valley_map.py`, so both can be rebuilt from text. `-Force` replaces an existing map; `-MaterialsOnly` and `-MapOnly` run one half; `-VisorOnly`, `-PiecesOnly` and `-GhostOnly` rebuild only those materials. Existing materials are rebuilt in place, so references to them stay valid; that fails while a game of the same checkout is running. Build the project first. | `make-valley-map.ps1 -Force` |

`_common.ps1` holds what the scripts share: finding the engine, and running a process with a log,
a time cap and a kill by PID. It is not run by itself.

## Game switches for `capture.ps1 -GameArgs`
| Switch | What it does |
|---|---|
| `-AAHour=22.5` | Starts the game clock at that hour (default 16.5, from `Config/DefaultGame.ini`). |
| `-AAGameSpeed=10` | Game speed: the clock and the heat sim run that many times faster. 0 holds the clock still. |
| `-AAView=x,y,z,pitch,yaw` | Puts the player's feet at x, y, z (metres) and turns the view (degrees; pitch up is positive, yaw 0 looks east). |
| `-AASimAdvance=S` | Runs the sim S seconds ahead at once before the capture (caps: 100,000 steps and 120 s). The clock stays where it is. |
| `-AANumbers=1` | Writes the sim's numbers of the place and of every machine into the log, to hold beside the picture. |
| `-AADoorOpen=1` | Opens every door and vent (0 closes them). |
| `-AAStove=0` | Removes every stove. |
| `-AAExtraPieces=N` | Places N more pieces in rows of small rooms east of the hut, for frame-time numbers. |
| `-AAMachines=N` | Places N machines (at most 100) with full stores south of the hut, at work (used by `perf.ps1 -Machines`). Add `-AASimAdvance=600`, or the hearths are still cold. |
| `-AAMachineRow=rest\|run\|half\|frozen` | A row of all the machine models in that state; a list gives one row each. A number such as `0.7` is a heat: how far their fires and hot parts glow. `-AAMachineTurn=0..3` turns each row, `-AAMachineBoxes=1` draws cells and collision boxes. |
| `-AAYard=1` | Lays out every piece in all four turns, to look at. |
| `-AAPlace=<piece>,x,y,z,turns` | Places single pieces anywhere, several with `/` between them, by their save names (`Wall`, `Press` ...); x, y, z are whole metres. For pictures. |
| `-AAWorkshop=1` | Puts up the timber hut of spec 004's table 4 east of the station (8 x 12 m; bloomery, crusher, press, assembler, a store). 2: its door stands open; 3: the roof vent too; 4: a stretch of wall is missing; 5: the roof is missing. |
| `-AAEvening=N` | Evening 1 to 4 of `evenings.ps1`, together with one of the next two switches. `-AAEveningCrateOnly=1` and `-AAEveningPress=1` are the script's `-CrateOnly` and `-PressBetween`. |
| `-AAEveningUntil=4.5` | Plays the evening up to that hour before the picture is taken; an hour before 12 is the next morning. Use it with `-AAGameSpeed=0`, so that the clock then stands still, and with `-WarmupFrames 240`: after the default 90 frames the light outdoors has not settled. |
| `-AAEveningOut=<file.json>` | Plays the evening to 07:30, writes down what came of it and ends the game (used by `evenings.ps1`). |
| `-AABuildSlot=N` | Selects build slot N (1 to 7), so the ghost and the tool's line show. |
| `-AAShowHand=<piece>` | Puts a piece into the hand by its save name (`Wall`, `RoofVent`, `Press` ...), or `Remove`. `-AAShowTurns=N` turns it by N quarter turns; `-AAShowSweep=pitch,yaw` holds the button and turns the view there, for a row (needs `-WarmupFrames 900`). |
| `-AAShowStore=start\|poor\|none` | Places a store 5 m to the player's left with the starting goods, with too little of everything, or none. |
| `-AAWindow=Board` | Opens a window (`Build`, `Board`, `Keys` ...); `-AACursor=x,y` puts its cursor there. The build menu's tiles are as high as their words need, so take a tile's place from a picture first, or use its key. The line of the hand is not drawn while a window is open. |
| `-AAShowView=<name>` | A made-up state of a window, the room panel or fast time, whatever the game is doing. Machines: `Press`, `PressSlow`, `PressCold`, `PressAsks`, `AssemblerWarm`, `AssemblerHot`, `AssemblerWaits`, `CrusherOff`, `CrusherNoStore`, `Bloomery`, `BloomeryFirst` (its first bloom, the hearth still warming), `BloomeryHeats`, `BloomeryWaits`, `BloomeryNoCharcoal`, `BloomeryOre` (its ore ends before its charcoal), `BloomeryBoth` (two of them on one store), `KilnNew`, `KilnHeats`, `Kiln`, `KilnCools`, `KilnWaits`, `KilnNoFuel`, `KilnAsks` (it asks before a batch is given up, as `PressAsks` does after a click), `Stove`, `StoveNoFuel`, `StoveOff`. Stores: `Store`, `StoreEmpty`, `StoreFull`. Rooms: `Room`, `RoomCold`, `RoomHall`, `RoomVent` (only a roof vent is open), `Outdoors`, `OutdoorsOpen` (a warm room 12 m away has its door open), `OutdoorsOpenFar` (twelve of them, the longest the line gets), `UnderRoof`, `UnderRoofOpen` (not closed in, and two rooms have a door open), `UnderRoofAhead` (the gap that one looks at). Others: `Fast`, `FastSlow`, `FastStopped`, `FastHot`, `Keys`. |
| `-AAShowNight=<name>` | A made-up night on the notice board and the status panel: `first`, `underway`, `late`, `passed`, `order` (the third order stands), `cold`, `hot`, `moved`, `tonight`, `many`. |
| `-AAVisor=1` | Switches the thermal visor on and brings its texture up to date at once. |
| `-AAHud=0` | Hides the HUD. `-AADevHud` shows the developers' box with frame and sim times (F3 in the game). |
| `-AAFrameLimit=N` | The most frames a second in this run (0: no limit). |
| `-AAPerfOut=<file.json>` | Measures before the picture is taken (used by `perf.ps1`): `-AAPerfFrames=N` frames with the visor off, then N with it on. |
| `-AAInputProbeOut=<file.json>` | The key and mouse check (used by `input-check.ps1`). |
| `-AAHands=<folder>` | Waits for actions in that folder (used by `hands.ps1`). |
| `-AAQuickSave=<file.json>` | Where the save key writes and the load key reads in this run, in place of `Saved/SaveGames/quick.json`. Read in any run. |

A material that is drawn for the first time on this PC compiles its shaders in the background and is
invisible until they are ready (a few seconds, once). If a capture lacks the build ghost or the
visor, run it again or give it `-WarmupFrames 900`. After a change of a material throw the first picture away.

Console commands for one capture or measurement, without a build: set the environment variable `UE-CmdLineArgs`
to `-ExecCmds="r.X 1, r.Y 0"` before calling `capture.ps1` or `perf.ps1` (`fov 60` gives a longer lens).

From Git Bash set `MSYS_NO_PATHCONV=1` for arguments like `/Game/Maps/Valley`, or it turns them into Windows paths.

## Notes
- The engine is found from `EngineAssociation` in `AboveAmbient.uproject` (registry, then the
  launcher's install list). Set `AA_UE_ROOT` to an engine folder to override.
- Test names start with their module (`AASim.World.StepAdvancesTick`), so a filter on the module
  name selects that module's tests.
- At most six Unreal runs go at once over all checkouts; a script waits for its turn. Set `AA_EDITOR_SLOTS`
  (at most 12) for games that mostly stand still, such as those of `hands.ps1`.
- The machine models are built, not committed: `Content/Machines` is empty after a fresh checkout, and the game then
  shows gray boxes and says so. `package.ps1` builds them if they are missing, `package.ps1 -Machines` or
  `Art/machines/build.ps1 -Unreal` builds them again.
- A packaged game that people start keeps its saves, settings and log in `%LOCALAPPDATA%\AboveAmbient\Saved`;
  harness runs of it (`-Exe`) keep theirs in `out/packaged-user`.
- The packaged game is a Development build, and the engine opens a port for its profiler in every such game: Windows
  asks once for each folder it is started from whether it may use the network. The game needs no network; either
  answer will do.
- Longer searches than the suite's: `AASim.GameCalls` drives the sim with the game's calls at random and reads the
  environment variables `AA_GAME_FIRST_SEED`, `AA_GAME_SEEDS` and `AA_GAME_SECONDS`; an error names its seed.
- `AASim.PlayerCases` holds the sim against numbers of a second program, written from the spec. If `Data/` or a rule is
  changed on purpose, those numbers have to be made again.
- With tool search on (the engine default), MCP `tools/list` returns 4 meta-tools (`list_toolsets`,
  `describe_toolsets`, `describe_tools`, `call_tool`) and the real tools are reached through them.
- On a timeout a script stops the process it started, and that process's children, by PID.
  It never kills by name, and it leaves the shared `zenserver` and `UnrealTraceServer` alone.
- Builds from all worktrees share one engine install, and the engine's `Build.bat` takes a lock per
  install, so builds run one at a time and may wait for another agent's build. The time cap
  includes that wait.
- `sim.ps1` scenarios hold placeholder content only, but for `workshops`. Heat scenarios (`hall`, `large`, `building`) run at 1.0 m
  and 0.5 m cells, serial and parallel, unless `-CellSize` or `-Parallel` narrow that down. Every
  run has a count cap (`-Ticks`) and a time cap (`-MaxSecondsPerRun`), and the whole process has
  `-TimeoutSec`. `sim.ps1 -Scenario stub -Ticks 10000` is the old empty-world run.
