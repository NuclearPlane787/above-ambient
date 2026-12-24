# Makes the pictures of the spec 003b report (docs/reports/003b/) again, each through capture.ps1:
# offscreen, no window, 1280x720 and then shrunk until the file is at most 500 KB. 11 pictures here;
# the twelfth, first-night.png, came from the scripted night of 003b, which evenings.ps1 has replaced.
#   captures-003b.ps1
#   captures-003b.ps1 -Only heat-spread       only the pictures whose name contains this
# Caps: 11 runs, each with capture.ps1's own time cap (-TimeoutSec per run).
param(
    [string]$Only = '',
    [ValidateRange(60, 3600)][int]$TimeoutSec = 600
)

. "$PSScriptRoot\_common.ps1"

$outDir = Join-Path $AARepoRoot 'docs\reports\003b'
if (-not (Test-Path $outDir)) { New-Item -ItemType Directory -Path $outDir | Out-Null }
$capture = Join-Path $AAHarnessDir 'capture.ps1'

# Views are x,y,z,pitch,yaw of the player (metres, degrees). The hut covers x and y from -4 to 4.
$outsideWest = '-13,5,0,-3,-22'        # 9 m west of the hut, looking at its door
$inside      = '-2.6,2.4,0.05,-8,-45'  # in the hut's north-west corner, looking at the stove

$shots = @(
    @{ Name = 'valley-dusk';       Args = '-AAView=-30,-18,0,3,28 -AAHour=17.15' },
    @{ Name = 'night';             Args = "-AAView=$outsideWest -AAHour=22 -AADoorOpen=1 -AASimAdvance=600" },
    @{ Name = 'hut-stove-normal';  Args = "-AAView=$inside -AASimAdvance=600 -AAGameSpeed=0" }
)
# Heat spreading from a cold start, through the visor, from the same spot inside the hut. The game
# speed is 0, so the sim stands still at the given second while the frame is rendered. The last
# one is the hut after ten sim minutes.
$index = 1
foreach ($seconds in @(2, 5, 15, 30, 60, 120, 300, 600)) {
    $shots += @{ Name = "heat-spread-$index-${seconds}s"; Args = "-AAView=$inside -AASimAdvance=$seconds -AAVisor=1 -AAGameSpeed=0" }
    $index++
}

$made = 0
foreach ($shot in $shots) {
    if ($Only -and $shot.Name -notlike "*$Only*") { continue }
    $file = Join-Path $outDir ($shot.Name + '.png')
    Write-Host "== $($shot.Name)"
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $capture -Map Valley -Width 1280 -Height 720 `
        -WarmupFrames 240 -TimeoutSec $TimeoutSec -MaxKB 500 -Out $file -GameArgs $shot.Args
    if ($LASTEXITCODE -ne 0) { Stop-AAHarness "capture of $($shot.Name) failed with $LASTEXITCODE" }
    $made++
}

Write-Host "Made $made picture(s) in $outDir"
Write-Host "CAPTURES OK"
exit 0
