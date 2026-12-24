# A pair of hands: play the game by sending keys and mouse movements, and look at a picture after each.
# The game runs offscreen (no window) and stands still between actions, so there is no hurry.
#
#   hands.ps1 -Start -Session p1            starts the game; prints the path of the first picture
#   hands.ps1 -Session p1 -Do "W 1.5; E"    does the actions in order; prints a picture's path for each
#   hands.ps1 -Session p1 -Stop             ends the game
#   hands.ps1 -Help                         prints this
#
# Actions, separated with ; (a word that isn't one is refused with the list, and nothing of the line is done):
#   W 1.5           holds a key for so many seconds of the game's time; several at once: W+Shift 2
#   B               taps a key
#   click           taps the left mouse button; also rightclick and middleclick; hold click 1 holds it
#   mouse 300 -40   moves the mouse by counts: to the right (left with -) and down (up with -);
#                   a third number is the seconds it takes
#   wheel 1         turns the mouse wheel by notches, away from you (towards you with -)
#   wait 5          lets seconds pass
#   keydown W       presses a key and leaves it down; keyup W lets go of it, keyup all of everything
#   picture         only takes a picture
# Keys: A to Z, 0 to 9, F1 to F12, Space, Shift, Ctrl, Alt, Tab, Enter, Escape, Backspace, Up, Down, Left,
# Right, and all others of a keyboard by the engine's names (LeftBracket, NumPadOne, ...).
#
# The mouse: 2143 counts turn the view by 90 degrees (24 counts are one degree). To aim at something in a picture
# 1280 wide: 2.1 counts for each pixel that it is away from the middle, 1.7 at the edges. While a window is open the
# mouse moves the window's cursor instead, by 93.3 pixels of a picture 720 high for 100 counts. -Start prints these
# numbers as they are with the present settings.
#
# Time: an action takes the seconds it says, a tap a tenth of a second, a movement of the mouse up to half a
# second; after it the game goes on until the player stands (at most 1.5 s). Then the whole world stands still.
# If the game lets go of fast time by itself while its key is held, the action ends there, and the line with it:
# the picture shows what the game says.
#
# Several games can run side by side, each with a -Session of its own. A session has its folder,
# Tools/harness/out/hands/<session>: the pictures 001.png, 002.png and so on, the log (game.log), all actions
# and answers (do-<n>.txt, answer-<n>.txt), and its own saved game (quick.json), never the player's.
# -Start begins anew: the pictures and the saved game of an older session of that name are deleted, and what it set
# in the game's settings is gone. -KeepSave keeps the saved game (F7 loads it) and the settings.
#
#   -Exe <path>     plays a packaged game instead of the editor's build of this checkout
#   -Map <name>     the map to start in, under /Game/Maps. Without it: Valley, and with -Exe whatever the game
#                   itself starts with
#   -GameArgs       extra switches for the game, such as '-AAHour=22'; see the README
#   -TimeoutSec     -Start: how long to wait for the first picture (600). -Do: how long all of its actions may
#                   take on this PC (100): the action that is running then is cut short and the answer says so.
#
# A game counts as one of the harness's Unreal runs, and -Start waits for a free place. It ends by itself after
# 20 minutes without an action (-IdleMinutes) and after 3 hours in all (-TotalMinutes). If it crashed, the next
# -Do says so with the end of the log.
# Exit code 0 only if everything was done; 2 if a -Do was cut short.
param(
    [switch]$Start,
    [string]$Do,
    [switch]$Stop,
    [switch]$Help,
    [string]$Session = 'p1',
    [string]$Exe,
    [string]$Map = '',
    [ValidateRange(320, 3840)][int]$Width = 1280,
    [ValidateRange(180, 2160)][int]$Height = 720,
    [string]$GameArgs = '',
    [switch]$KeepSave,
    [ValidateRange(0, 3600)][int]$TimeoutSec = 0,
    [ValidateRange(0.1, 180)][double]$IdleMinutes = 20,
    [ValidateRange(0.1, 180)][double]$TotalMinutes = 180,
    # For the script itself: the hidden process that starts the game and looks after it.
    [switch]$Guard
)

