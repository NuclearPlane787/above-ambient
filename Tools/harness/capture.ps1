# Renders one frame of a map to a PNG. Runs the game offscreen: no editor UI and no window.
#   capture.ps1 -Map Sandbox                         writes Tools/harness/out/capture-Sandbox.png
#   capture.ps1 -Map Sandbox -Out C:\temp\shot.png -Width 1920 -Height 1080
# -Map is a name under /Game/Maps, or a full package path such as /Game/Maps/Sandbox.
# -GameArgs passes extra switches to the game, such as '-AAHour=0' (start at midnight); see the README.
# -MaxKB 500 shrinks the picture (keeping its shape) until the file is at most that many KB, for reports.
# Caps: -WarmupFrames (frames rendered before the capture), -MaxFrames (frames in all; 0 means
# the warm-up and 2000 more) and -TimeoutSec.
# Log: Tools/harness/out/capture.log. Exit code 0 only if a valid PNG was written.
param(
    [string]$Map = 'Sandbox',
    [string]$Out,
    [ValidateRange(64, 7680)][int]$Width = 1280,
    [ValidateRange(64, 4320)][int]$Height = 720,
    [ValidateRange(1, 10000)][int]$WarmupFrames = 90,
    [ValidateRange(60, 3600)][int]$TimeoutSec = 600,
    [string]$GameArgs = '',
    [ValidateRange(0, 100000)][int]$MaxKB = 0,
    [ValidateRange(0, 200000)][int]$MaxFrames = 0
)

. "$PSScriptRoot\_common.ps1"

if ($GameArgs -notmatch '^[A-Za-z0-9_=.,:/ -]*$') { Stop-AAHarness "-GameArgs may only contain letters, digits and _ = . , : / - and spaces" }
if ($Map -notmatch '^[A-Za-z0-9_/]+$') { Stop-AAHarness "-Map may only contain letters, digits, '_' and '/'" }
$mapPath = if ($Map.StartsWith('/')) { $Map } else { "/Game/Maps/$Map" }
$mapName = $mapPath.Split('/')[-1]

