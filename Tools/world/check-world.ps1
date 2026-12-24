# Checks Content/Maps/World.umap (build-world.ps1 makes it) against the exported map, inside the game, without a window or graphics.
#   check-world.ps1              the ground at all sites and deposits, all formations, The Anvil, and the two walks of spec 004:
#                                from the field station to the West valley flat and to the Steelworks flat, walkable ground 35 degrees
#   check-world.ps1 -AllTrails   walks every trail of the map too, there and back
#   check-world.ps1 -Walk '-2740,2280 -1180,1850'   walks only this line of places on the map (x east, y north, metres) and says where it stops
#   check-world.ps1 -Data DIR    compares with another export
# The game's time runs in steps of 1/60 s, as fast as the PC can. Cap: -TimeoutSec. Results: Tools/world/out/checks.json.
# Exit code 0 only if every check passed.
param(
    [switch]$AllTrails,
    [string]$Walk = '',
    [string]$Data = '',
    [ValidateRange(60, 3600)][int]$TimeoutSec = 900
)
$harness = if ($env:AA_WORLD_HARNESS) { $env:AA_WORLD_HARNESS } else { Join-Path $PSScriptRoot '..\harness' }
. (Join-Path $harness '_common.ps1')

$out = Join-Path $PSScriptRoot 'out'
if (-not (Test-Path $out)) { New-Item -ItemType Directory -Path $out | Out-Null }
$export = if ($Data) { [System.IO.Path]::GetFullPath($Data) } else { Join-Path $AARepoRoot 'Saved\world\above-ambient-mockup\world\export' }
if (-not (Test-Path (Join-Path $export 'world.json'))) { Stop-AAHarness "no world.json in $export (build-world.ps1 gets the data)" }
if (-not (Test-Path (Join-Path $AARepoRoot 'Content\Maps\World.umap'))) { Stop-AAHarness 'there is no Content\Maps\World.umap: run build-world.ps1 first' }

$result = Join-Path $out 'checks.json'
if (Test-Path $result) { Remove-Item -Force $result }
$job = @{ export = $export.Replace('\', '/'); out = $out.Replace('\', '/'); trails = $(if ($AllTrails) { 'all' } else { 'asked' }) }
if ($Walk) {
    if ($Walk -notmatch '^-?[0-9.]+,-?[0-9.]+( -?[0-9.]+,-?[0-9.]+)+$') { Stop-AAHarness "-Walk is a list of at least two places, 'x,y x,y'" }
    $job.walk = @($Walk.Split(' ') | ForEach-Object { , @($_.Split(',') | ForEach-Object { [double]::Parse($_, [System.Globalization.CultureInfo]::InvariantCulture) }) })
}
$env:AA_WORLD = $job | ConvertTo-Json -Compress -Depth 5
$arguments = '"' + $AAProjectFile + '" /Game/Maps/World -game -nullrhi -ExecutePythonScript="' + (Join-Path $PSScriptRoot 'checks.py').Replace('\', '/') + '"' +
    ' -unattended -nosplash -nopause -nosound -UseFixedTimeStep -FPS=60 -abslog="' + (Join-Path $out 'checks-ue.log') + '"'
Write-Host "Checking the map (time cap $TimeoutSec s) ..."
$run = Invoke-AAProcess -FilePath (Get-AAEditorCmd) -Arguments $arguments -LogFile (Join-Path $out 'checks.log') -TimeoutSec $TimeoutSec
Select-String -Path (Join-Path $out 'checks-ue.log') -Pattern 'LogPython: (Warning: )?world: (.*)$' -ErrorAction SilentlyContinue |
    ForEach-Object { Write-Host "  $($_.Matches[0].Groups[2].Value)" }
if ($run.TimedOut)            { Stop-AAHarness "stopped: over the time cap of $TimeoutSec s (log: $out\checks-ue.log)" }
if (-not (Test-Path $result)) { Stop-AAHarness "no result; exit code $($run.ExitCode) (log: $out\checks-ue.log)" }
$report = Get-Content -Raw $result | ConvertFrom-Json
if (@($report.problems).Count) { @($report.problems) | ForEach-Object { Write-Host "  - $_" }; Stop-AAHarness 'the checks broke off' }
$failed = @($report.checks | Where-Object { -not $_.passed })
Write-Host "$(@($report.checks).Count - $failed.Count) of $(@($report.checks).Count) checks passed in $([int]$run.Seconds) s"
if ($failed.Count) { Stop-AAHarness ("failed: " + (($failed | ForEach-Object { $_.name }) -join '; ')) }
Write-Host 'CHECKS OK'
exit 0
