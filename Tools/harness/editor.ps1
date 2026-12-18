# Launches the Unreal editor for this worktree with its own MCP port, and waits until MCP answers.
#   editor.ps1 -Port 8001              visible editor (only when Shane asks for one)
#   editor.ps1 -Port 8001 -Headless    no window: renders offscreen, stops itself after -MaxMinutes
#   editor.ps1 -Port 8001 -AllTools    tools/list returns every tool, not the 4 tool-search meta-tools
#   editor.ps1 -Port 8001 -Stop        stops the editor this script started on that port (by PID)
# Ports: worktree a = 8001, b = 8002, c = 8003. Never 8000.
# The script returns once MCP is up; the editor keeps running. Log: Tools/harness/out/editor-<port>.log.
param(
    [Parameter(Mandatory = $true)][ValidateRange(1024, 65535)][int]$Port,
    [switch]$Headless,
    [switch]$Stop,
    [switch]$AllTools,
    [ValidateRange(1, 1440)][int]$MaxMinutes = 60,
    [ValidateRange(10, 1800)][int]$WaitSec = 300
)

. "$PSScriptRoot\_common.ps1"

$pidFile = Join-Path $AAOutDir "editor-$Port.pid"
$log     = Join-Path $AAOutDir "editor-$Port.log"
$url     = "http://127.0.0.1:$Port/mcp"

function Test-AAPort {
    param([int]$PortNumber)
    $client = New-Object System.Net.Sockets.TcpClient
    try {
        $async = $client.BeginConnect('127.0.0.1', $PortNumber, $null, $null)
        if (-not $async.AsyncWaitHandle.WaitOne(1000)) { return $false }
        $client.EndConnect($async)
        return $true
    } catch { return $false } finally { $client.Close() }
}

# The editor this script started on this port, or $null if it is gone.
function Get-AAStartedEditor {
    if (-not (Test-Path $pidFile)) { return $null }
    $saved = Get-Content -Raw $pidFile | ConvertFrom-Json
    $proc = Get-Process -Id ([int]$saved.pid) -ErrorAction SilentlyContinue
    if ($proc -and $proc.ProcessName -like 'UnrealEditor*' -and $proc.StartTime.Ticks -eq [int64]$saved.startTicks) { return $proc }
    return $null
}

# Stops the editor this script started, and its watchdog, by PID. Removes the pid file.
function Stop-AAStartedEditor {
    $proc = Get-AAStartedEditor
    if ($proc) {
        Stop-AAProcessTree -RootId $proc.Id
        $null = $proc.WaitForExit(30000)
    }
    if (Test-Path $pidFile) {
        $saved = Get-Content -Raw $pidFile | ConvertFrom-Json
        if ($saved.watchdogPid) {
            $dog = Get-Process -Id ([int]$saved.watchdogPid) -ErrorAction SilentlyContinue
            if ($dog -and $dog.ProcessName -eq 'powershell' -and $dog.StartTime.Ticks -eq [int64]$saved.watchdogStartTicks) {
                Stop-Process -Id $dog.Id -Force -ErrorAction SilentlyContinue
            }
        }
        Remove-Item -Force $pidFile
    }
}

if ($Stop) {
    $proc = Get-AAStartedEditor
    if ($proc) {
        Write-Host "Stopping editor PID $($proc.Id) (port $Port). Unsaved work in it is lost."
    } else {
        Write-Host "No editor started by this script is running on port $Port."
    }
    Stop-AAStartedEditor
    exit 0
}

if ($Port -eq 8000) { Stop-AAHarness 'port 8000 is the engine default and is not used here; use 8001 (a), 8002 (b) or 8003 (c)' }
if (Get-AAStartedEditor) { Stop-AAHarness "an editor started by this script is already running on port $Port (stop it with -Stop)" }
if (Test-AAPort -PortNumber $Port) { Stop-AAHarness "port $Port is already in use by another program" }

$editor = Get-AAEditorExe
$arguments = '"' + $AAProjectFile + '" -ModelContextProtocolStartServer -ModelContextProtocolPort=' + $Port +
    ' -abslog="' + $log + '"'

if ($AllTools) {
    # Per-run override of the plugin's per-user "tool search" setting; nothing is written to disk.
    $arguments += ' -ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bEnableToolSearch=False'
}

if ($Headless) {
    $arguments += ' -RenderOffScreen -unattended -nosplash -nosound'
    $proc = Start-Process -FilePath $editor -ArgumentList $arguments -WindowStyle Hidden -PassThru
} else {
    $proc = Start-Process -FilePath $editor -ArgumentList $arguments -PassThru
}
$null = $proc.Handle
$startTicks = $proc.StartTime.Ticks
$saved = @{ pid = $proc.Id; startTicks = $startTicks; port = $Port; headless = [bool]$Headless; watchdogPid = 0; watchdogStartTicks = 0 }
Write-Host "Started editor PID $($proc.Id) on MCP port $Port$(if ($Headless) { ' (headless)' })."

if ($Headless) {
    # Time cap for a headless editor: a hidden watchdog stops this exact process (PID and start time) later.
    $seconds = $MaxMinutes * 60
    $watchdog = "Start-Sleep -Seconds $seconds; " +
        "`$p = Get-Process -Id $($proc.Id) -ErrorAction SilentlyContinue; " +
        "if (`$p -and `$p.StartTime.Ticks -eq $startTicks) { Stop-Process -Id $($proc.Id) -Force }"
    $dog = Start-Process -FilePath 'powershell.exe' -WindowStyle Hidden -PassThru `
        -ArgumentList ('-NoProfile -NonInteractive -Command "' + $watchdog + '"')
    $saved.watchdogPid = $dog.Id
    $saved.watchdogStartTicks = $dog.StartTime.Ticks
    Write-Host "It will be stopped automatically after $MaxMinutes minutes."
}
Set-Content -Path $pidFile -Encoding ASCII -Value (ConvertTo-Json $saved)

$watch = [System.Diagnostics.Stopwatch]::StartNew()
while ($true) {
    if ($proc.HasExited) {
        Stop-AAStartedEditor
        Stop-AAHarness "the editor exited with $($proc.ExitCode) before MCP came up (log: $log)"
    }
    if (Test-AAPort -PortNumber $Port) { break }
    if ($watch.Elapsed.TotalSeconds -ge $WaitSec) {
        if ($Headless) {
            Stop-AAStartedEditor
            Stop-AAHarness "MCP did not answer on port $Port within $WaitSec s; the headless editor was stopped (log: $log)"
        }
        Stop-AAHarness "MCP did not answer on port $Port within $WaitSec s; the editor is still running (log: $log)"
    }
    Start-Sleep -Milliseconds 1000
}

Write-Host "MCP is up after $([math]::Round($watch.Elapsed.TotalSeconds, 1)) s: $url"
Write-Host "Check it with: mcp-check.ps1 -Port $Port"
exit 0
