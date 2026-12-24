# The four scripted evenings of spec 004 (B8), headless: a scripted player arrives at 16:30 in the real game on
# the Valley map, builds, sets his machines to work and leaves them alone until 07:30. All side by side.
#   1  everything outdoors                 3  a hut of 8 x 8 m with two bloomeries, shut
#   2  a hut of 8 x 12 m, one bloomery     4  the same, but he opens the door at 05:00
#   evenings.ps1                    all four
#   evenings.ps1 -Evening 3,4       only these
#   evenings.ps1 -CrateOnly         in 3 and 4 the second bloomery comes without ore and charcoal for its night
#   evenings.ps1 -PressBetween      in 3 and 4 the press stands between the bloomeries, not opposite
#   evenings.ps1 -Quiet             only what the spec says of each evening, and what came
#   evenings.ps1 -Pictures <folder> no tables, but five pictures of evenings 2 to 4 for a report: offscreen, 1280 x 720, at most 480 KB each
# Prints for each what was built when, a table by the hour (felt temperature and speed of each machine that has
# work, goods in the store), the board's text in the morning, and how long it took. Writes evening-N.json into
# Tools/harness/out/evenings/, with everything in it. The player himself is Source/AboveAmbient/Private/AAEvenings.cpp.
# Exit code 0 only if every evening ended as the spec says; 2 if all ran to the end but one came out otherwise;
# 1 if a run failed. Count cap: 4 runs; time cap: -TimeoutSec for each.
param(
    [ValidateRange(1, 4)][int[]]$Evening = @(1, 2, 3, 4),
    [switch]$CrateOnly,
    [switch]$PressBetween,
    [switch]$Quiet,
    [string]$Pictures = '',
    [ValidateRange(30, 3600)][int]$TimeoutSec = 600
)

. "$PSScriptRoot\_common.ps1"

