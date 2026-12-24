# Runs the simulation benchmarks headless and writes the results to out/sim.json.
#   sim.ps1                                  all benchmark scenarios, 300 ticks each
#   sim.ps1 -Scenario large -CellSize 1 -Parallel 1 -Ticks 600
#   sim.ps1 -Scenario hall -HeatMap docs\reports\002\hall-slice.png -HeatMapTicks 3000
#   sim.ps1 -Scenario large -Parallel 1 -Cores 4   the same on 4 CPU cores only
#   sim.ps1 -Scenario stub -Ticks 10000      an empty world: measures the harness itself
#   sim.ps1 -Scenario workshops              the game's evening against the clock: OK or FAILED (about a minute)
#
# Scenarios (all content in them is placeholder):
#   hall    64 x 64 x 16 m hall, concrete floor, steel walls, 50 machines        (heat)
#   large   256 x 256 x 32 m, 1,000 machines in clusters, open sky               (heat)
#   building  48 x 48 x 16 m of ground at -15 C with a small walled building: brick
#           walls, insulated roof, a partition, an open door, four machines      (heat, walls on cell faces)
#   fluid   100 fluid networks of 200 pipe segments each
#   belt    10,000 belt segments carrying lots
#   all     every scenario above; heat scenarios at 1.0 m and 0.5 m cells, serial and parallel
#   workshops  not part of "all", because it has limits to keep (spec 004, A8). 12 timber huts of 8 x 12 m, each
#           with bloomery, crusher, press, assembler, kiln, a store and a door; every 5 s a door opens or
#           shuts; the clock runs from 16:30 to 07:30 (15,000 ticks unless -Ticks says otherwise). Then
#           one piece after another is changed: wall, roof, foundation, door, machine. The evening is run
#           -Repeats times and once on one thread. "workshops-platform" is the same with all the huts on one
#           foundation, "workshops-many" is 48 huts, enough for the step to use several threads.
#           Every number comes on a line of its own, workshops.<name>=<value>, times in ms:
#             step_*      a step. step_mean_ms: the mean of the best run; step_mean_ms_median_run: of the
#                         middle run. heat, rooms, machines: its parts. p50, p99, worst: over the ticks, each
#                         at the least it took in any run, so that what the PC did meanwhile does not count.
#             change_*    from building or removing one piece to rooms that are up to date again, each
#                         change at the least it took in any run.
#             same_result whether all runs of the same huts gave the same bits, on one thread and on many.
#           OK if step_mean_ms is within -MaxStepMs, change_worst_ms within -MaxChangeMs, and same_result.
#           The other huts are for information: they have no limit.
#
# Caps, as AGENTS.md asks: -Ticks is the count cap of every run, -MaxSecondsPerRun stops a single
# run early, and -TimeoutSec kills the whole process. Log: Tools/harness/out/sim.log.
# Exit code 0 only if every run completed all its ticks, the JSON was written, and workshops, if it ran, is OK.
param(
    [ValidateRange(1, 10000000)][int]$Ticks = 300,   # workshops: 15000
    [ValidateSet('all', 'hall', 'large', 'building', 'fluid', 'belt', 'stub', 'workshops')][string]$Scenario = 'all',
    [double]$Dt = 0.1,
    [double]$CellSize = 0,                       # heat: 1.0 or 0.5; 0 = both
    [ValidateSet(0, 1, 2)][int]$Parallel = 2,    # heat: 0 serial, 1 parallel, 2 both
    [ValidateSet(0, 1)][int]$Sleep = 1,          # heat: chunk sleeping off / on
    [ValidateRange(0, 256)][int]$Cores = 0,      # limit the engine to this many CPU cores (0 = no limit); for scaling measurements
    [ValidateRange(1, 3600)][int]$MaxSecondsPerRun = 120,
    [ValidateRange(1, 400)][int]$Huts = 12,           # workshops: how many
    [ValidateRange(1, 100)][int]$Repeats = 5,         # workshops: runs of the evening
    [ValidateRange(12, 100000)][int]$Changes = 600,   # workshops: pieces changed after each evening
    [double]$MaxStepMs = 1.0,                         # workshops: the most a step may take on average
    [double]$MaxChangeMs = 2.0,                       # workshops: the most the rooms may take after one change
    [string]$HeatMap,                            # also write a PNG heat map of the hall to this path
    [ValidateRange(1, 100000)][int]$HeatMapTicks = 3000,
    [double]$HeatMapCell = 0.5,
    [string]$Out,
    [ValidateRange(30, 3600)][int]$TimeoutSec = 1800
)

. "$PSScriptRoot\_common.ps1"

if ($Scenario -eq 'workshops' -and -not $PSBoundParameters.ContainsKey('Ticks')) { $Ticks = 15000 }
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
if ($Scenario -eq 'workshops') { $arguments += "-Huts=$Huts -Repeats=$Repeats -Changes=$Changes " }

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

Write-Host ("{0,-18} {1,5} {2,-8} {3,6} {4,10} {5,10} {6,10} {7,7} {8,7} {9,9}" -f `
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
    Write-Host ("{0,-18} {1,5} {2,-8} {3,6} {4,10} {5,10} {6,10} {7,7} {8,7} {9,9}{10}" -f `
        $r.scenario, $cell, $threads, $r.ticks, $mean, $p99, $max, $awake, $asleep, $mem, $flag)
}
Write-Host "Wrote $Out ($($runs.Count) runs, process $($run.Seconds) s)"

$missed = @()
if ($result.completed -and $result.PSObject.Properties.Name -contains 'workshops') {
    $w = $result.workshops
    foreach ($p in $w.PSObject.Properties) {
        $value = if ($p.Value -is [double] -or $p.Value -is [decimal]) { ([double]$p.Value).ToString('0.####', $inv) }
                 elseif ($p.Value -is [bool]) { "$($p.Value)".ToLowerInvariant() } else { "$($p.Value)" }
        Write-Host "workshops.$($p.Name)=$value"
    }
    $checks = @(
        @{ Ok = $w.step_mean_ms -gt 0 -and $w.step_mean_ms -le $MaxStepMs
           Text = [string]::Format($inv, 'a step takes {0:0.000} ms on average (limit {1:0.###} ms)', $w.step_mean_ms, $MaxStepMs) },
        @{ Ok = $w.change_worst_ms -le $MaxChangeMs
           Text = [string]::Format($inv, 'after one change the rooms take at most {0:0.000} ms ({1}; limit {2:0.###} ms)', $w.change_worst_ms, $w.change_worst_kind, $MaxChangeMs) },
        @{ Ok = [bool]$w.same_result
           Text = 'the same huts give the same bits in every run, on one thread and on many' })
    foreach ($c in $checks) {
        Write-Host ('{0,-7} {1}' -f $(if ($c.Ok) { 'OK' } else { 'FAILED' }), $c.Text)
        if (-not $c.Ok) { $missed += $c.Text }
    }
}

if ($HeatMap) {
    if (-not (Test-Path $HeatMap)) { Stop-AAHarness "heat map was not written: $HeatMap (log: $log)" }
    Write-Host "Wrote $HeatMap"
}

if ($runs.Count -lt 1)      { Stop-AAHarness "no runs in $Out (log: $log)" }
if (-not $result.completed) { Stop-AAHarness "at least one run stopped early or failed (log: $log)" }
if ($run.ExitCode -ne 0)    { Stop-AAHarness "commandlet exited with $($run.ExitCode) (log: $log)" }
if ($missed.Count -gt 0)    { Stop-AAHarness "workshops FAILED: $($missed.Count) of 3 checks (see above)" }

Write-Host "SIM OK"
exit 0
