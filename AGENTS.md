# Rules for agents working on Above Ambient

Above Ambient is an original 3D factory game in Unreal Engine 5, built on this PC (RTX 4090).
Its core is a real heat and airflow simulation; structural load and geology come later.
Read `docs/design.md` and the spec you were given before writing any code.

## How work is assigned
- You work on exactly one spec: `docs/specs/NNN-name.md`.
- You work in your own worktree (`C:\Dev\AboveAmbient-wt\<letter>`) on branch `spec/NNN-name`.
- Touch only the files and folders your spec lists. If you need more, stop and say so in your report.
- When done, write `docs/reports/NNN-name.md` (see `docs/reports/README.md`) and push your branch.
  Shane merges. Never merge or push to `main` yourself.

## Hard rules
- Never edit `docs/design.md`, `docs/decisions.md`, another spec, or another agent's report.
- Clean room: nothing taken from Satisfactory or any other commercial game (code, data, numbers,
  meshes, textures, names) goes into this repo. Do not run FModel for this project.
- `Content/` (binary .uasset/.umap) can't be merged. Edit it only if your spec names you as its
  Content owner. Prefer code and text data in `Data/` over Blueprints.
- The simulation lives in the `AASim` module: plain data, no Actors, no editor dependencies,
  testable from the command line. Game code in `AboveAmbient` reads from it; it never reaches into game code.
- This repo is PUBLIC. Never commit secrets (API keys, Steamworks keys, tokens). Never add Fab,
  Marketplace or other third-party assets unless their license allows public redistribution;
  `Content/` holds only assets made for this project.
- Sim runs on a fixed tick, separate from rendering. No per-object Tick for sim work.

## Machine etiquette
- Every script or run that can keep CPU or GPU cores busy has BOTH a count cap (ticks, iterations,
  files) and a time cap (a timeout that kills it). No open-ended loops. This is Shane's hard rule.
- Stop only processes you started, by PID. Never kill by name (`taskkill /IM`, `Stop-Process -Name`):
  Shane may have his own editor open for another project.
- Run headless where possible (`-unattended -nullrhi -nosplash`, or offscreen rendering for captures)
  so no window takes over Shane's screen. Only `editor.ps1` opens a visible editor, and only when asked.
- One spec = one squashed commit on `main` (Shane merges), so history reads one change per spec.
- Machine: RTX 4090, Ryzen 7 9800X3D (8 cores / 16 threads), 128 GB RAM. CPU is the build bottleneck.
- Default 2 agents at once, 3 at most. Build parallelism is capped at 6 (BuildConfiguration.xml,
  MaxParallelActions).
- Use your own editor MCP port (a=8001, b=8002, c=8003). Never send overlapping MCP calls.
- Use the harness in `Tools/harness/` to build, test and capture. A spec is done only when its
  acceptance tests pass through the harness.