if ($Pictures) {
    # Played up to the hour, then the sim stands still. View: x,y,z,pitch,yaw of the player, in metres and degrees.
    $shots = @(
        @{ Evening = 2; Name = 'evening-2-dusk';          Args = '-AAEveningUntil=17.35 -AAView=-14,2,0,2,32' }                       # from the station, before sunset
        @{ Evening = 2; Name = 'evening-2-night';         Args = '-AAEveningUntil=23.5 -AAView=3.4,7.2,0,-2,152' }                    # inside, at the burning bloomery
        @{ Evening = 3; Name = 'evening-3-press';         Args = '-AAEveningUntil=1.67 -AAVisor=1 -AAView=0.4,9.3,0,-5,-95' }         # the press at its slowest
        @{ Evening = 3; Name = 'evening-3-press-between'; Args = '-AAEveningPress=1 -AAEveningUntil=22.1 -AAVisor=1 -AAView=0.5,7.2,0,0,100' }   # the press has just stopped
        @{ Evening = 4; Name = 'evening-4-door';          Args = '-AAEveningUntil=5.1 -AAVisor=1 -AAView=2.8,8.2,0,-6,172' }          # ten seconds after the door was opened
    ) | Where-Object { $Evening -contains $_.Evening }
    if (-not (Test-Path $Pictures)) { New-Item -ItemType Directory -Path $Pictures | Out-Null }
    $Pictures = (Resolve-Path $Pictures).Path
    Add-Type -AssemblyName System.Drawing
    $jpeg = [System.Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object { $_.MimeType -eq 'image/jpeg' }
    $quality = New-Object System.Drawing.Imaging.EncoderParameters(1)
    $quality.Param[0] = New-Object System.Drawing.Imaging.EncoderParameter([System.Drawing.Imaging.Encoder]::Quality, [long]85)
    foreach ($shot in $shots) {
        $png = Join-Path $AAOutDir "evening-picture.png"
        $file = Join-Path $Pictures "$($shot.Name).jpg"
        & powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $AAHarnessDir 'capture.ps1') -Map Valley -Width 1280 -Height 720 -WarmupFrames 240 `
            -TimeoutSec $TimeoutSec -Out $png -GameArgs "-AAEvening=$($shot.Evening) -AAGameSpeed=0 $($shot.Args)"
        if ($LASTEXITCODE -ne 0) { Stop-AAHarness "the picture $($shot.Name) failed with $LASTEXITCODE" }
        $image = New-Object System.Drawing.Bitmap($png)
        try { $image.Save($file, $jpeg, $quality) } finally { $image.Dispose() }
        if ((Get-Item $file).Length -gt 480000) { Stop-AAHarness "$file is larger than 480 KB" }
        Write-Host "== $file"
    }
    Write-Host "PICTURES OK: $(@($shots).Count) in $Pictures"
    exit 0
}

$outDir = Join-Path $AAOutDir 'evenings'
if (-not (Test-Path $outDir)) { New-Item -ItemType Directory -Path $outDir | Out-Null }
$editor = Get-AAEditorCmd

$runs = @()
foreach ($number in ($Evening | Sort-Object -Unique)) {
    $version = ''
    if ($number -ge 3) { $version = $(if ($CrateOnly) { '-crate-only' } else { '' }) + $(if ($PressBetween) { '-press-between' } else { '' }) }
    $runs += [pscustomobject]@{ Number = $number; Name = "evening-$number$version"; Json = (Join-Path $outDir "evening-$number$version.json"); Proc = $null; Slot = -1; Watch = $null; Seconds = 0.0; Error = '' }
}
Write-Host "Playing $($runs.Count) evening(s) from 16:30 to 07:30 (headless, time cap $TimeoutSec s each)..."

# ---- Side by side, each in a slot of its own ----
$waited = [System.Diagnostics.Stopwatch]::StartNew()
while (@($runs | Where-Object { $_.Slot -ne -2 }).Count -gt 0) {   # -2: it is over
    foreach ($run in $runs) {
        if ($run.Slot -eq -2) { continue }
        if ($null -eq $run.Proc) {
            $slot = Enter-AAEditorSlot
            if ($slot -lt 0) {
                if ($waited.Elapsed.TotalSeconds -gt 1800) {
                    foreach ($other in $runs) { if ($other.Proc -and -not $other.Proc.HasExited) { Stop-AAProcessTree -RootId $other.Proc.Id } }
                    Stop-AAHarness 'no free slot for an Unreal run after 30 minutes'
                }
                continue
            }
            $run.Slot = $slot
            if (Test-Path $run.Json) { Remove-Item -Force $run.Json }
            $arguments = '"' + $AAProjectFile + '" /Game/Maps/Valley -game ' + $AAHeadlessArgs + ' -NoLoadingScreen -NoAssetRegistryCacheWrite' +
                ' -AAEvening=' + $run.Number + ' -AAEveningCrateOnly=' + [int][bool]$CrateOnly + ' -AAEveningPress=' + [int][bool]$PressBetween +
                ' -AAEveningOut="' + $run.Json + '" -abslog="' + (Join-Path $outDir "$($run.Name)-ue.log") + '"'
            $run.Proc = Start-AAProcess -FilePath $editor -Arguments $arguments -LogFile (Join-Path $outDir "$($run.Name).log")
            $run.Watch = [System.Diagnostics.Stopwatch]::StartNew()
            continue
        }
        $ended = $run.Proc.HasExited
        if (-not $ended -and $run.Watch.Elapsed.TotalSeconds -ge $TimeoutSec) {
            Stop-AAProcessTree -RootId $run.Proc.Id
            $null = $run.Proc.WaitForExit(10000)
            $run.Error = "timed out after $TimeoutSec s"
            $ended = $true
        }
        if ($ended) {
            $run.Seconds = [math]::Round($run.Watch.Elapsed.TotalSeconds, 1)
            Exit-AAEditorSlot $run.Slot
            $run.Slot = -2
        }
    }
    Start-Sleep -Milliseconds 250
}

# ---- What came of them ----
$degree = [string][char]0xB0
function Write-AAText([string]$text) { Write-Host $text.Replace($degree + 'C', 'C') }   # the console need not know the sign
function Get-AAGoods($goods, [string]$item) {
    if ($goods.PSObject.Properties.Name -contains $item) { return [math]::Floor([double]$goods.$item + 1e-6) }
    return 0
}

function Show-AAEvening($run, $night) {
    Write-Host ''
    Write-Host ("==== Evening {0}{1} ====" -f $run.Number, $(switch ($run.Number) { 1 { ': everything outdoors' } 2 { ': a hut of 8 x 12 m, one bloomery, shut' } 3 { ': a hut of 8 x 8 m, two bloomeries, shut' } 4 { ': the third, with the door opened at 05:00' } }))
    if (-not $Quiet) {
        Write-Host 'Built:'
        foreach ($deed in $night.deeds) {
            $when = if ($deed.from -eq $deed.to) { $deed.from } else { "$($deed.from) to $($deed.to)" }
            Write-Host ("  {0,-15} {1}{2}" -f $when, $(if ($deed.count -gt 1) { "$($deed.count) x " } else { '' }), $deed.what)
        }
        if ($night.hut_stands) { Write-Host "  The hut stands at $($night.hut_stands)." }
        $names = @(@($night.rows)[-1].machines | ForEach-Object { $_.name })
        Write-Host ''
        Write-Host 'By the hour: what each machine feels in C, and its speed while it has work. Goods in the store.'
        Write-Host ('{0,-6}{1,7}{2,7}' -f 'clock', 'out', 'room') -NoNewline
        foreach ($name in $names) { Write-Host ('{0,12}' -f $name) -NoNewline }
        Write-Host ('{0,8}{1,9}{2,6}{3,8}{4,7}{5,6}{6,7}{7,6}{8,7}' -f 'timber', 'charcoal', 'ore', 'crushed', 'blooms', 'bars', 'plates', 'rods', 'frames')
        foreach ($row in $night.rows) {
            Write-Host ('{0,-6}{1,7:N1}{2,7:N1}' -f $row.clock, $row.outdoors_c, $row.room_c) -NoNewline
            foreach ($name in $names) {
                $machine = $row.machines | Where-Object { $_.name -eq $name } | Select-Object -First 1
                $text = ''
                if ($machine) { $text = ('{0:N1}' -f $machine.felt_c) + $(if ($machine.has_work) { '{0,5:N0}%' -f ([math]::Floor([double]$machine.speed * 100 + 1e-6)) } else { '     -' }) }
                Write-Host ('{0,12}' -f $text) -NoNewline
            }
            $g = $row.goods
            Write-Host ('{0,8}{1,9}{2,6}{3,8}{4,7}{5,6}{6,7}{7,6}{8,7:N0}' -f (Get-AAGoods $g 'timber'), (Get-AAGoods $g 'charcoal'), (Get-AAGoods $g 'hematite_ore'), (Get-AAGoods $g 'crushed_hematite'),
                (Get-AAGoods $g 'iron_bloom'), (Get-AAGoods $g 'wrought_iron_bar'), (Get-AAGoods $g 'iron_plate'), (Get-AAGoods $g 'iron_rod'), $row.frames)
        }
        Write-Host ''
        foreach ($machine in $night.machines) {
            $line = '  {0,-11} felt {1,6:N1} C at {2} to {3,6:N1} C at {4}' -f $machine.name, $machine.coldest_c, $machine.coldest_at, $machine.hottest_c, $machine.hottest_at
            if ($machine.slow_from) { $line += "; below 80 % from $($machine.slow_from), slowest $([math]::Floor([double]$machine.slowest * 100 + 1e-6)) % at $($machine.slowest_at) ($('{0:N1}' -f $machine.slowest_c) C)" }
            if ($machine.stopped_at) { $line += "; stood still first at $($machine.stopped_at)" }
            Write-Host $line
        }
    }
    if ($night.PSObject.Properties.Name -contains 'passed') {
        Write-Host ("On the board: {0}. Iron {1:N1} % of the night, {2} frame(s)." -f $(if ($night.passed) { 'passed' } else { 'failed' }), (100 * $night.iron_share), $night.frames)
        foreach ($line in $night.board) { Write-AAText "  $line" }
    }
    Write-Host 'The spec, and what came:'
    foreach ($check in $night.checks) { Write-AAText ("  {0,-9} {1}: {2}" -f $(if ($check.met) { 'as written' } else { 'NOT SO' }), $check.written, $check.found) }
    foreach ($trouble in $night.trouble) { Write-AAText "  TROUBLE: $trouble" }
    Write-Host ("Took {0:N1} s for {1} steps of the sim ({2:N2} ms each), {3} s with the start of the game." -f $night.wall_seconds, $night.sim_steps, (1000 * $night.wall_seconds / [math]::Max(1, $night.sim_steps)), $run.Seconds)
}

$failed = 0
$otherwise = 0
foreach ($run in $runs) {
    if (-not $run.Error -and -not (Test-Path $run.Json)) { $run.Error = "wrote nothing; the game exited with $($run.Proc.ExitCode)" }
    if ($run.Error) {
        Write-Host ''
        Write-Host "FAIL: evening $($run.Number) $($run.Error) (log: $(Join-Path $outDir "$($run.Name)-ue.log"))"
        $failed++
        continue
    }
    $night = Get-Content -Raw -Encoding UTF8 $run.Json | ConvertFrom-Json
    Show-AAEvening $run $night
    if (@($night.trouble).Count -gt 0 -or $run.Proc.ExitCode -ne 0) { $failed++ }
    elseif (-not $night.as_written) { $otherwise++ }
}
Write-Host ''
Write-Host "Everything about them: $outDir"
if ($failed -gt 0) { Stop-AAHarness "$failed of $($runs.Count) evening(s) did not go through" }
if ($otherwise -gt 0) { Stop-AAHarness "$otherwise of $($runs.Count) evening(s) ended otherwise than the spec says" 2 }
Write-Host "EVENINGS OK: $($runs.Count) of $($runs.Count) ended as the spec says"
exit 0
