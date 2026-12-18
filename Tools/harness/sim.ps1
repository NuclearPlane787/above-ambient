# Steps the simulation (FAASimWorld) N times headless and writes timing to out/sim.json:
# ticks, total ms, mean and p99 ms per tick.
#   sim.ps1 -Ticks 10000
#   sim.ps1 -Ticks 10000 -Dt 0.05 -Out C:\temp\sim.json
# Caps: -Ticks (1..10,000,000) and -TimeoutSec. Log: Tools/harness/out/sim.log.
# Exit code 0 only if all ticks ran and the JSON was written.
param(
    [Parameter(Mandatory = $true)][ValidateRange(1, 10000000)][int]$Ticks,
    [double]$Dt = 0.1,
    [string]$Out,
    [ValidateRange(30, 3600)][int]$TimeoutSec = 600
)

. "$PSScriptRoot\_common.ps1"

if (-not $Out) { $Out = Join-Path $AAOutDir 'sim.json' }
$Out = [System.IO.Path]::GetFullPath($Out)
if (Test-Path $Out) { Remove-Item -Force $Out }

$editor = Get-AAEditorCmd
$log    = Join-Path $AAOutDir 'sim.log'
$dtText = $Dt.ToString('R', [System.Globalization.CultureInfo]::InvariantCulture)

# The commandlet stops itself a little before the script would kill it.
$simSeconds = [math]::Max(1, $TimeoutSec - 20)

$arguments = '"' + $AAProjectFile + '" -run=AASimRun -Ticks=' + $Ticks + ' -Dt=' + $dtText +
    ' -MaxSeconds=' + $simSeconds + ' -Out="' + $Out + '" ' + $AAHeadlessArgs +
    ' -abslog="' + (Join-Path $AAOutDir 'sim-ue.log') + '"'

Write-Host "Running $Ticks sim ticks at Dt=$dtText s (headless, time cap $TimeoutSec s)..."
$run = Invoke-AAProcess -FilePath $editor -Arguments $arguments -LogFile $log -TimeoutSec $TimeoutSec

if ($run.TimedOut)        { Stop-AAHarness "sim run timed out after $TimeoutSec s (log: $log)" }
if (-not (Test-Path $Out)) { Stop-AAHarness "sim.json was not written; exit code $($run.ExitCode) (log: $log)" }

$result = Get-Content -Raw -Encoding UTF8 $Out | ConvertFrom-Json
Write-Host ("Sim: {0} ticks, total {1:N3} ms, mean {2:N6} ms/tick, p99 {3:N6} ms/tick (process {4} s)" -f `
    $result.ticks, $result.total_ms, $result.mean_ms_per_tick, $result.p99_ms_per_tick, $run.Seconds)
Write-Host "Wrote $Out"

if (-not $result.completed)       { Stop-AAHarness "sim stopped early: $($result.ticks) of $Ticks ticks (log: $log)" }
if ([int64]$result.ticks -ne $Ticks) { Stop-AAHarness "sim ran $($result.ticks) ticks, expected $Ticks" }
if ($run.ExitCode -ne 0)          { Stop-AAHarness "commandlet exited with $($run.ExitCode) (log: $log)" }

Write-Host "SIM OK"
exit 0
