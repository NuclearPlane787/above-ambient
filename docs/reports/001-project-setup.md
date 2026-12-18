# 001 — Project setup and agent harness: report

Agent a, branch `spec/001-project-setup`, 2026-12-19.

## What was done
Everything in the spec. All five acceptance checks pass through the harness, and the first four
also pass from a fresh clone of the branch (after `git lfs pull`).

- `AboveAmbient.uproject` written by hand (`EngineAssociation` 5.9), no starter content.
  Modules: `AboveAmbient` (game) and `AASim` (depends on `Core` only, no UObjects).
- `AASim` holds the stub `FAASimWorld`: `Step(float Dt)`, `Reset()`, a tick counter and
  accumulated sim time. A step with `Dt <= 0`, NaN or infinity changes nothing.
- Five AASim automation tests (`Source/AASim/Private/Tests`).
- MCP plugin enabled for the editor target. No port is stored anywhere in the repo.
- `Content/Maps/Sandbox.umap`, set as editor startup map and game default map.
- `BuildConfiguration.xml` with `MaxParallelActions` 6.
- Harness in `Tools/harness/`: `build`, `test`, `sim`, `capture`, `editor`, plus `mcp-check` and
  `make-sandbox-map` (see `Tools/harness/README.md`).

Not done, because the spec does not ask for it: the non-editor `AboveAmbient` game target was not
built, and the visible (non-headless) editor was not launched, since nobody asked for a window.

## Facts the spec asked for
| | |
|---|---|
| Engine path | `%USERPROFILE%\Epic Games\UE_5.9` (not the default path under Program Files). Version 5.9.0, changelist 61469031. Registered under `HKCU\SOFTWARE\Epic Games\Unreal Engine\Builds` as `5.9`. |
| MCP plugin name | `ModelContextProtocol` (`Engine/Plugins/Experimental/ModelContextProtocol`, shown as "Unreal MCP", experimental). |
| Compiler | MSVC 14.52.37032 from Visual Studio 2026 Community (`...\Microsoft Visual Studio\18\Community\VC\Tools\MSVC\14.52.37025`). |
| Windows SDK | 10.0.26100.0 |
| Build parallelism | `%APPDATA%\Unreal Engine\UnrealBuildTool\BuildConfiguration.xml`, `<BuildConfiguration><MaxParallelActions>6</MaxParallelActions></BuildConfiguration>`. UnrealBuildTool confirms: "Executing up to 6 actions". |

## Harness results
| Check | Result |
|---|---|
| `build.ps1` | exit 0. Clean build 31 s (33.9 s from a fresh clone). One changed `.cpp`: 2.9 s. Nothing changed: 1.4 s. |
| `test.ps1 -Filter AASim` | 5 run, 5 passed, 0 failed, 14 s. |
| `sim.ps1 -Ticks 10000` | wrote `out/sim.json`: 10000 ticks, total 0.176 ms, mean 0.0000176 ms/tick, p99 0.0001 ms/tick. The process takes about 8 s, nearly all of it editor startup. |
| `capture.ps1 -Map Sandbox` | wrote a 1280x720 PNG in 10 s (24 s the first time). Copy at 640x360: `docs/reports/001/sandbox.png` (131 KB). |
| `editor.ps1 -Port 8001 -Headless` then `mcp-check.ps1 -Port 8001` | MCP up after 9 s; `initialize` and `tools/list` succeed at `http://127.0.0.1:8001/mcp`. Server `unreal-mcp 5.9.0-61469031`, protocol `2025-11-25`. |

`test.ps1` was also checked against a deliberately broken test: it printed the failure and exited 1.

The stub world does almost no work, so the sim timings are at the resolution of the timer.
They show the measurement works, not how fast a simulation is.

![Sandbox map](001/sandbox.png)

### MCP tools
With the engine's default "tool search" mode, `tools/list` returns **4** tools:
`call_tool`, `describe_tools`, `describe_toolsets`, `list_toolsets`.
The real tools sit behind them in **128** toolsets. First 20, alphabetically:

AgentPluginToolset.AgentPluginToolset, AIAssistantEditor.AIAssistantToolset,
AIModuleToolset.BehaviorTreeToolset, AIModuleToolset.EnvironmentQueryToolset,
animation_toolset.toolsets.controlrig.ControlRigTools, AnimationAssistantToolset.SequencerDirectorToolset,
AnimBlueprintToolset.AnimBlueprintDslToolset, AutomationTestToolset.AutomationTestToolset,
BlueprintToolsets.BlueprintDslToolset, BlueprintToolsets.BlueprintToolset,
ChaosClothAssetToolset.ChaosClothAssetToolset, CheatsToolset.CheatsToolset,
CommonUIToolset.CommonUIToolset, ConfigSettingsToolset.ConfigSettingsToolset,
ControlRigEditor.ControlRigSequencerEditorLibrary, conversation_toolset.toolsets.conversation.ConversationTools,
CustomizableObjectEditor.CustomizableObjectScriptingSubsystem, DataflowAgent.DataflowAgentToolset,
DataflowEditor.DataflowScriptingSubsystem, DataRegistryToolset.DataRegistryTools

With tool search off (`editor.ps1 -AllTools`), `tools/list` returns **1491** tools. First 20:

