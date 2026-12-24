# Shared helpers for the harness scripts. Dot-source it: . "$PSScriptRoot\_common.ps1"
# Windows PowerShell 5.1 compatible. Keep this file ASCII only.

Set-StrictMode -Version 2
$ErrorActionPreference = 'Stop'

$AAHarnessDir  = $PSScriptRoot
# AA_REPO_ROOT makes these scripts work on another checkout of this project than their own.
$AARepoRoot    = if ($env:AA_REPO_ROOT) { (Resolve-Path $env:AA_REPO_ROOT).Path } else { (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path }
$AAOutDir      = Join-Path $AARepoRoot 'Tools\harness\out'
$AAProjectFile = Join-Path $AARepoRoot 'AboveAmbient.uproject'

if (-not (Test-Path $AAOutDir)) { New-Item -ItemType Directory -Path $AAOutDir | Out-Null }

function Stop-AAHarness {
    param([string]$Message, [int]$Code = 1)
    Write-Host "FAIL: $Message"
    exit $Code
}

# Finds the engine named by EngineAssociation in the .uproject. Never assumes a path:
# set AA_UE_ROOT to override.
function Get-AAEngineRoot {
    $assoc = (Get-Content -Raw $AAProjectFile | ConvertFrom-Json).EngineAssociation
    $candidates = @()

    if ($env:AA_UE_ROOT) { $candidates += $env:AA_UE_ROOT }

    foreach ($key in @("HKLM:\SOFTWARE\EpicGames\Unreal Engine\$assoc",
                       "HKLM:\SOFTWARE\WOW6432Node\EpicGames\Unreal Engine\$assoc")) {
        $prop = Get-ItemProperty -Path $key -Name InstalledDirectory -ErrorAction SilentlyContinue
        if ($prop) { $candidates += $prop.InstalledDirectory }
    }

    $launcherDat = Join-Path $env:ProgramData 'Epic\UnrealEngineLauncher\LauncherInstalled.dat'
    if (Test-Path $launcherDat) {
        try {
            $installed = (Get-Content -Raw $launcherDat | ConvertFrom-Json).InstallationList
            foreach ($entry in $installed) {
                if ($entry.AppName -eq "UE_$assoc") { $candidates += $entry.InstallLocation }
            }
        } catch { }
    }

    $builds = Get-ItemProperty -Path 'HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue
    if ($builds -and ($builds.PSObject.Properties.Name -contains $assoc)) { $candidates += $builds.$assoc }

    $candidates += (Join-Path $env:ProgramFiles "Epic Games\UE_$assoc")

    foreach ($candidate in $candidates) {
        if (-not $candidate) { continue }
        $root = $candidate.Replace('/', '\').TrimEnd('\')
        if (Test-Path (Join-Path $root 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe')) { return $root }
    }
    Stop-AAHarness "Unreal Engine $assoc not found. Looked in: $($candidates -join '; '). Set AA_UE_ROOT to the engine folder."
}

function Get-AAEditorCmd { Join-Path (Get-AAEngineRoot) 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe' }
function Get-AAEditorExe { Join-Path (Get-AAEngineRoot) 'Engine\Binaries\Win64\UnrealEditor.exe' }

# PIDs of a process and everything it started. zenserver and UnrealTraceServer are left out:
# they are shared services that other editors on this PC may be using.
function Get-AAProcessTree {
    param([int]$RootId)
    $all = Get-CimInstance Win32_Process -Property ProcessId, ParentProcessId, Name
    $result = New-Object System.Collections.Generic.List[int]
    $queue = New-Object System.Collections.Generic.Queue[int]
    $queue.Enqueue($RootId)
    while ($queue.Count -gt 0) {
        $current = $queue.Dequeue()
        if ($result.Contains($current)) { continue }
        $result.Add($current)
        foreach ($proc in $all) {
            if ($proc.ParentProcessId -eq $current -and $proc.ProcessId -ne $current) {
                if ($proc.Name -match '^(zenserver|UnrealTraceServer)') { continue }
                $queue.Enqueue([int]$proc.ProcessId)
            }
        }
    }
    return $result
}

# Stops a process this harness started, and its children, by PID only.
function Stop-AAProcessTree {
    param([int]$RootId)
    $ids = Get-AAProcessTree -RootId $RootId
    foreach ($id in $ids) {
        Stop-Process -Id $id -Force -ErrorAction SilentlyContinue
    }
}

# At most this many Unreal processes run at once on this PC, over all worktrees and scripts, so that
# several agents testing at the same time cannot overload it. A script that finds no free slot waits.
# A slot is a named mutex: Windows frees it by itself if the script that holds it dies.
$AAEditorSlots = 6
# A session of hands.ps1 stands still most of the time: whoever plays may ask for a few more places (12 at most).
if ($env:AA_EDITOR_SLOTS -match '^\d{1,2}$') { $AAEditorSlots = [Math]::Min([Math]::Max([int]$env:AA_EDITOR_SLOTS, 1), 12) }
$AAHeldSlots   = @{}

# Takes a free slot and returns its number, or -1 if all are taken.
function Enter-AAEditorSlot {
    for ($i = 0; $i -lt $AAEditorSlots; $i++) {
        if ($AAHeldSlots.ContainsKey($i)) { continue }   # a mutex would let its own holder in twice
        $mutex = New-Object System.Threading.Mutex($false, "Local\AAHarnessEditorSlot$i")
        $got = $false
        try { $got = $mutex.WaitOne(0) } catch [System.Threading.AbandonedMutexException] { $got = $true }
        if ($got) { $AAHeldSlots[$i] = $mutex; return $i }
        $mutex.Dispose()
    }
    return -1
}

function Exit-AAEditorSlot {
    param([int]$Slot)
    if (-not $AAHeldSlots.ContainsKey($Slot)) { return }
    $AAHeldSlots[$Slot].ReleaseMutex()
    $AAHeldSlots[$Slot].Dispose()
    $AAHeldSlots.Remove($Slot)
}

# Waits up to 20 minutes for a slot. The wait does not count towards a run's own time cap.
function Wait-AAEditorSlot {
    $watch = [System.Diagnostics.Stopwatch]::StartNew()
    $told = $false
    while ($true) {
        $slot = Enter-AAEditorSlot
        if ($slot -ge 0) { return $slot }
        if (-not $told) { Write-Host "Waiting: $AAEditorSlots Unreal runs of the harness are going on already."; $told = $true }
        if ($watch.Elapsed.TotalSeconds -gt 1200) { Stop-AAHarness 'no free slot for an Unreal run after 20 minutes' }
        Start-Sleep -Milliseconds 500
    }
}

# Removes the log of the previous run. A helper process of that run (the crash-report monitor) can
# hold it open for a few seconds after the run has ended, so this is retried for up to 30 s.
function Remove-AAOldLog {
    param([string]$LogFile)
    for ($attempt = 0; (Test-Path $LogFile) -and $attempt -lt 60; $attempt++) {
        try { Remove-Item -Force $LogFile -ErrorAction Stop } catch { Start-Sleep -Milliseconds 500 }
    }
    if (Test-Path $LogFile) { Stop-AAHarness "cannot replace $LogFile; another process still has it open" }
}

# Starts a program hidden, with stdout and stderr in $LogFile, and returns its process at once.
function Start-AAProcess {
    param([string]$FilePath, [string]$Arguments, [string]$LogFile)
    Remove-AAOldLog $LogFile
    $inner = '"' + $FilePath + '" ' + $Arguments + ' > "' + $LogFile + '" 2>&1'
    $proc = Start-Process -FilePath $env:ComSpec -ArgumentList ('/d /s /c "' + $inner + '"') -WindowStyle Hidden -PassThru
    $null = $proc.Handle   # keeps the handle so ExitCode is readable after exit
    return $proc
}

# Runs a program hidden, with stdout and stderr in $LogFile, and kills it (by PID) after $TimeoutSec.
# An Unreal run takes one of the slots above: the editor, and with -UnrealRun also a program whose name does
# not say it (the packaged game, or a tool that starts the editor).
# $Arguments is one string; quote paths inside it yourself.
# Returns an object with ExitCode, TimedOut, Seconds and Started (UTC, after the wait for a slot).
function Invoke-AAProcess {
    param(
        [Parameter(Mandatory = $true)][string]$FilePath,
        [string]$Arguments = '',
        [Parameter(Mandatory = $true)][string]$LogFile,
        [Parameter(Mandatory = $true)][int]$TimeoutSec,
        [switch]$Echo,
        [switch]$UnrealRun
    )

    $slot = -1
    if ($UnrealRun -or [System.IO.Path]::GetFileName($FilePath) -like 'UnrealEditor*') { $slot = Wait-AAEditorSlot }

    Remove-AAOldLog $LogFile   # it may wait a little, which is not the run's time
    $started = [System.DateTime]::UtcNow
    $watch = [System.Diagnostics.Stopwatch]::StartNew()
    $proc = Start-AAProcess -FilePath $FilePath -Arguments $Arguments -LogFile $LogFile

    $position = 0L
    $timedOut = $false
    while ($true) {
        $exited = $proc.WaitForExit(500)

        if ($Echo -and (Test-Path $LogFile)) {
            try {
                $stream = New-Object System.IO.FileStream($LogFile, [System.IO.FileMode]::Open,
                    [System.IO.FileAccess]::Read, [System.IO.FileShare]::ReadWrite)
                try {
                    if ($stream.Length -gt $position) {
                        $null = $stream.Seek($position, [System.IO.SeekOrigin]::Begin)
                        $reader = New-Object System.IO.StreamReader($stream)
                        $text = $reader.ReadToEnd()
                        $position = $stream.Position
                        if ($text) { [Console]::Out.Write($text) }
                    }
                } finally { $stream.Dispose() }
            } catch { }
        }

        if ($exited) { break }
        if ($watch.Elapsed.TotalSeconds -ge $TimeoutSec) {
            $timedOut = $true
            Stop-AAProcessTree -RootId $proc.Id
            $null = $proc.WaitForExit(10000)
            break
        }
    }
    $watch.Stop()
    if ($slot -ge 0) { Exit-AAEditorSlot $slot }

    $exitCode = -1
    if (-not $timedOut) { $exitCode = $proc.ExitCode }
    return [pscustomobject]@{
        ExitCode = $exitCode
        TimedOut = $timedOut
        Seconds  = [math]::Round($watch.Elapsed.TotalSeconds, 1)
        Started  = $started
    }
}

# The usual switches for a headless editor run: no window, no dialogs, no sound.
$AAHeadlessArgs = '-unattended -nullrhi -nosplash -nopause -nosound'

# ---- The packaged game (package.ps1) ----

$AAPackageDir      = Join-Path $AARepoRoot 'Saved\Package'        # the game that people start: AboveAmbient.exe
$AAPackageNextDir  = Join-Path $AARepoRoot 'Saved\PackageNext'    # where package.ps1 makes the next one
$AAPackageLockFile = Join-Path $AARepoRoot 'Saved\Package.lock'

# Guards both folders. package.ps1 holds the lock alone (-Alone); harness runs of the packaged game share it.
# So no package is replaced under a run, and no run starts on a half-made one. The lock is an open file:
# Windows gives it back by itself if its holder dies. Returns the open file, or $null if it is taken; keep it
# in a variable and Dispose it, or let the script end.
function Enter-AAPackageLock {
    param([switch]$Alone)
    $folder = Split-Path -Parent $AAPackageLockFile
    if (-not (Test-Path $folder)) { New-Item -ItemType Directory -Path $folder -Force | Out-Null }
    try {
        if (-not $Alone) {
            if (-not (Test-Path $AAPackageLockFile)) { [System.IO.File]::Open($AAPackageLockFile, 'OpenOrCreate', 'ReadWrite', 'Read').Dispose() }
            return [System.IO.File]::Open($AAPackageLockFile, 'Open', 'Read', 'Read')
        }
        $file = [System.IO.File]::Open($AAPackageLockFile, 'OpenOrCreate', 'ReadWrite', 'Read')
        $text = [System.Text.Encoding]::ASCII.GetBytes("process $PID, since $(Get-Date -Format 'HH:mm:ss')")
        $file.SetLength(0)
        $file.Write($text, 0, $text.Length)
        $file.Flush()
        return $file
    } catch [System.IO.IOException] { return $null }
}

# Who has the lock, for a message.
function Get-AAPackageLockHolder {
    $shared = Enter-AAPackageLock
    if ($shared) { $shared.Dispose(); return 'the harness is running the packaged game (window-check.ps1, or another check with -Exe)' }
    try {
        $file = [System.IO.File]::Open($AAPackageLockFile, 'Open', 'Read', 'ReadWrite')
        try { $text = (New-Object System.IO.StreamReader($file)).ReadToEnd() } finally { $file.Dispose() }
    } catch { $text = 'it has just ended' }
    return "another package.ps1 is at work here ($text)"
}

# For a harness run of a packaged game: takes the lock together with other such runs, or stops if package.ps1 is
# at work. Keep the result in a variable. package.ps1 itself holds the lock for the runs that it starts.
function Enter-AAPackageRun {
    param([string]$Exe)
    if ($env:AA_PACKAGE_LOCK -eq $AARepoRoot -or -not $Exe.StartsWith($AAPackageDir + '\', [System.StringComparison]::OrdinalIgnoreCase)) { return $null }
    $shared = Enter-AAPackageLock
    if (-not $shared) { Stop-AAHarness "$(Get-AAPackageLockHolder). Wait until it has finished." }
    return $shared
}

# The games that run from a folder, no matter who started them.
function Get-AAGamesRunningFrom {
    param([string[]]$Folders)
    $games = @(Get-CimInstance Win32_Process -Filter "Name LIKE 'AboveAmbient%'" -Property ProcessId, Name, ExecutablePath)
    foreach ($folder in $Folders) {
        $prefix = [System.IO.Path]::GetFullPath($folder).TrimEnd('\') + '\'
        $games | Where-Object { $_.ExecutablePath -and $_.ExecutablePath.StartsWith($prefix, [System.StringComparison]::OrdinalIgnoreCase) }
    }
}

# What the log of a packaged game says about things that are broken or not there: errors of any kind, files and
# assets that did not load, default materials, warnings of the game's own code. One line each, without repeats.
# The search is wide on purpose, so these harmless lines of the engine are left out by name: tools of other
# makers that it looks for on every PC, a list of profiler commands, a file of prepared pipeline states that this
# project does not make, the second look into the shader library, and the settings of devices that are no PC.
function Get-AAGameLogProblems {
    param([string]$LogFile)
    $bad = ': (Error|Fatal): |Fatal error|Assertion failed|Ensure condition failed|Unhandled Exception|LogAboveAmbient: Warning' +
        '|default material will be used|failed to (load|find|open|read|compile)|SkipPackage|uncooked' +
        '|(could not|couldn.t|cannot|can.t|unable to) (be )?(find|found|load|open|read)|does not exist|not found|missing'
    $harmless = '(aqProf|VtuneApi|VtuneApi32e|WinPixGpuCapturer)\.dll|LogToolsetRegistry: |LogDeviceProfileManager: Display: ' +
        '|FPipelineCacheFile: .*\.stable\.upipelinecache|FShaderMaterializationTableRegistry: |Tried to open again shader library'
    if (-not (Test-Path $LogFile)) { return 'the game wrote no log' }
    Get-Content $LogFile | Where-Object { $_ -match $bad -and $_ -notmatch $harmless } |
        ForEach-Object { $_ -replace '^\[[^\]]*\]\[[^\]]*\]', '' } | Select-Object -Unique
}
