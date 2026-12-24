# Measures frame, sim and thermal-visor times in the running game (offscreen, no window) and prints them.
#   perf.ps1                             Valley at 1920x1080 with 41 placed pieces, 300 frames per half
#   perf.ps1 -ExtraPieces 183 -Frames 600
#   perf.ps1 -Exe C:\...\Saved\Package\AboveAmbient.exe     the same in a packaged game
# -FrameLimit is the most frames a second; 0, no limit, is what measurements want and the default here. The
# game itself has a limit (FrameRateLimit in Config/DefaultGame.ini): -FrameLimit 120 shows what players get.
#   perf.ps1 -Machines 60 -SimAdvance 600 -View '0,-9,3,-14,-90'   60 machines at work, seen from the hut's south side
# -Machines places that many machines (all kinds, at most 100) and full stores among them south of the hut, and
# the sim runs them. What they cost is the difference to a run with the same view and -Machines 0.
# The game measures -Frames frames with the visor off, then -Frames frames with it on; the visor's
# GPU cost is the difference of the two mean GPU frame times. The field station has 8 pieces; -ExtraPieces
# adds rooms east of it (33 makes 41 in all), with stoves that don't burn. The sim is run -SimAdvance seconds
# ahead first, so that -Machines are warm. Results: Tools/harness/out/perf.json; a picture of the measured scene with
# the visor on: out/perf.png. Caps: the frame counts and -TimeoutSec.
# Run it twice on a fresh PC: the first run compiles the visor's shader while it measures.
param(
    [string]$Map = 'Valley',
    [ValidateRange(64, 7680)][int]$Width = 1920,
    [ValidateRange(64, 4320)][int]$Height = 1080,
    [ValidateRange(30, 5000)][int]$Frames = 300,
    [ValidateRange(0, 300)][int]$ExtraPieces = 33,
    [ValidateRange(0, 100)][int]$Machines = 0,
    [ValidateRange(0, 3600)][int]$SimAdvance = 120,
    [string]$View = '-16,-14,0,-6,35',
    [string]$Exe = '',
    [ValidateRange(0, 1000)][int]$FrameLimit = 0,
    [ValidateRange(60, 3600)][int]$TimeoutSec = 900
)

. "$PSScriptRoot\_common.ps1"

if ($View -notmatch '^[0-9.,-]+$') { Stop-AAHarness '-View is x,y,z,pitch,yaw: five numbers with commas' }

$json = (Join-Path $AAOutDir 'perf.json')
$png  = (Join-Path $AAOutDir 'perf.png')
if (Test-Path $json) { Remove-Item -Force $json }

$gameArgs = '-AAPerfOut=' + $json.Replace('\', '/') + ' -AAPerfFrames=' + $Frames +
    ' -AAExtraPieces=' + $ExtraPieces + ' -AAMachines=' + $Machines + ' -AASimAdvance=' + $SimAdvance + ' -AAView=' + $View + ' -AAVisor=1 -AAFrameLimit=' + $FrameLimit

# capture.ps1 does the launching, the time cap and the checks; the game measures before it takes the picture.
$capture = Join-Path $AAHarnessDir 'capture.ps1'
$which = @(if ($Exe) { '-Exe'; $Exe })
& powershell.exe -NoProfile -ExecutionPolicy Bypass -File $capture -Map $Map -Width $Width -Height $Height @which `
    -WarmupFrames 120 -MaxFrames (120 + 2 * $Frames + 1000) -TimeoutSec $TimeoutSec -Out $png -GameArgs $gameArgs
if ($LASTEXITCODE -ne 0) { Stop-AAHarness "the capture run failed with $LASTEXITCODE" }
if (-not (Test-Path $json)) { Stop-AAHarness "no measurements were written (log: $(Join-Path $AAOutDir 'capture-ue.log'))" }

$perf = Get-Content -Raw $json | ConvertFrom-Json
$off = $perf.visor_off
$on  = $perf.visor_on
Write-Host ''
Write-Host "Scene: $($perf.width)x$($perf.height), $($perf.pieces) placed pieces, $($perf.sim_machines) machines in the sim, $($perf.machine_models) machine models, $($perf.sim_chunks) blocks of 16 m simulated, $($perf.sim_chunks_awake) parts of the base awake"
Write-Host ('{0,-28} {1,10} {2,10}' -f '', 'visor off', 'visor on')
Write-Host ('{0,-28} {1,10:N2} {2,10:N2}' -f 'frame ms, mean', $off.frame_ms_mean, $on.frame_ms_mean)
Write-Host ('{0,-28} {1,10:N2} {2,10:N2}' -f 'frame ms, median', $off.frame_ms_p50, $on.frame_ms_p50)
Write-Host ('{0,-28} {1,10:N2} {2,10:N2}' -f 'frame ms, 99th percentile', $off.frame_ms_p99, $on.frame_ms_p99)
Write-Host ('{0,-28} {1,10:N2} {2,10:N2}' -f 'frame ms, worst', $off.frame_ms_max, $on.frame_ms_max)
Write-Host ('{0,-28} {1,10:N2} {2,10:N2}' -f 'GPU ms, mean', $off.gpu_ms_mean, $on.gpu_ms_mean)
Write-Host ('{0,-28} {1,10:N2} {2,10:N2}' -f 'game thread ms, mean', $off.game_thread_ms_mean, $on.game_thread_ms_mean)
Write-Host ('{0,-28} {1,10:N2} {2,10:N2}' -f 'render thread ms, mean', $off.render_thread_ms_mean, $on.render_thread_ms_mean)
Write-Host ('{0,-28} {1,10:N3} {2,10:N3}' -f 'sim ms per tick, mean', $off.sim_ms_per_tick_mean, $on.sim_ms_per_tick_mean)
Write-Host ('{0,-28} {1,10:N3} {2,10:N3}' -f 'sim ms per tick, worst', $off.sim_ms_per_tick_max, $on.sim_ms_per_tick_max)
Write-Host ('{0,-28} {1,10} {2,10}' -f 'frames the sim fell behind', $off.sim_frames_behind, $on.sim_frames_behind)
Write-Host ('{0,-28} {1,10:N3} {2,10:N3}' -f 'visor upload ms per frame', $off.visor_frame_ms_mean, $on.visor_frame_ms_mean)
Write-Host ('{0,-28} {1,10:N3} {2,10:N3}' -f 'visor upload ms, worst', $off.visor_frame_ms_max, $on.visor_frame_ms_max)
Write-Host ('{0,-28} {1,10} {2,10}' -f 'chunks in the last upload', $off.visor_last_pass_chunks, $on.visor_last_pass_chunks)
if ($perf.machine_models -gt 0) {
    Write-Host ('{0,-28} {1,10:N3} {2,10:N3}' -f 'machine models ms per frame', $off.machine_frame_ms_mean, $on.machine_frame_ms_mean)
    Write-Host ('{0,-28} {1,10} {2,10}' -f 'machine parts moved, a frame', $off.machine_parts_moved, $on.machine_parts_moved)
}
Write-Host ("Visor GPU cost (GPU ms on minus off): {0:N2} ms" -f $perf.visor_gpu_ms)
Write-Host "Wrote $json"
Write-Host "PERF OK"
exit 0
