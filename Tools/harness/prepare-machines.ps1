# Makes the machines' meshes in Content/Machines ready to be cooked: with the triangles that the crosshair goes by.
#   prepare-machines.ps1
# The editor and the tests don't need it: they make the triangles when they load a mesh. A packaged game can't, so
# package.ps1 calls this before it cooks. The import (Art/machines/unreal) turns them off, so it is needed again
# after every import; a mesh that has them is left alone, and then it takes only the start of the editor.
# It changes only built files that are not in the repository.
# Logs: Tools/harness/out/prepare-machines.log and out/prepare-machines-ue.log. Time cap: -TimeoutSec.
# Exit code 0 only if every mesh of every machine of the game has its triangles.
param(
    [ValidateRange(30, 3600)][int]$TimeoutSec = 900
)

. "$PSScriptRoot\_common.ps1"

if (-not (Test-Path (Join-Path $AARepoRoot 'Content\Machines\Json'))) { Stop-AAHarness 'there is no Content/Machines: Art/machines/build.ps1 -Unreal makes it' }

$log       = Join-Path $AAOutDir 'prepare-machines.log'
$ueLog     = Join-Path $AAOutDir 'prepare-machines-ue.log'
$arguments = '"' + $AAProjectFile + '" -run=AAPrepareMachines ' + $AAHeadlessArgs + ' -abslog="' + $ueLog + '"'
$run = Invoke-AAProcess -FilePath (Get-AAEditorCmd) -Arguments $arguments -LogFile $log -TimeoutSec $TimeoutSec
if ($run.TimedOut) { Stop-AAHarness "timed out after $TimeoutSec s (log: $log)" }

$said = @(Select-String -Path $ueLog -Pattern 'AAPrepare: (.*)' -ErrorAction SilentlyContinue | ForEach-Object { $_.Matches[0].Groups[1].Value })
$said | Select-Object -Last 20 | ForEach-Object { Write-Host "  $_" }
if ($run.ExitCode -ne 0) { Stop-AAHarness "the meshes are not ready; the editor exited with $($run.ExitCode) (log: $ueLog)" }
if ($said.Count -eq 0)   { Stop-AAHarness "the editor said nothing about the meshes (log: $ueLog)" }
Write-Host "MACHINES READY: $($said[-1]) ($([math]::Round($run.Seconds, 1)) s)"
exit 0
