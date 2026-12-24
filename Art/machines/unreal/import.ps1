# Brings the exported machines into Unreal, makes their material and builds the map. Headless; can run again at any time.
#   import.ps1                            every machine in export/, style C, the map with rows
#   import.ps1 -Names bloomery,belts      only these (the map then shows only these); belts is a set: all its pieces
#   import.ps1 -Layout field              200 machines in view, for the frame time; -Frost 1: all of them frozen
#   import.ps1 -Layout single             each machine by itself (-Names, at most 11), at frost 0, 0.35, 0.65 and 1, or only at -Frost
#   import.ps1 -Layout line               one working line, port to port; fails if two ports do not meet
#   import.ps1 -Steps map                 only the map (steps: palette, material, import, map)
# Writes Content/Machines (not committed; Json/<name>.json in it are the descriptions the game reads), unreal/out/unreal.json (sizes, triangles, problems) and unreal/out/places.json.
# Exit code 0 only if nothing was wrong. Time cap: -TimeoutSec.
param(
    [string[]]$Names,
    [ValidateSet('A', 'B', 'C', 'D')][string]$Style = 'C',
    [ValidateSet('rows', 'field', 'line', 'single')][string]$Layout = 'rows',
    [string[]]$Steps = @('palette', 'material', 'import', 'map'),
    [ValidateRange(1, 2000)][int]$Count = 200,
    [ValidateRange(-1, 1)][double]$Frost = -1,
    [ValidateRange(60, 3600)][int]$TimeoutSec = 900
)
. "$PSScriptRoot\..\..\..\Tools\harness\_common.ps1"
$out = Join-Path $PSScriptRoot 'out'; if (-not (Test-Path $out)) { New-Item -ItemType Directory -Path $out | Out-Null }
$export = Join-Path $PSScriptRoot '..\export'
$Names = @($Names | Where-Object { $_ } | ForEach-Object { $_ -split ',' } | ForEach-Object { $set = Join-Path $export "sets\$_.json"; if (Test-Path $set) { (Get-Content -Raw $set | ConvertFrom-Json).pieces } else { $_ } }); $Steps = @($Steps | ForEach-Object { $_ -split ',' })
if (-not $Names) { $Names = @(Get-ChildItem $export -Filter *.json -ErrorAction SilentlyContinue | Sort-Object Name | ForEach-Object { $_.BaseName }) }
if (-not $Names) { Stop-AAHarness "nothing in $export; build the machines first (build.ps1)" }
$json = Join-Path $out 'unreal.json'; if (Test-Path $json) { Remove-Item -Force $json }
$map = Join-Path $AARepoRoot 'Content\Machines\Machines.umap'; if (($Steps -contains 'map') -and (Test-Path $map)) { Remove-Item -Force $map }      # Unreal makes no new map over an old one
$env:AA_MACHINES = @{ names = $Names; style = $Style; layout = $Layout; steps = $Steps; count = $Count; frost = $(if ($Frost -ge 0) { $Frost } else { $null }); out = $out } | ConvertTo-Json -Compress
# Building a material needs a renderer, which a commandlet only has with -AllowCommandletRendering. It still opens no window.
$arguments = '"' + $AAProjectFile + '" -run=pythonscript -script="' + (Join-Path $PSScriptRoot 'in_unreal.py') + '" -EnablePlugins=GeometryScripting,SequencerScripting' +
    ' -unattended -nosplash -nopause -nosound -AllowCommandletRendering -abslog="' + (Join-Path $out 'import-ue.log') + '"'
$run = Invoke-AAProcess -FilePath (Get-AAEditorCmd) -Arguments $arguments -LogFile (Join-Path $out 'import.log') -TimeoutSec $TimeoutSec
Select-String -Path (Join-Path $out 'import-ue.log') -Pattern 'machines: (.*)$' -ErrorAction SilentlyContinue | ForEach-Object { Write-Host $_.Matches[0].Groups[1].Value }
if ($run.TimedOut) { Stop-AAHarness "stopped after $TimeoutSec s (log: $out\import-ue.log)" }
if (-not (Test-Path $json)) { Stop-AAHarness "no result; exit code $($run.ExitCode) (log: $out\import-ue.log)" }
$problems = @((Get-Content -Raw $json | ConvertFrom-Json).problems)
if ($problems.Count) { $problems | ForEach-Object { Write-Host "  - $_" }; Stop-AAHarness "$($problems.Count) problems" }
Write-Host "IMPORT OK in $($run.Seconds) s: $($Names -join ', ')"
exit 0
