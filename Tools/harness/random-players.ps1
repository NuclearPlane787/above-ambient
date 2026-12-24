# Forty players who do whatever comes into their heads (spec 004, B9), headless: they place, take down, open,
# set recipes, press keys in windows, hold fast time, save and load, 500 things each, the same for the same
# number. After every one the world is looked over: no error in the log, every piece as the sim has it, no goods
# from nothing or lost (to a milligram), rooms and temperatures, a loaded copy of a save that goes on the same.
#   random-players.ps1                          players 1 to 40, 500 things each, in one process
#   random-players.ps1 -Jobs 4                  the same split over four processes
#   random-players.ps1 -First 17 -Players 1     player 17 again, exactly as before
#   random-players.ps1 -Players 4 -Actions 100  a short look
#   random-players.ps1 -First 17 -Players 1 -Careful   compares the loaded copy after every single thing, not after
#                                               twenty: to find out where the two part
#   random-players.ps1 -Days 10                 no players, but the base of the second evening, left alone for ten days
#                                               with what the sledge brings: one line for each day (test AboveAmbient.TenDays)
# Prints one line for each player, and for one that finds a fault what it was and the last twenty things he did.
# The players themselves are Source/AboveAmbient/Private/Tests/AARandomPlayer.cpp; the normal suite plays four
# of them for a short while, and lives through the ten days. Logs: Tools/harness/out/random-N.log and random-ue-N.log
# for part N.
# Exit code 0 only if every player did all he was asked to and found nothing. Count cap: -Players times -Actions;
# time caps: -PlayerSec for one player, -TimeoutSec for one process.
param(
    [ValidateRange(1, 100000)][int]$First = 1,
    [ValidateRange(1, 1000)][int]$Players = 40,
    [ValidateRange(1, 100000)][int]$Actions = 500,
    [ValidateRange(1, 6)][int]$Jobs = 1,
    [switch]$Careful,
    [ValidateRange(0, 1000)][int]$Days = 0,
    [ValidateRange(1, 3600)][int]$PlayerSec = 120,
    [ValidateRange(30, 7200)][int]$TimeoutSec = 1800
)

. "$PSScriptRoot\_common.ps1"

$editor = Get-AAEditorCmd
if ($Days -gt 0) { $Players = 1 }
$Jobs = [math]::Min($Jobs, $Players)
$parts = @()
$next = $First
for ($i = 1; $i -le $Jobs; $i++) {
    $count = [int][math]::Floor($Players / $Jobs) + $(if ($i -le $Players % $Jobs) { 1 } else { 0 })
    $parts += [pscustomobject]@{ Number = $i; First = $next; Count = $count; Proc = $null; Slot = -1; Watch = $null; Error = ''; Log = (Join-Path $AAOutDir "random-ue-$i.log") }
    $next += $count
}
if ($Days -gt 0) { Write-Host "A small base for $Days day(s) (headless, time cap $TimeoutSec s)..." }
else { Write-Host "$Players random player(s) from number $First on, $Actions things each, in $Jobs process(es) (headless, time cap $TimeoutSec s each)..." }
$total = [System.Diagnostics.Stopwatch]::StartNew()

