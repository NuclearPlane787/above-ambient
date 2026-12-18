# One-off: creates Content/Maps/Sandbox.umap from make_sandbox_map.py (headless).
# Only the Content owner of a spec runs this. It refuses to replace an existing map.
#   make-sandbox-map.ps1
# Log: Tools/harness/out/make-sandbox-map.log.
param(
    [ValidateRange(30, 3600)][int]$TimeoutSec = 600
)

. "$PSScriptRoot\_common.ps1"

$map = Join-Path $AARepoRoot 'Content\Maps\Sandbox.umap'
if (Test-Path $map) { Stop-AAHarness "$map already exists" }

$editor = Get-AAEditorCmd
$log    = Join-Path $AAOutDir 'make-sandbox-map.log'
$script = Join-Path $AAHarnessDir 'make_sandbox_map.py'

$arguments = '"' + $AAProjectFile + '" -run=pythonscript -script="' + $script + '" ' + $AAHeadlessArgs +
    ' -abslog="' + (Join-Path $AAOutDir 'make-sandbox-map-ue.log') + '"'

$run = Invoke-AAProcess -FilePath $editor -Arguments $arguments -LogFile $log -TimeoutSec $TimeoutSec

if ($run.TimedOut)          { Stop-AAHarness "timed out after $TimeoutSec s (log: $log)" }
if (-not (Test-Path $map))  { Stop-AAHarness "map was not written; exit code $($run.ExitCode) (log: $log)" }
if ($run.ExitCode -ne 0)    { Stop-AAHarness "editor exited with $($run.ExitCode) (log: $log)" }

Write-Host "Wrote $map ($((Get-Item $map).Length) bytes) in $($run.Seconds) s"
exit 0