. "$PSScriptRoot\_common.ps1"

if ($Session -notmatch '^[A-Za-z0-9_-]{1,40}$') { Stop-AAHarness '-Session may only contain letters, digits, _ and - (at most 40)' }
$folder    = Join-Path $AAOutDir "hands\$Session"
$setupFile = Join-Path $folder 'session.json'   # what -Start was asked for, for the guard
$gameFile  = Join-Path $folder 'game.json'      # the game's process
$endFile   = Join-Path $folder 'exit.json'      # how it ended
$stopFile  = Join-Path $folder 'stop.txt'
$readyFile = Join-Path $folder 'ready.txt'
$gameLog   = Join-Path $folder 'game.log'

# Writes a file in one move, so that whoever waits for it never reads half of it.
function Set-AAWholeFile {
    param([string]$Path, [string]$Text)
    [System.IO.File]::WriteAllText("$Path.tmp", $Text, (New-Object System.Text.UTF8Encoding($false)))
    # A virus scanner may hold a new file for a moment.
    for ($attempt = 1; ; $attempt++) {
        try { Move-Item -Force "$Path.tmp" $Path -ErrorAction Stop; return } catch { if ($attempt -ge 20) { throw } }
        Start-Sleep -Milliseconds 50
    }
}

# Reads a file that another process may be writing.
function Get-AASharedText {
    param([string]$Path)
    if (-not (Test-Path $Path)) { return '' }
    for ($attempt = 0; $attempt -lt 20; $attempt++) {
        try {
            $stream = New-Object System.IO.FileStream($Path, [System.IO.FileMode]::Open, [System.IO.FileAccess]::Read, [System.IO.FileShare]::ReadWrite)
            try { return (New-Object System.IO.StreamReader($stream)).ReadToEnd() } finally { $stream.Dispose() }
        } catch [System.IO.IOException] { Start-Sleep -Milliseconds 50 }
    }
    return ''
}

# The process named in a file as {pid, startTicks}, or $null if it is gone.
function Get-AANamedProcess {
    param([string]$Path)
    $text = Get-AASharedText $Path
    if (-not $text) { return $null }
    $saved = $text | ConvertFrom-Json
    $proc = Get-Process -Id ([int]$saved.pid) -ErrorAction SilentlyContinue
    if ($proc -and $proc.StartTime.Ticks -eq [int64]$saved.startTicks) { return $proc }
    return $null
}

function Get-AASelfAsJson {
    param($Process)
    return (ConvertTo-Json @{ pid = $Process.Id; startTicks = $Process.StartTime.Ticks })
}

# ---- The guard: a hidden process that lives as long as the game ----

if ($Guard) {
    $setup = Get-AASharedText $setupFile | ConvertFrom-Json
    $result = @{ code = -1; reason = '' }
    $slot = -1
    $packageLock = $null
    try {
        # A place among the harness's Unreal runs. Cap: 20 minutes.
        $watch = [System.Diagnostics.Stopwatch]::StartNew()
        while (($slot = Enter-AAEditorSlot) -lt 0) {
            if (Test-Path $stopFile) { $result.reason = 'it was told to stop before it had started'; return }
            if ($watch.Elapsed.TotalSeconds -gt 1200) { $result.reason = 'there was no free place for an Unreal run for 20 minutes'; return }
            Start-Sleep -Milliseconds 500
        }
        if ($setup.file -match '^(.*\\Saved)\\Package\\[^\\]+$') {
            # Keeps the package.ps1 of that checkout from replacing the game while it runs.
            $AAPackageLockFile = Join-Path $Matches[1] 'Package.lock'
            $packageLock = Enter-AAPackageLock
            if (-not $packageLock) { $result.reason = 'package.ps1 is making a new game in that folder right now'; return }
        }
        $proc = Start-Process -FilePath $setup.file -ArgumentList $setup.arguments -WindowStyle Hidden -PassThru
        $null = $proc.Handle   # keeps the exit code readable
        Set-AAWholeFile $gameFile (Get-AASelfAsJson $proc)
        $capMs = [int](([double]$setup.totalMinutes + 2) * 60000)
        if (-not $proc.WaitForExit($capMs)) {
            $result.reason = 'it did not end by itself after its time and was stopped'
            Stop-AAProcessTree -RootId $proc.Id
            $null = $proc.WaitForExit(10000)
        }
        $result.code = $proc.ExitCode
    } catch {
        $result.reason = "$_"
    } finally {
        if ($slot -ge 0) { Exit-AAEditorSlot $slot }
        if ($packageLock) { $packageLock.Dispose() }
        $own = Get-AASharedText (Join-Path $folder 'ended.txt')
        if ($own -and -not $result.reason) { $result.reason = $own }
        $result.at = Get-Date -Format 'HH:mm:ss'
        Set-AAWholeFile $endFile (ConvertTo-Json $result)
    }
    exit 0
}

