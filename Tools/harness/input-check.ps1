# Checks in the running game (offscreen, no window) that keys and the mouse drive the player.
#   input-check.ps1
#   input-check.ps1 -Exe C:\...\Saved\Package\AboveAmbient.exe     the same in a packaged game
# The game presses W for a second, moves the mouse, taps 2, Q and V (twice) and jumps; then, in
# front of the hut, it places a stove (5, left mouse), removes it (7, left mouse), opens and shuts
# the door (E), saves (F6), places another stove and loads (F7). It writes
# down what the player did. The events go in where the game viewport hands them to the player
# controller, so the engine's loop, Enhanced Input, the key mapping and the bindings are the real
# ones; only the step from the operating system to the viewport is left out.
# It also checks that the engine keeps to the frame-rate limit of the settings. -GameArgs: more switches.
# Result: Tools/harness/out/input.json. Exit code 0 only if every key did its job. The quick save
# of this run goes to Tools/harness/out/input-quicksave.json, not to the player's own file.
# Caps: the game's sequence stops after 10 s; 20,000 frames; -TimeoutSec.
param(
    [string]$Map = 'Valley',
    [string]$Exe = '',
    [string]$GameArgs = '',
    [ValidateRange(60, 3600)][int]$TimeoutSec = 600
)

. "$PSScriptRoot\_common.ps1"

$json = Join-Path $AAOutDir 'input.json'
if (Test-Path $json) { Remove-Item -Force $json }
$quickSave = Join-Path $AAOutDir 'input-quicksave.json'
if (Test-Path $quickSave) { Remove-Item -Force $quickSave }

$capture = Join-Path $AAHarnessDir 'capture.ps1'
$which = @(if ($Exe) { '-Exe'; $Exe })
& powershell.exe -NoProfile -ExecutionPolicy Bypass -File $capture -Map $Map -WarmupFrames 240 -MaxFrames 20000 @which `
    -TimeoutSec $TimeoutSec -Out (Join-Path $AAOutDir 'input-check.png') -GameArgs ('-AAInputProbeOut=' + $json.Replace('\', '/') + ' -AAQuickSave=' + $quickSave.Replace('\', '/') + $(if ($GameArgs) { ' ' + $GameArgs }))
if ($LASTEXITCODE -ne 0) { Stop-AAHarness "the game run failed with $LASTEXITCODE" }
if (-not (Test-Path $json)) { Stop-AAHarness "no result was written (log: $(Join-Path $AAOutDir 'capture-ue.log'))" }

$result = Get-Content -Raw $json | ConvertFrom-Json
Write-Host ''
Write-Host ("W held for 1 s:        {0:N0} cm forward, {1:N0} cm sideways, {2:N1} cm more after release" -f $result.w_forward_cm, $result.w_sideways_cm, $result.drift_after_release_cm)
Write-Host ("Mouse {0} right, {1} forward: yaw {2:N1} degrees, pitch {3:N1} degrees (up is positive)" -f $result.mouse_counts_right, $result.mouse_counts_forward, $result.yaw_degrees, $result.pitch_degrees)
Write-Host ("2 then Q:              build slot {0}, then {1}" -f $result.slot_after_2, $result.slot_after_q)
Write-Host ("V, then V again:       visor {0} -> {1} -> {2}" -f $result.visor_at_start, $result.visor_after_v, $result.visor_after_second_v)
Write-Host ("Space:                 jumped {0:N0} cm" -f $result.jump_cm)
Write-Host ("5 and left mouse:      {0} pieces -> {1} (the stove fits: {2})" -f $result.pieces_at_start, $result.pieces_after_5_and_click, $result.stove_fits)
Write-Host ("7 and left mouse:      -> {0} pieces" -f $result.pieces_after_7_and_click)
Write-Host ("E, then E again:       door open {0} -> {1} -> {2}" -f $result.door_open_at_start, $result.door_open_after_e, $result.door_open_after_second_e)
Write-Host ("F6:                    file written: {0}; the HUD says '{1}'" -f $result.save_file_written, $result.save_notice)
Write-Host ("one more stove, F7:    {0} pieces -> {1}; the HUD says '{2}'" -f $result.pieces_before_load, $result.pieces_after_load, $result.load_notice)
Write-Host ("Engine view mode:      {0} before, {1} after (a change means a game key is also an engine debug key)" -f $result.view_mode_at_start, $result.view_mode_at_end)
Write-Host ("Frame rate:            {0:N0} a second, limit {1:N0} (0 = none)" -f $result.frames_per_second, $result.frame_rate_limit)
if (-not $result.ok) { Stop-AAHarness "a key or the mouse did not do its job, or a setting does not hold: $($result.problem) (see $json)" }
Write-Host "INPUT OK"
exit 0
