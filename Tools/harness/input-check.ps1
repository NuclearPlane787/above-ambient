# Checks in the running game (offscreen, no window) that every key and the mouse do their job.
#   input-check.ps1
#   input-check.ps1 -Exe C:\...\Saved\Package\AboveAmbient.exe     the same in a packaged game
# The game presses its own keys (AAInputProbe.cpp) and says what each did, one line for each:
#   walking (W, S, A, D, Shift), looking, jumping, the visor (V), the tools (1 to 7, R, click, Q), and a row of
#   three foundations with the button held down;
#   the build menu (B): each tile by its key, by a click, and by its key without the menu; closed by B, E, Escape, Q
#   and a click beside; with it open W still walks and the mouse moves only its cursor;
#   E at a door, a wall's vent, a roof's vent, a press, a store and the notice board; what the press is to make, by
#   key and by click, and its switch; the list of keys (H) and the box for developers (F3);
#   F held and let go, and F held while a machine stops;
#   F6, then every part of the game changed, then F7, and everything is as before.
# The events go in where the messages of Windows do, so Slate, the viewport, the engine's loop, Enhanced Input, the
# key mapping and the bindings are the real ones; nothing reaches the desktop. It also checks that the engine keeps
# to the frame-rate limit of the settings. A key of the game that nobody has written a check for makes it fail.
# -GameArgs: more switches.
# Result: Tools/harness/out/input.json. Exit code 0 only if every key did its job. The quick save
# of this run goes to Tools/harness/out/input-quicksave.json, not to the player's own file.
# Caps: the game's sequence stops after 120 s; 20,000 frames; -TimeoutSec.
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
$gameCode = $LASTEXITCODE
if (-not (Test-Path $json)) {
    if ($gameCode -ne 0) { Stop-AAHarness "the game run failed with $gameCode" }
    Stop-AAHarness "no result was written (log: $(Join-Path $AAOutDir 'capture-ue.log'))"
}

$result = [System.IO.File]::ReadAllText($json) | ConvertFrom-Json
Write-Host ''
foreach ($check in $result.checks) {
    Write-Host ('{0,-5} {1,-42} {2}' -f $(if ($check.ok) { 'ok' } else { 'FAIL' }), $check.name, $check.saw)
}
Write-Host ("Frame rate:            {0:N0} a second, limit {1:N0} (0 = none)" -f $result.frames_per_second, $result.frame_rate_limit)
if (-not $result.ok) {
    $failed = @($result.checks | Where-Object { -not $_.ok }).Count
    Stop-AAHarness "$(if ($result.problem) { $result.problem } else { "$failed of $(@($result.checks).Count) checks failed, see above" }) (see $json)"
}
if ($gameCode -ne 0) { Stop-AAHarness "the keys do their job, but the game run failed with $gameCode, see above" }
Write-Host "INPUT OK"
exit 0
