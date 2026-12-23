# Proves on the pixels of the running game that vertex colours reach the material as they were in Blender.
# test_bars has five posts with 0, 1/4, 1/2, 3/4 and 1 in them. The map holds one with a material that shows them as its base colour;
# this takes a picture of the base colour buffer, finds the five grays from left to right, and turns them back into numbers.
#   import.ps1 (with test_bars among the machines), then check-bars.ps1
# Exit code 0 only if all five are right to 0.01 and stand low to high from left to right. Time cap: shot.ps1's.
. "$PSScriptRoot\..\..\..\Tools\harness\_common.ps1"
$png = Join-Path $PSScriptRoot 'out\probe.png'
& powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'shot.ps1') -Place probe -Out $png -Width 1280 -Height 720 -Exec 'viewmode VisualizeBuffer,r.BufferVisualizationTarget BaseColor'
if ($LASTEXITCODE -ne 0) { Stop-AAHarness 'no picture' }
Add-Type -AssemblyName System.Drawing; $image = New-Object Drawing.Bitmap($png)
try {
    # the row of pixels just above the plate has green, post, green, post ...: runs of gray between runs of green
    $found = $null
    for ($y = $image.Height - 1; $y -gt $image.Height / 3 -and -not $found; $y -= 3) {
        $runs = @(); $start = -1; $seenGreen = $false
        for ($x = 0; $x -lt $image.Width; $x += 1) {
            $p = $image.GetPixel($x, $y); $green = $p.G -gt 240 -and $p.R -lt 10 -and $p.B -lt 10; $gray = [math]::Abs($p.R - $p.G) -le 3 -and [math]::Abs($p.B - $p.G) -le 3
            if ($gray) { if ($start -lt 0) { $start = $x } } else { if ($start -ge 0 -and $x - $start -gt 25 -and ($seenGreen -or $runs.Count -eq 0)) { $runs += , @($start, $x) }; $start = -1 }
            if ($green) { $seenGreen = $true }
        }
        $inside = @($runs | Where-Object { $_[1] - $_[0] -lt 80 }); if ($inside.Count -eq 5) { $found = @{ y = $y; runs = $inside } }
    }
    if (-not $found) { Stop-AAHarness "five posts are not to be seen in $png" }
    $want = 0, 0.25, 0.5, 0.75, 1; $bad = 0; $last = 100000
    for ($i = 0; $i -lt 5; $i++) {
        $x = [int](($found.runs[$i][0] + $found.runs[$i][1]) / 2); $p = $image.GetPixel($x, $found.y); $value = [math]::Pow($p.G / 255, 2.2)      # the viewer shows numbers with a gamma of 2.2
        $top = $found.y; $from = $found.runs[$i][0]; $to = $found.runs[$i][1]                          # up along the post, which leans in the picture: follow its own gray
        while ($top -gt 0) {
            $hit = @($from..$to | Where-Object { $q = $image.GetPixel($_, $top - 1); [math]::Abs($q.G - $p.G) -le 1 -and [math]::Abs($q.R - $p.R) -le 1 }); if ($hit.Count -lt 5) { break }
            $from = $hit[0] - 2; $to = $hit[-1] + 2; $top--
        }
        $right = [math]::Abs($value - $want[$i]) -le 0.01 -and $top -lt $last; if (-not $right) { $bad++ }; $last = $top
        Write-Host ('post {0}: pixel {1,3} = {2:N3}, wanted {3:N2}, top at row {4}{5}' -f ($i + 1), $p.G, $value, $want[$i], $top, $(if ($right) { '' } else { '   WRONG' }))
    }
} finally { $image.Dispose() }
if ($bad) { Stop-AAHarness "$bad posts are wrong" }
Write-Host 'BARS OK'
exit 0
