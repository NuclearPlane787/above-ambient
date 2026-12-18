# 001 — Project setup and agent harness

Goal: create the Above Ambient Unreal 5.9 C++ project, enable Epic's Unreal MCP, and build the
harness every later spec depends on. No gameplay.

Owner: agent a (worktree `C:\Dev\AboveAmbient-wt\a`, branch `spec/001-project-setup`).
Content owner: yes (only one empty map).

## Context
- Engine: Unreal Engine 5.9.x from the Epic launcher, default path `C:\Program Files\Epic Games\UE_5.9`.
  Confirm the real path first; don't assume.
- Compiler: Visual Studio 2026 (MSVC 14.5x, Windows SDK 10.0.26100). VS 2022 is also installed for an
  unrelated UE 5.6 project. This project must build with VS 2026.
- Read `AGENTS.md` first. The repo is public.

## May touch
`AboveAmbient.uproject`, `Source/`, `Config/`, `Content/Maps/` (one empty map), `Tools/harness/`,
`.gitignore` (append only), `docs/reports/001-project-setup.md` and `docs/reports/001/`.

## Must not touch
Anything else, in particular `docs/design.md`, `docs/decisions.md`, `AGENTS.md`, `LICENSE`.

## Work
1. **Project, created without the New Project wizard.** Write `AboveAmbient.uproject` by hand
   (`EngineAssociation` = 5.9), no starter content. Two modules:
   - `AboveAmbient`: game module (Runtime).
   - `AASim`: Runtime module that depends on `Core` only. Plain data, no UObjects/Actors, no editor deps.
     For now it holds a stub `FAASimWorld` with `Step(float Dt)` and a tick counter. No heat sim yet.
   Add `AboveAmbient.Target.cs`, `AboveAmbientEditor.Target.cs`, and the modules' `.Build.cs`.
   Generate project files with UnrealBuildTool (`-projectfiles`).
2. **MCP.** Find Epic's MCP plugin under `Engine/Plugins` (look for "ModelContextProtocol"/"MCP"; use the
   exact plugin name you find) and enable it in the `.uproject`. Do not hard-code port 8000:
   each worktree's editor uses its own port (a=8001, b=8002, c=8003) via `-ModelContextProtocolPort=<port>`.
3. **One empty map**: `Content/Maps/Sandbox.umap`, set as the editor and game default map.
4. **Build-parallelism cap.** Put `BuildConfiguration.xml` in `%APPDATA%\Unreal Engine\UnrealBuildTool\`
   with `MaxParallelActions` = 6 (the PC has 16 threads; up to 2-3 agents build at once). Don't put it under Documents (that folder syncs to
   OneDrive). Note the exact setting in the report. Don't pin a compiler globally: the 5.6 project needs VS 2022.
   If UBT picks the wrong compiler for this project, pin VS 2026 in this project's Target.cs files only.
5. **Harness** (`Tools/harness/`, PowerShell, each script exits non-zero on failure, writes logs to
   `Tools/harness/out/`, which is git-ignored):
   - `build.ps1`: builds `AboveAmbientEditor` Win64 Development. Prints build time.
   - `test.ps1 [-Filter AASim]`: runs Unreal automation tests headless (`UnrealEditor-Cmd`, `-unattended
     -nullrhi -nosplash`), parses the results, prints pass/fail counts, exits non-zero on any failure.
   - `sim.ps1 -Ticks N`: runs `FAASimWorld` for N steps headless (a commandlet is fine) and writes
     `out/sim.json` with ticks, total ms, mean and p99 ms per tick.
   - `capture.ps1 -Map Sandbox -Out <png>`: renders one frame of the map to a PNG, without the editor UI.
   - `editor.ps1 -Port <n>`: launches the editor for this worktree with its MCP port.
   - `README.md`: one line per script, with an example.
6. **Tests**: at least two AASim automation tests (e.g. Step advances the tick counter; Dt=0 changes nothing).

## Acceptance (all through the harness)
- `build.ps1` exits 0 from a clean clone (after `git lfs pull`).
- `test.ps1 -Filter AASim` runs ≥ 2 tests, all pass.
- `sim.ps1 -Ticks 10000` writes `out/sim.json`.
- `capture.ps1 -Map Sandbox` writes a PNG. Copy it to `docs/reports/001/sandbox.png` (small).
- With `editor.ps1 -Port 8001` running, an MCP `initialize` + `tools/list` request to
  `http://127.0.0.1:8001/mcp` succeeds. Put the tool count and the first ~20 tool names in the report.

## Perf budget
None yet. Record clean and incremental build times in the report.

## Out of scope
Heat simulation, gameplay, UI, art, Blueprints beyond the empty map, any Fab/third-party asset.

## Report
`docs/reports/001-project-setup.md` per `docs/reports/README.md`. Include the engine path, the exact
MCP plugin name, the compiler/SDK versions UBT used, any 5.9.0 bugs hit and workarounds.