# ---- Side by side, each in a slot of its own ----
while (@($parts | Where-Object { $_.Slot -ne -2 }).Count -gt 0) {   # -2: it is over
    foreach ($part in $parts) {
        if ($part.Slot -eq -2) { continue }
        if ($null -eq $part.Proc) {
            $slot = Enter-AAEditorSlot
            if ($slot -lt 0) {
                if ($total.Elapsed.TotalSeconds -gt 1800 + $TimeoutSec) {
                    foreach ($other in $parts) { if ($other.Proc -and -not $other.Proc.HasExited) { Stop-AAProcessTree -RootId $other.Proc.Id } }
                    Stop-AAHarness 'no free slot for an Unreal run'
                }
                continue
            }
            $part.Slot = $slot
            Remove-AAOldLog $part.Log
            $test = if ($Days -gt 0) { 'AboveAmbient.TenDays.ASmallBaseWorksOn' } else { 'AboveAmbient.Random.Players' }
            $arguments = '"' + $AAProjectFile + '" ' + $AAHeadlessArgs + ' -NoAssetRegistryCacheWrite' +
                ' -ExecCmds="Automation Now; RunTests ^' + $test + '$; Quit"' +
                $(if ($Days -gt 0) { " -AADays=$Days" }
                  else { " -AARandomFirst=$($part.First) -AARandomPlayers=$($part.Count) -AARandomActions=$Actions -AARandomSeconds=$PlayerSec" }) +
                $(if ($Careful) { ' -AARandomCareful' } else { '' }) +
                ' -abslog="' + $part.Log + '"'
            $part.Proc = Start-AAProcess -FilePath $editor -Arguments $arguments -LogFile (Join-Path $AAOutDir "random-$($part.Number).log")
            $part.Watch = [System.Diagnostics.Stopwatch]::StartNew()
            continue
        }
        $ended = $part.Proc.HasExited
        if (-not $ended -and $part.Watch.Elapsed.TotalSeconds -ge $TimeoutSec) {
            Stop-AAProcessTree -RootId $part.Proc.Id
            $null = $part.Proc.WaitForExit(10000)
            $part.Error = "timed out after $TimeoutSec s"
            $ended = $true
        }
        if ($ended) {
            Exit-AAEditorSlot $part.Slot
            $part.Slot = -2
        }
    }
    Start-Sleep -Milliseconds 250
}

# ---- What the ten days say ----
if ($Days -gt 0) {
    $part = $parts[0]
    $all = @()
    if (Test-Path $part.Log) { $all = @(Get-Content -Encoding UTF8 $part.Log) }
    $all | Where-Object { $_ -match '\]LogAboveAmbient: Display: AATenDays: ' } | ForEach-Object { Write-Host ($_ -replace '^.*?AATenDays: ', '') }
    if ($part.Error) { Stop-AAHarness "$($part.Error) (log: $($part.Log))" }
    if (@($all | Where-Object { $_ -match 'Test Completed\. Result=\{Success\}' }).Count -eq 0) {
        $all | Where-Object { $_ -match 'Error: ' } | Select-Object -First 20 | ForEach-Object { Write-Host "    $_" }
        Stop-AAHarness "something was wrong in the $Days day(s) (log: $($part.Log))"
    }
    Write-Host "TEN DAYS OK in $([math]::Round($total.Elapsed.TotalSeconds, 1)) s"
    exit 0
}

# ---- What the players say. The log has each line twice: once from the game, once from the engine's test report ----
$faults = 0
$ended = 0
foreach ($part in $parts) {
    $lines = @()
    if (Test-Path $part.Log) { $lines = @(Get-Content -Encoding UTF8 $part.Log | Where-Object { $_ -match '\]LogAboveAmbient: Display: AARandom: ' } | ForEach-Object { $_ -replace '^.*?AARandom: ', '' }) }
    foreach ($line in $lines) { Write-Host $line }
    $ended += @($lines | Where-Object { $_ -match '^player \d+ \(' }).Count
    $faults += @($lines | Where-Object { $_ -match '^FAULT' }).Count
    if ($part.Error) { Write-Host "FAIL: part $($part.Number) $($part.Error) (log: $($part.Log))" }
    elseif (@($lines | Where-Object { $_ -match '^player \d+ \(' }).Count -lt $part.Count) {
        Write-Host "FAIL: part $($part.Number) did not come to its end; the editor exited with $($part.Proc.ExitCode) (log: $($part.Log))"
        Select-String -Path $part.Log -Pattern 'Fatal error|Assertion failed|Unhandled Exception|\[Callstack\]|appError' -ErrorAction SilentlyContinue | Select-Object -First 14 | ForEach-Object { Write-Host "    $($_.Line)" }
    }
}
Write-Host "$ended of $Players player(s) in $([math]::Round($total.Elapsed.TotalSeconds, 1)) s, $faults with a fault"
if ($faults -gt 0) { Stop-AAHarness "$faults player(s) found a fault" }
if ($ended -lt $Players) { Stop-AAHarness "$($Players - $ended) player(s) did not get to play" }
Write-Host 'RANDOM PLAYERS OK'
exit 0
