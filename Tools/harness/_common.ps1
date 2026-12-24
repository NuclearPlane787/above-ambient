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
# An Unreal run takes one of the slots above.
# $Arguments is one string; quote paths inside it yourself.
# Returns an object with ExitCode, TimedOut and Seconds.
function Invoke-AAProcess {
    param(
        [Parameter(Mandatory = $true)][string]$FilePath,
        [string]$Arguments = '',
        [Parameter(Mandatory = $true)][string]$LogFile,
        [Parameter(Mandatory = $true)][int]$TimeoutSec,
        [switch]$Echo
    )

    $slot = -1
    if ([System.IO.Path]::GetFileName($FilePath) -like 'UnrealEditor*') { $slot = Wait-AAEditorSlot }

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
    }
}

# The usual switches for a headless editor run: no window, no dialogs, no sound.
$AAHeadlessArgs = '-unattended -nullrhi -nosplash -nopause -nosound'
