# The first night: a hut of 8 x 8 m with a stove from dusk to morning, in the running game (offscreen,
# no window) at a raised game speed, with one picture through the thermal visor and one row of
# temperatures per game hour. The game builds the hut for this run, 8 m east of the field station.
#   first-night.ps1                     17:00 to 07:00 at 10x: 15 pictures, about 4 minutes
#   first-night.ps1 -Hours 3 -Speed 20  a short one
# Writes into Tools/harness/out/night/: night-00.png ... (one per game hour), night.json (the
# temperatures and the sim's numbers) and first-night.png (all pictures on one sheet, each with
# its clock time and the temperatures inside and outside; at most -MaxKB). -Sheet puts the sheet
# somewhere else. -Wind switches the stand-in for wind on (open air follows the ambient temperature;
# without it the run shows the sim as it is). Caps: -Hours + 1 pictures, 200,000 frames, -TimeoutSec.
param(
    [ValidateRange(0, 23)][int]$StartHour = 17,
    [ValidateRange(1, 24)][int]$Hours = 14,
    [ValidateRange(1, 100)][int]$Speed = 10,
    [string]$View = '9.4,2.4,0.05,-8,-45',
    [string]$Sheet,
    [switch]$Wind,
    [ValidateRange(50, 100000)][int]$MaxKB = 500,
    [ValidateRange(120, 3600)][int]$TimeoutSec = 1200
)

. "$PSScriptRoot\_common.ps1"

if ($View -notmatch '^[0-9.,-]+$') { Stop-AAHarness '-View is x,y,z,pitch,yaw: five numbers with commas' }

$nightDir = Join-Path $AAOutDir 'night'
if (-not (Test-Path $nightDir)) { New-Item -ItemType Directory -Path $nightDir | Out-Null }
# Clear what an earlier run left: the files this script makes, by name. Count cap: 25 pictures.
for ($i = 0; $i -le 24; $i++) {
    $old = Join-Path $nightDir ('night-{0:00}.png' -f $i)
    if (Test-Path $old) { Remove-Item -Force $old }
}
$json = Join-Path $nightDir 'night.json'
if (Test-Path $json) { Remove-Item -Force $json }
if (-not $Sheet) { $Sheet = Join-Path $nightDir 'first-night.png' }
$Sheet = [System.IO.Path]::GetFullPath($Sheet)