if ($mapPath.StartsWith('/Game/')) {
    $mapFile = Join-Path $AARepoRoot ('Content\' + $mapPath.Substring(6).Replace('/', '\') + '.umap')
    if (-not (Test-Path $mapFile)) { Stop-AAHarness "map not found: $mapFile" }
}

if (-not $Out) { $Out = Join-Path $AAOutDir "capture-$mapName.png" }
$Out = [System.IO.Path]::GetFullPath($Out)
if (Test-Path $Out) { Remove-Item -Force $Out }

$editor = Get-AAEditorCmd
$log    = Join-Path $AAOutDir 'capture.log'

# The game gives up by itself a little before the script would kill it.
$gameSeconds = [math]::Max(30, $TimeoutSec - 30)
$maxFrames   = if ($MaxFrames -gt 0) { [math]::Max($MaxFrames, $WarmupFrames + 1) } else { $WarmupFrames + 2000 }

$arguments = '"' + $AAProjectFile + '" ' + $mapPath + ' -game -RenderOffScreen -windowed' +
    ' -ResX=' + $Width + ' -ResY=' + $Height + ' -ForceRes' +
    ' -unattended -nosplash -nopause -nosound -NoLoadingScreen' +
    ' -AACapture="' + $Out + '" -AACaptureWarmupFrames=' + $WarmupFrames +
    ' -AACaptureMaxFrames=' + $maxFrames + ' -AACaptureMaxSeconds=' + $gameSeconds +
    ' -abslog="' + (Join-Path $AAOutDir 'capture-ue.log') + '"' + $(if ($GameArgs) { ' ' + $GameArgs } else { '' })

Write-Host "Capturing $mapPath at ${Width}x${Height} after $WarmupFrames frames (offscreen, time cap $TimeoutSec s)..."
$run = Invoke-AAProcess -FilePath $editor -Arguments $arguments -LogFile $log -TimeoutSec $TimeoutSec

if ($run.TimedOut)         { Stop-AAHarness "capture timed out after $TimeoutSec s (log: $log)" }
if (-not (Test-Path $Out)) { Stop-AAHarness "no PNG was written; exit code $($run.ExitCode) (log: $log)" }

# Check that the file really is a PNG and read its size from the header.
$bytes = [System.IO.File]::ReadAllBytes($Out)
$signature = @(0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A)
if ($bytes.Length -lt 33) { Stop-AAHarness "$Out is too small to be a PNG ($($bytes.Length) bytes)" }
for ($i = 0; $i -lt 8; $i++) {
    if ($bytes[$i] -ne $signature[$i]) { Stop-AAHarness "$Out is not a PNG file" }
}
$pngWidth  = ([int]$bytes[16] -shl 24) -bor ([int]$bytes[17] -shl 16) -bor ([int]$bytes[18] -shl 8) -bor [int]$bytes[19]
$pngHeight = ([int]$bytes[20] -shl 24) -bor ([int]$bytes[21] -shl 16) -bor ([int]$bytes[22] -shl 8) -bor [int]$bytes[23]

# Count distinct colours on a coarse grid. A single flat colour usually means nothing was rendered.
$distinct = -1
try {
    Add-Type -AssemblyName System.Drawing
    $bitmap = New-Object System.Drawing.Bitmap($Out)
    try {
        $seen = New-Object 'System.Collections.Generic.HashSet[int]'
        for ($y = 0; $y -lt 16; $y++) {
            for ($x = 0; $x -lt 16; $x++) {
                $px = [int](($x + 0.5) * $bitmap.Width / 16)
                $py = [int](($y + 0.5) * $bitmap.Height / 16)
                $null = $seen.Add($bitmap.GetPixel($px, $py).ToArgb())
            }
        }
        $distinct = $seen.Count
    } finally { $bitmap.Dispose() }
} catch { }

Write-Host "Wrote $Out (${pngWidth}x${pngHeight}, $($bytes.Length) bytes, $distinct distinct colours in a 16x16 sample) in $($run.Seconds) s"
if ($distinct -eq 1) { Write-Host 'WARNING: the frame is one flat colour. The map may be empty or unlit.' }

if ($pngWidth -ne $Width -or $pngHeight -ne $Height) {
    Stop-AAHarness "PNG is ${pngWidth}x${pngHeight}, expected ${Width}x${Height}"
}
if ($run.ExitCode -ne 0) { Stop-AAHarness "game exited with $($run.ExitCode) (log: $log)" }

# Shrink for a report: scale the picture down until the file fits. Count cap: 8 rounds.
if ($MaxKB -gt 0) {
    Add-Type -AssemblyName System.Drawing
    for ($round = 0; $round -lt 8 -and (Get-Item $Out).Length -gt $MaxKB * 1000; $round++) {
        $source = New-Object System.Drawing.Bitmap($Out)
        $factor = [math]::Min(0.9, [math]::Sqrt(($MaxKB * 1000) / (Get-Item $Out).Length) * 0.95)
        $newWidth  = [math]::Max(64, [int]($source.Width * $factor))
        $newHeight = [math]::Max(36, [int]($source.Height * $factor))
        $small = New-Object System.Drawing.Bitmap($newWidth, $newHeight)
        $graphics = [System.Drawing.Graphics]::FromImage($small)
        $graphics.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
        $graphics.DrawImage($source, 0, 0, $newWidth, $newHeight)
        $graphics.Dispose()
        $source.Dispose()
        $small.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
        $small.Dispose()
        Write-Host "Shrunk to ${newWidth}x${newHeight}: $((Get-Item $Out).Length) bytes"
    }
    if ((Get-Item $Out).Length -gt $MaxKB * 1000) { Stop-AAHarness "could not shrink $Out below $MaxKB KB" }
}

Write-Host "CAPTURE OK"
exit 0