# ---- For the caller ----

$selfWatch = [System.Diagnostics.Stopwatch]::StartNew()
$guardFile = Join-Path $folder 'guard.json'

# Tells how the game ended, if it did, with the end of its log if that was a crash. Then ends the script.
function Stop-AAGameGone {
    $text = Get-AASharedText $endFile
    if (-not $text) { Stop-AAHarness "session $Session is not running (its folder: $folder). Start it with: hands.ps1 -Start -Session $Session" }
    $end = $text | ConvertFrom-Json
    if ($end.code -eq 0 -or -not (Test-Path $gameLog)) {
        Stop-AAHarness "the game of session $Session ended at $($end.at): $($end.reason). Start it anew with: hands.ps1 -Start -Session $Session"
    }
    Write-Host "The game of session $Session CRASHED at $($end.at), exit code $($end.code). $($end.reason)"
    Write-Host "The last lines of its log, $($gameLog):"
    $lines = @((Get-AASharedText $gameLog) -split "`r?`n" | Where-Object { $_ })
    $from = [math]::Max(0, $lines.Count - 15)
    # What went wrong usually stands above the list of functions.
    for ($i = 0; $i -lt $from; $i++) {
        if ($lines[$i] -match 'Fatal error|Assertion failed|Ensure condition failed|Unhandled Exception|LogWindows: Error') { $from = [math]::Min($from, $i); break }
    }
    $lines[$from..([math]::Min($lines.Count - 1, $from + 40))] |
        ForEach-Object { Write-Host ('  ' + $(if ($_.Length -gt 200) { $_.Substring(0, 200) + '...' } else { $_ })) }
    Stop-AAHarness "the game crashed. Start it anew with: hands.ps1 -Start -Session $Session"
}

# Prints the lines of an answer as they come, until one that starts with #. Returns that one, or '' if the time
# is over, or 'gone' if the game is.
function Wait-AAAnswer {
    param([string]$Path, [double]$Seconds)
    $watch = [System.Diagnostics.Stopwatch]::StartNew()
    $shown = 0
    $told = $false
    while ($true) {
        # In this order: what a game says before it ends is read after it is gone.
        $alive = $null -ne (Get-AANamedProcess $guardFile)
        $text = Get-AASharedText $Path
        $end = $text.LastIndexOf("`n")
        if ($end -ge 0) {
            $lines = @($text.Substring(0, $end) -split "`r?`n")
            for (; $shown -lt $lines.Count; $shown++) {
                if ($lines[$shown].StartsWith('#')) { return $lines[$shown] }
                Write-Host $lines[$shown]
            }
        }
        if (-not $alive) { return 'gone' }
        if ($watch.Elapsed.TotalSeconds -ge $Seconds) { return '' }
        if (-not $told -and $watch.Elapsed.TotalSeconds -gt 5 -and -not (Test-Path $gameFile)) {
            Write-Host "Waiting for a free place: $AAEditorSlots Unreal runs of the harness are going on already."
            $told = $true
        }
        Start-Sleep -Milliseconds 100
    }
}

