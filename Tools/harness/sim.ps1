# Runs the simulation benchmarks headless and writes the results to out/sim.json.
#   sim.ps1                                  all benchmark scenarios, 300 ticks each
#   sim.ps1 -Scenario large -CellSize 1 -Parallel 1 -Ticks 600
#   sim.ps1 -Scenario hall -HeatMap docs\reports\002\hall-slice.png -HeatMapTicks 3000
#   sim.ps1 -Scenario large -Parallel 1 -Cores 4   the same on 4 CPU cores only
#   sim.ps1 -Scenario stub -Ticks 10000      an empty world: measures the harness itself
#
# Scenarios (all content in them is placeholder):
#   hall    64 x 64 x 16 m hall, concrete floor, steel walls, 50 machines        (heat)
#   large   256 x 256 x 32 m, 1,000 machines in clusters, open sky               (heat)
#   building  48 x 48 x 16 m of ground at -15 C with a small walled building: brick
#           walls, insulated roof, a partition, an open door, four machines      (heat, walls on cell faces)
#   fluid   100 fluid networks of 200 pipe segments each
#   belt    10,000 belt segments carrying lots
#   all     every scenario above; heat scenarios at 1.0 m and 0.5 m cells, serial and parallel
#
# Caps, as AGENTS.md asks: -Ticks is the count cap of every run, -MaxSecondsPerRun stops a single
# run early, and -TimeoutSec kills the whole process. Log: Tools/harness/out/sim.log.
# Exit code 0 only if every run completed all its ticks and the JSON was written.
param(
    [ValidateRange(1, 10000000)][int]$Ticks = 300,
    [ValidateSet('all', 'hall', 'large', 'building', 'fluid', 'belt', 'stub')][string]$Scenario = 'all',
    [double]$Dt = 0.1,
    [double]$CellSize = 0,                       # heat: 1.0 or 0.5; 0 = both
    [ValidateSet(0, 1, 2)][int]$Parallel = 2,    # heat: 0 serial, 1 parallel, 2 both
    [ValidateSet(0, 1)][int]$Sleep = 1,          # heat: chunk sleeping off / on
    [ValidateRange(0, 256)][int]$Cores = 0,      # limit the engine to this many CPU cores (0 = no limit); for scaling measurements
    [ValidateRange(1, 3600)][int]$MaxSecondsPerRun = 120,
    [string]$HeatMap,                            # also write a PNG heat map of the hall to this path
    [ValidateRange(1, 100000)][int]$HeatMapTicks = 3000,
    [double]$HeatMapCell = 0.5,
    [string]$Out,
    [ValidateRange(30, 3600)][int]$TimeoutSec = 1800
)

. "$PSScriptRoot\_common.ps1"

if (-not $Out) { $Out = Join-Path $AAOutDir 'sim.json' }
$Out = [System.IO.Path]::GetFullPath($Out)
if (Test-Path $Out) { Remove-Item -Force $Out }

$inv = [System.Globalization.CultureInfo]::InvariantCulture
$editor = Get-AAEditorCmd
$log    = Join-Path $AAOutDir 'sim.log'

$arguments = '"' + $AAProjectFile + '" -run=AASimRun -Scenario=' + $Scenario + ' -Ticks=' + $Ticks +
    ' -Dt=' + $Dt.ToString('R', $inv) + ' -CellSize=' + $CellSize.ToString('R', $inv) +
    ' -Parallel=' + $Parallel + ' -Sleep=' + $Sleep + ' -MaxSeconds=' + $MaxSecondsPerRun +
    ' -Out="' + $Out + '" '

if ($Cores -gt 0) { $arguments += "-corelimit=$Cores " }

if ($HeatMap) {
    $HeatMap = [System.IO.Path]::GetFullPath($HeatMap)
    if (Test-Path $HeatMap) { Remove-Item -Force $HeatMap }
    $arguments += '-HeatMap="' + $HeatMap + '" -HeatMapTicks=' + $HeatMapTicks +
        ' -HeatMapCell=' + $HeatMapCell.ToString('R', $inv) + ' '
}

$arguments += $AAHeadlessArgs + ' -abslog="' + (Join-Path $AAOutDir 'sim-ue.log') + '"'

Write-Host "Running sim scenario '$Scenario': $Ticks ticks per run at Dt=$($Dt.ToString('R', $inv)) s (headless; caps: $MaxSecondsPerRun s per run, $TimeoutSec s in all)..."
$run = Invoke-AAProcess -FilePath $editor -Arguments $arguments -LogFile $log -TimeoutSec $TimeoutSec

if ($run.TimedOut)         { Stop-AAHarness "sim run timed out after $TimeoutSec s (log: $log)" }
if (-not (Test-Path $Out)) { Stop-AAHarness "sim.json was not written; exit code $($run.ExitCode) (log: $log)" }

$result = Get-Content -Raw -Encoding UTF8 $Out | ConvertFrom-Json
$runs = @($result.runs)

Write-Host ("{0,-13} {1,5} {2,-8} {3,6} {4,10} {5,10} {6,10} {7,7} {8,7} {9,9}" -f `
    'scenario', 'cell', 'threads', 'ticks', 'mean ms', 'p99 ms', 'max ms', 'awake', 'asleep', 'mem MB')
foreach ($r in $runs) {
    $names = $r.PSObject.Properties.Name
    $cell    = if ($names -contains 'cell_size_m') { '{0:N1}' -f $r.cell_size_m } else { '-' }
    $threads = if ($names -contains 'parallel') { if ($r.parallel) { 'parallel' } else { 'serial' } } else { '-' }
    $mean    = if ($names -contains 'mean_ms_per_tick') { '{0:N4}' -f $r.mean_ms_per_tick } else { '-' }
    $p99     = if ($names -contains 'p99_ms_per_tick') { '{0:N4}' -f $r.p99_ms_per_tick } else { '-' }
    $max     = if ($names -contains 'max_ms_per_tick') { '{0:N4}' -f $r.max_ms_per_tick } else { '-' }
    $awake   = if ($names -contains 'chunks_awake_end') { $r.chunks_awake_end } else { '-' }
    $asleep  = if ($names -contains 'chunks_asleep_end') { $r.chunks_asleep_end } else { '-' }
    $mem     = if ($names -contains 'sim_memory_mb') { '{0:N1}' -f $r.sim_memory_mb } else { '-' }
    $flag    = if ($r.completed) { '' } else { '  <- stopped early' }
    Write-Host ("{0,-13} {1,5} {2,-8} {3,6} {4,10} {5,10} {6,10} {7,7} {8,7} {9,9}{10}" -f `
        $r.scenario, $cell, $threads, $r.ticks, $mean, $p99, $max, $awake, $asleep, $mem, $flag)
}
Write-Host "Wrote $Out ($($runs.Count) runs, process $($run.Seconds) s)"
if ($Cores -gt 0) { $arguments += "-corelimit=$Cores " }

if ($HeatMap) {
    if (-not (Test-Path $HeatMap)) { Stop-AAHarness "heat map was not written: $HeatMap (log: $log)" }
    Write-Host "Wrote $HeatMap"
}

if ($runs.Count -lt 1)      { Stop-AAHarness "no runs in $Out (log: $log)" }
if (-not $result.completed) { Stop-AAHarness "at least one run stopped early or failed (log: $log)" }
if ($run.ExitCode -ne 0)    { Stop-AAHarness "commandlet exited with $($run.ExitCode) (log: $log)" }

Write-Host "SIM OK"
exit 0