$gameArgs = '-AANightOut=' + $nightDir.Replace('\', '/') + ' -AANightStart=' + $StartHour + ' -AANightHours=' + $Hours +
    ' -AANightSpeed=' + $Speed + ' -AAView=' + $View + ' -AAOutdoorAir=' + $(if ($Wind) { '1' } else { '0' })

$capture = Join-Path $AAHarnessDir 'capture.ps1'
& powershell.exe -NoProfile -ExecutionPolicy Bypass -File $capture -Map Valley -Width 1280 -Height 720 `
    -WarmupFrames 240 -MaxFrames 200000 -TimeoutSec $TimeoutSec -Out (Join-Path $nightDir 'night-end.png') -GameArgs $gameArgs
if ($LASTEXITCODE -ne 0) { Stop-AAHarness "the night run failed with $LASTEXITCODE" }
if (-not (Test-Path $json)) { Stop-AAHarness "no temperatures were written (log: $(Join-Path $AAOutDir 'capture-ue.log'))" }

$night = Get-Content -Raw $json | ConvertFrom-Json
$rows = @($night.rows)
if ($rows.Count -ne $Hours + 1) { Stop-AAHarness "expected $($Hours + 1) rows, found $($rows.Count)" }
foreach ($row in $rows) {
    if (-not (Test-Path (Join-Path $nightDir $row.file))) { Stop-AAHarness "picture missing: $($row.file)" }
}

# The sheet: every picture small, with its clock time and temperatures under it.
Add-Type -AssemblyName System.Drawing
function Format-AACelsius([double]$value) {
    $sign = '+'
    if ($value -lt 0) { $sign = '-' }
    return $sign + ([math]::Abs($value)).ToString('0.0', [System.Globalization.CultureInfo]::InvariantCulture)
}
function New-AASheet([int]$thumbWidth) {
    $columns = 5
    $thumbHeight = [int]($thumbWidth * 9 / 16)
    $labelHeight = [math]::Max(14, [int]($thumbWidth / 13))
    $gridRows = [int][math]::Ceiling($rows.Count / $columns)
    $sheetBitmap = New-Object System.Drawing.Bitmap(($columns * $thumbWidth), ($gridRows * ($thumbHeight + $labelHeight)))
    $graphics = [System.Drawing.Graphics]::FromImage($sheetBitmap)
    $graphics.Clear([System.Drawing.Color]::FromArgb(20, 20, 24))
    $graphics.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $graphics.TextRenderingHint = [System.Drawing.Text.TextRenderingHint]::AntiAlias
    $font = New-Object System.Drawing.Font('Segoe UI', [single]($labelHeight * 0.55), [System.Drawing.FontStyle]::Regular, [System.Drawing.GraphicsUnit]::Pixel)
    $brush = [System.Drawing.Brushes]::White
    for ($i = 0; $i -lt $rows.Count; $i++) {
        $row = $rows[$i]
        $x = ($i % $columns) * $thumbWidth
        $y = [int][math]::Floor($i / $columns) * ($thumbHeight + $labelHeight)
        $picture = New-Object System.Drawing.Bitmap((Join-Path $nightDir $row.file))
        $graphics.DrawImage($picture, $x, $y, $thumbWidth, $thumbHeight)
        $picture.Dispose()
        $label = "$($row.clock)   in $(Format-AACelsius $row.inside_mean_c) C   out $(Format-AACelsius $row.outside_c) C"
        $graphics.DrawString($label, $font, $brush, [single]($x + 4), [single]($y + $thumbHeight + $labelHeight * 0.12))
    }
    $font.Dispose()
    $graphics.Dispose()
    $sheetBitmap.Save($Sheet, [System.Drawing.Imaging.ImageFormat]::Png)
    $size = "$($sheetBitmap.Width)x$($sheetBitmap.Height)"
    $sheetBitmap.Dispose()
    return $size
}
$sheetDir = Split-Path -Parent $Sheet
if (-not (Test-Path $sheetDir)) { New-Item -ItemType Directory -Path $sheetDir | Out-Null }
$thumbWidth = 384
for ($round = 0; $round -lt 10; $round++) {   # count cap: 10 sizes
    $size = New-AASheet $thumbWidth
    $bytes = (Get-Item $Sheet).Length
    if ($bytes -le $MaxKB * 1000) { break }
    $thumbWidth = [int]($thumbWidth * 0.88)
}
if ((Get-Item $Sheet).Length -gt $MaxKB * 1000) { Stop-AAHarness "could not get the sheet below $MaxKB KB" }

Write-Host ''
Write-Host ("The night from {0}:00, {1} game hours at {2}x: {3:N0} s with the clock running, {4:N0} s in all" -f $StartHour, $Hours, $Speed, $night.real_seconds_running, $night.real_seconds_total)
Write-Host ('{0,-7} {1,9} {2,9} {3,12} {4,18} {5,9}' -f 'clock', 'ambient', 'outside', 'inside mean', 'inside low to high', 'stove')
foreach ($row in $rows) {
    Write-Host ('{0,-7} {1,9:N1} {2,9:N1} {3,12:N1} {4,18} {5,9:N0}' -f $row.clock, $row.ambient_c, $row.outside_c, $row.inside_mean_c,
        ('{0:N1} to {1:N1}' -f $row.inside_min_c, $row.inside_max_c), $row.stove_c)
}
Write-Host ("Sim: {0} steps, {1:N3} ms per tick (worst {2:N3}), behind in {3} of {4} frames, {5:N1} sim seconds dropped" -f `
    $night.sim_steps, $night.sim_ms_per_tick_mean, $night.sim_ms_per_tick_max, $night.sim_frames_behind, $night.sim_frames, $night.sim_seconds_dropped)
Write-Host "Sheet: $Sheet ($size, $((Get-Item $Sheet).Length) bytes)"
Write-Host "Temperatures: $json"
Write-Host "FIRST NIGHT OK"
exit 0