# Ends the game of this session, if there is one: asks it, and stops it by PID if it doesn't answer.
function Stop-AAGame {
    $guard = Get-AANamedProcess $guardFile
    $game = Get-AANamedProcess $gameFile
    if (-not $guard -and -not $game) { return $false }
    Set-AAWholeFile $stopFile 'stop'
    if ($game) {
        if (-not $game.WaitForExit(20000)) {
            Write-Host "The game (PID $($game.Id)) did not answer; stopping it."
            Stop-AAProcessTree -RootId $game.Id
        }
    }
    if ($guard) { $null = $guard.WaitForExit(15000) }
    return $true
}

$asked = @(@($Start, $Stop, $PSBoundParameters.ContainsKey('Do')) | Where-Object { $_ })
if ($Help -or $asked.Count -ne 1) {
    # The lines at the top of this file.
    foreach ($line in [System.IO.File]::ReadAllLines($PSCommandPath)) {
        if (-not $line.StartsWith('#')) { break }
        Write-Host ($line -replace '^# ?', '')
    }
    if ($Help) { exit 0 }
    Stop-AAHarness 'give one of -Start, -Do "<actions>" and -Stop, and the -Session it is for'
}

# One call at a time for each session: the others wait for their turn.
$pathBytes = [System.Text.Encoding]::UTF8.GetBytes($folder.ToLowerInvariant())
$pathHash  = [System.BitConverter]::ToString([System.Security.Cryptography.MD5]::Create().ComputeHash($pathBytes)).Replace('-', '')
$turn = New-Object System.Threading.Mutex($false, "Local\AAHands$pathHash")
if (-not $Stop) {
    $mine = $false
    try { $mine = $turn.WaitOne(600000) } catch [System.Threading.AbandonedMutexException] { $mine = $true }
    if (-not $mine) { Stop-AAHarness "another call for session $Session is still at work after 10 minutes" }
}

if ($Stop) {
    if (Stop-AAGame) { Write-Host "Session $Session has ended. Its pictures and its log stay in $folder" }
    else { Write-Host "Session $Session is not running." }
    exit 0
}

