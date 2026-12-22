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
| `capture.ps1` | Renders one frame of a map offscreen (no editor UI, no window) to a PNG, by default `out/capture-<Map>.png`. | `capture.ps1 -Map Sandbox -Out C:\temp\sandbox.png` |
| `editor.ps1` | Launches the editor for this worktree with its MCP port (a=8001, b=8002, c=8003) and waits until MCP answers. `-Headless` runs it without a window and stops it after `-MaxMinutes`; `-Stop` stops the one it started; `-AllTools` turns the engine's tool search off. | `editor.ps1 -Port 8001 -Headless` |
| `mcp-check.ps1` | Sends MCP `initialize` and `tools/list` to a running editor, prints the tool count and names, writes `out/mcp-<port>.json`. | `mcp-check.ps1 -Port 8001` |
| `make-sandbox-map.ps1` | One-off, Content owner only: builds `Content/Maps/Sandbox.umap` from `make_sandbox_map.py`. Refuses to replace an existing map. | `make-sandbox-map.ps1` |

`_common.ps1` holds what the scripts share: finding the engine, and running a process with a log,
a time cap and a kill by PID. It is not run by itself.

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