AIAssistantEditor.AIAssistantToolset.GetDockedContext, AIAssistantEditor.AIAssistantToolset.GetProjectContext,
then 18 from AIModuleToolset.BehaviorTreeToolset: AddBlackboardKey, AddComposite, AddDecorator,
AddRootComposite, AddRootDecorator, AddService, AddTask, CreateBehaviorTree, CreateBlackboardData,
GetAllowedBlackboardKeys, GetBlackboard, GetBlackboardKeyNames, GetChildGraphNodes,
GetDecoratorGraphNodes, GetNodeInstance, GetRootGraphNode, GetServiceGraphNodes, GetSubtree

## Problems and workarounds
1. **UnrealBuildTool picks Visual Studio 2022 by default.** Its preferred list is MSVC 14.50, then
   14.44. VS 2026 on this PC has only 14.52, which is on neither list, so the first build used
   VS 2022's 14.44.35230. Setting `WindowsPlatform.Compiler = VisualStudio2026` alone changes
   nothing, because UnrealBuildTool also offers VS 2022 toolchains under that setting and ranks
   14.44 higher. Both `Target.cs` files therefore also set `WindowsPlatform.CompilerVersion = "Latest"`
   (the newest installed release toolchain that is not banned). Nothing is pinned globally.
   `build.ps1` prints the toolchain and warns if it is not from VS 2026.
2. **MSVC 14.52 is untested by Epic.** UnrealBuildTool warns "14.52.37032 is newer than latest
   preferred version 14.50.35717 ... has not been heavily tested". The engine also bans all of
   14.51 for an optimizer bug that corrupts memory, noted as "no fixed version yet"; whether 14.52
   has the fix is unknown. Everything here builds and passes with 14.52. See the first question.
3. **5.9.0: a commandlet with `IsEditor = false` crashes at startup** (`Assertion failed: GEditor`,
   `BlueprintEditorModule.cpp:215`, called from `StateTreeEditorModule`). `UAASimRunCommandlet`
   keeps the default `IsEditor = true`.
4. **`UnrealBuildTool.exe` cannot be run directly**: it needs .NET 10 and the PC has 8 and 9.
   The harness calls the engine's `Build.bat`, which uses the .NET bundled with the engine.
5. **The editor writes a random `SecurityToken` into `Config/DefaultEngine.ini`** (AndroidFileServer
   plugin) the first time it opens. It was removed before the commit and the plugin is disabled in
   the `.uproject`; a second editor run left `Config/` unchanged. The editor also created
   `Config/DefaultInput.ini` (engine defaults), which is committed so it stops showing up as new.
6. **5.9 generates `.slnx` and `.vsconfig`**, which `.gitignore` did not cover. Two lines appended.
7. **A log can stay locked for a few seconds after a run** (the crash-report monitor keeps the
   handle). The harness retries for up to 30 s before giving up.
8. Every build prints "Plugin 'Fab' does not list plugin 'ToolsetRegistry' as a dependency".
   It comes from the engine and is harmless.
9. Script execution is off in Windows PowerShell on this PC, and there is no PowerShell 7. The
   scripts are written for 5.1 and must be started with `-ExecutionPolicy Bypass` (see the README).

## Guesses made
- **The Sandbox map is not strictly empty.** It has a sun, a sky atmosphere, a sky light and a
  player start: built-in engine actors, no meshes, materials or other assets. A truly empty map
  renders black, which looks the same as a failed capture. It is built by
  `Tools/harness/make_sandbox_map.py`, so it can be reproduced from text.
- `sim.ps1` steps with `Dt = 0.1` by default (the 10 Hz tick in `docs/sim-model.md`); `-Dt` changes it.
- The sim-run commandlet and the capture helper live in the `AboveAmbient` module, because
  `AASim` may not use UObjects. The capture helper does nothing unless `-AACapture=` is passed.
- `test.ps1` without `-Filter` runs tests named `AASim...` or `AboveAmbient...`. Test names start
  with their module name.
- `editor.ps1 -Headless` was added so an agent can use MCP without a window. It renders
  offscreen and is stopped by a watchdog after `-MaxMinutes` (default 60).
- Tool search is left on (the engine default): 4 tools keep an agent's context small.
- The MCP plugin is limited to the editor target. It is marked `NoRedist` and has no place in a game build.

## Questions for the lead
1. Install MSVC 14.50 next to 14.52 in Visual Studio 2026? It is Epic's preferred toolchain
   (installer component `Microsoft.VisualStudio.Component.VC.14.50.18.0.x86.x64`). If so,
   `CompilerVersion` in the two `Target.cs` files should change from `"Latest"` to the 14.50 version.
2. `MaxParallelActions` 6 applies to every Unreal engine on this PC, including the UE 5.6 project,
   because the file is per user. Is that acceptable?
3. `UE-LocalDataCachePath` is not set, so the derived-data cache is not going to `C:\Dev\DDC`
   (`C:\Dev\README.md` says to set it). I did not change user environment variables.
4. `.umap` and `.uasset` files are marked `lockable`, so in a fresh clone the map is read-only
   until `git lfs lock`. Should Content owners lock, or should `lockable` be dropped?
5. Each worktree's `Intermediate/` is about 3 GB after one editor build (precompiled headers).

## Left on disk outside the repo
- `%APPDATA%\Unreal Engine\UnrealBuildTool\BuildConfiguration.xml` (asked for by the spec; it
  replaced the empty default file).
- The fresh clone used for the clean-clone check, about 3 GB, in this session's temp folder:
  `%TEMP%\claude\5baaec5fd394e5a0\c375d964-e5ed-4b37-bdc4-29e84df85764\scratchpad\cc`.
  Recursive deletes are blocked for agents in this repo, so it is still there. Safe to delete.