if ($Start) {
    if ($TimeoutSec -eq 0) { $TimeoutSec = 600 }
    if ($GameArgs -notmatch '^[A-Za-z0-9_=.,:/ -]*$') { Stop-AAHarness '-GameArgs may only contain letters, digits and _ = . , : / - and spaces' }
    if (-not $Map -and -not $Exe) { $Map = 'Valley' }
    if ($Map -and $Map -notmatch '^[A-Za-z0-9_/]+$') { Stop-AAHarness "-Map may only contain letters, digits, '_' and '/'" }
    $mapPath = if ($Map.StartsWith('/')) { $Map } else { "/Game/Maps/$Map" }
    if ((Get-AANamedProcess $guardFile) -or (Get-AANamedProcess $gameFile)) {
        Stop-AAHarness "session $Session is running already. End it with: hands.ps1 -Stop -Session $Session"
    }

    # A new player has no settings of an older one: every start gets a user folder of its own (6 MB).
    $userDir = Join-Path $folder ('user-' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
    if ($KeepSave -and (Test-Path $setupFile)) {
        $before = (Get-AASharedText $setupFile | ConvertFrom-Json).userDir
        if (Test-Path $before) { $userDir = $before }
    }

    $gameSwitches = ' -RenderOffScreen -windowed -ResX=' + $Width + ' -ResY=' + $Height + ' -ForceRes' +
        ' -unattended -nosplash -nopause -nosound -NoLoadingScreen' +
        ' -AAHands="' + $folder + '" -AAHandsIdleMinutes=' + $IdleMinutes.ToString([cultureinfo]::InvariantCulture) +
        ' -AAHandsTotalMinutes=' + $TotalMinutes.ToString([cultureinfo]::InvariantCulture) +
        ' -AAQuickSave="' + (Join-Path $folder 'quick.json') + '" -UserDir="' + $userDir + '"' +
        ' -abslog="' + $gameLog + '"' + $(if ($GameArgs) { ' ' + $GameArgs } else { '' })
    if ($Exe) {
        if (-not (Test-Path $Exe -PathType Leaf)) { Stop-AAHarness "there is no game at $Exe" }
        $file = (Resolve-Path $Exe).Path
        $arguments = $(if ($Map) { "$mapPath " } else { '' }) + $gameSwitches.Trim()
    } else {
        if ($mapPath.StartsWith('/Game/')) {
            $mapFile = Join-Path $AARepoRoot ('Content\' + $mapPath.Substring(6).Replace('/', '\') + '.umap')
            if (-not (Test-Path $mapFile)) { Stop-AAHarness "map not found: $mapFile" }
        }
        $file = Get-AAEditorExe
        # The last switch keeps the editor's MCP server off, whatever the user's own settings say: a game that
        # runs for hours must not sit on its port (8000).
        $arguments = '"' + $AAProjectFile + '" ' + $mapPath + ' -game' + $gameSwitches +
            ' -ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False'
    }

    # The older session of that name goes, file by file.
    if (-not (Test-Path $folder)) { New-Item -ItemType Directory -Path $folder -Force | Out-Null }
    Get-ChildItem -Path $folder -File | Where-Object {
        $_.Name -match '^(\d+\.png|(do|answer)-\d+\.txt|(ready|ended|stop)\.txt|(session|game|guard|exit)\.json|.*\.tmp)$' -or ($_.Name -like 'quick.json*' -and -not $KeepSave)
    } | Remove-Item -Force
    Remove-AAOldLog $gameLog

    Set-AAWholeFile $setupFile (ConvertTo-Json @{ file = $file; arguments = $arguments; userDir = $userDir; totalMinutes = $TotalMinutes })
    $guardProcess = Start-Process -FilePath 'powershell.exe' -WindowStyle Hidden -PassThru `
        -ArgumentList ('-NoProfile -NonInteractive -ExecutionPolicy Bypass -File "' + $PSCommandPath + '" -Guard -Session ' + $Session)
    Set-AAWholeFile $guardFile (Get-AASelfAsJson $guardProcess)

    Write-Host "Starting session $Session at ${Width}x${Height}, offscreen..."
    $end = Wait-AAAnswer -Path $readyFile -Seconds $TimeoutSec
    if ($end -eq 'gone') { Stop-AAGameGone }
    if ($end -eq '') {
        $null = Stop-AAGame
        Stop-AAHarness "no picture after $TimeoutSec s; the game was stopped (log: $gameLog)"
    }
    if (-not $end.StartsWith('#ready')) { Stop-AAGameGone }
    Write-Host "The game stands still until you act:  hands.ps1 -Session $Session -Do ""W 1.5; mouse 300 0""   (all there is: hands.ps1 -Help)"
    exit 0
}

# -Do
if ($TimeoutSec -eq 0) { $TimeoutSec = 100 }
if (-not (Get-AANamedProcess $guardFile)) { Stop-AAGameGone }

# A call during the start waits for the first picture. Cap: 10 minutes.
$watch = [System.Diagnostics.Stopwatch]::StartNew()
while ((Get-AASharedText $readyFile) -notmatch '(?m)^#') {
    if (-not (Get-AANamedProcess $guardFile)) { Stop-AAGameGone }
    if ($watch.Elapsed.TotalSeconds -gt 600) { Stop-AAHarness "session $Session has not come up after 10 minutes (log: $gameLog)" }
    Start-Sleep -Milliseconds 200
}

$number = 1
while (Test-Path (Join-Path $folder "do-$number.txt")) { $number++ }
Set-AAWholeFile (Join-Path $folder "do-$number.txt") ("cap=$TimeoutSec`n" + $Do)
# The game keeps the time itself; the leeway is for the last picture.
$end = Wait-AAAnswer -Path (Join-Path $folder "answer-$number.txt") -Seconds ($TimeoutSec + 60)
if ($end -eq '#done')    { exit 0 }
if ($end -eq '#cut')     { exit 2 }
if ($end -eq '#refused') { exit 1 }
if ($end -eq '') { Stop-AAHarness "no answer after $($TimeoutSec + 60) s: the game hangs. End it with: hands.ps1 -Stop -Session $Session (log: $gameLog)" }
# The game has ended in the middle of it. Its guard is about to write down how.
for ($i = 0; $i -lt 100 -and -not (Test-Path $endFile); $i++) { Start-Sleep -Milliseconds 100 }
Stop-AAGameGone
