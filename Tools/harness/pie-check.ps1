# Checks "press Play in the editor": starts a headless editor (no window) on the given MCP port,
# starts and stops Play-in-editor through the editor's own MCP tools, and reads the log.
#   pie-check.ps1 -Port 8002                      two sessions of 10 s each on the startup map
#   pie-check.ps1 -Port 8002 -Sessions 3 -Seconds 30
# Ports: worktree a = 8001, b = 8002, c = 8003. It refuses to run if something already answers on
# the port, so it never touches an editor it did not start. Nobody is at the keys during the
# sessions; for keys see input-check.ps1.
# Exit code 0 only if every session started, was still running after -Seconds, stopped, and the
# editor log has no error, ensure or assertion line from the first start to the last stop.
# Warnings in that stretch are printed and do not fail the check.
# Caps: -Sessions sessions, -Seconds each; the editor stops itself after -MaxMinutes.
param(
    [Parameter(Mandatory = $true)][ValidateRange(1024, 65535)][int]$Port,
    [ValidateRange(1, 5)][int]$Sessions = 2,
    [ValidateRange(2, 300)][int]$Seconds = 10,
    [ValidateRange(2, 60)][int]$MaxMinutes = 15,
    [ValidateRange(5, 300)][int]$RequestTimeoutSec = 60
)

. "$PSScriptRoot\_common.ps1"

$url      = "http://127.0.0.1:$Port/mcp"
$log      = Join-Path $AAOutDir "editor-$Port.log"
$editor   = Join-Path $AAHarnessDir 'editor.ps1'
$protocol = '2025-11-25'
$toolset  = 'EditorToolset.EditorAppToolset'
$script:session = $null

# Something already on the port: an editor this script did not start. Leave it alone.
$probe = New-Object System.Net.Sockets.TcpClient
try {
    $async = $probe.BeginConnect('127.0.0.1', $Port, $null, $null)
    if ($async.AsyncWaitHandle.WaitOne(1000)) {
        try { $probe.EndConnect($async); $busy = $true } catch { $busy = $false }
    } else { $busy = $false }
} catch { $busy = $false } finally { $probe.Close() }
if ($busy) { Stop-AAHarness "something already answers on port $Port; stop it first (editor.ps1 -Port $Port -Stop) or use the port of your own worktree" }

# One JSON-RPC POST to the editor's MCP server. Returns the parsed reply, or $null for a notification.
function Invoke-AAMcp {
    param([hashtable]$Message)
    $request = [System.Net.HttpWebRequest]::Create($url)
    $request.Method = 'POST'
    $request.ContentType = 'application/json'
    $request.Accept = 'application/json, text/event-stream'
    $request.Timeout = $RequestTimeoutSec * 1000
    $request.ReadWriteTimeout = $RequestTimeoutSec * 1000
    $request.Proxy = $null
    if ($script:session) {
        $request.Headers.Add('Mcp-Session-Id', $script:session)
        $request.Headers.Add('MCP-Protocol-Version', $protocol)
    }
    $body = [System.Text.Encoding]::UTF8.GetBytes((ConvertTo-Json $Message -Depth 10 -Compress))
    $request.ContentLength = $body.Length
    $stream = $request.GetRequestStream()
    $stream.Write($body, 0, $body.Length)
    $stream.Close()
    $response = $request.GetResponse()
    try {
        $sessionHeader = $response.Headers['Mcp-Session-Id']
        if ($sessionHeader) { $script:session = $sessionHeader }
        $reader = New-Object System.IO.StreamReader($response.GetResponseStream(), [System.Text.Encoding]::UTF8)
        $text = $reader.ReadToEnd()
        $contentType = [string]$response.ContentType
    } finally { $response.Close() }
    if (-not $text.Trim()) { return $null }
    if ($contentType -like 'text/event-stream*') {
        $data = @($text -split "`n" | Where-Object { $_ -like 'data:*' } | ForEach-Object { $_.Substring(5).Trim() })
        if ($data.Count -eq 0) { throw 'empty event stream' }
        $text = $data[-1]
    }
    $reply = $text | ConvertFrom-Json
    if ($reply.PSObject.Properties.Name -contains 'error') { throw "MCP error $($reply.error.code): $($reply.error.message)" }
    return $reply
}

# Calls one tool of the editor's app toolset and returns its text result. Throws if the tool reports an error.
$script:requestId = 10
function Invoke-AAEditorTool {
    param([string]$Name, [hashtable]$Arguments = @{})
    $script:requestId++
    $reply = Invoke-AAMcp @{ jsonrpc = '2.0'; id = $script:requestId; method = 'tools/call'; params = @{
        name = 'call_tool'; arguments = @{ toolset_name = $toolset; tool_name = $Name; arguments = $Arguments } } }
    $text = (@($reply.result.content | Where-Object { $_.type -eq 'text' } | ForEach-Object { $_.text })) -join "`n"
    if ($reply.result.PSObject.Properties.Name -contains 'isError' -and $reply.result.isError) { throw "$Name failed: $text" }
    return $text
}
function Test-AAPieRunning {
    return ((Invoke-AAEditorTool 'IsPIERunning') | ConvertFrom-Json).returnValue -eq $true
}

Write-Host "Starting a headless editor on port $Port..."
& powershell.exe -NoProfile -ExecutionPolicy Bypass -File $editor -Port $Port -Headless -MaxMinutes $MaxMinutes
if ($LASTEXITCODE -ne 0) { Stop-AAHarness "the editor did not start (exit code $LASTEXITCODE)" }

$problem = $null
$firstLine = 0
try {
    $init = Invoke-AAMcp @{ jsonrpc = '2.0'; id = 1; method = 'initialize'; params = @{
        protocolVersion = $protocol; capabilities = @{}; clientInfo = @{ name = 'aa-harness'; version = '1' } } }
    if (-not $init.result.serverInfo) { throw 'initialize returned no serverInfo' }
    $null = Invoke-AAMcp @{ jsonrpc = '2.0'; method = 'notifications/initialized' }

    $firstLine = @(Get-Content $log).Count
    for ($index = 1; $index -le $Sessions; $index++) {   # count cap: -Sessions
        # Just after its start the editor is busy (loading the map, compiling shaders) and says so.
        # Count cap: 60 tries, 3 s apart.
        for ($try = 1; $try -le 60; $try++) {
            try {
                $null = Invoke-AAEditorTool 'StartPIE' @{ options = @{ warmupSeconds = 2 } }
                break
            } catch {
                if ($try -eq 60 -or $_.Exception.Message -notmatch 'slow task') { throw }
                Start-Sleep -Seconds 3
            }
        }
        if (-not (Test-AAPieRunning)) { throw "session ${index}: Play-in-editor is not running after its start" }
        Start-Sleep -Seconds $Seconds
        if (-not (Test-AAPieRunning)) { throw "session ${index}: Play-in-editor ended by itself within $Seconds s" }
        $null = Invoke-AAEditorTool 'StopPIE'
        if (Test-AAPieRunning) { throw "session ${index}: Play-in-editor is still running after its stop" }
        Write-Host "Session ${index}: started, ran $Seconds s, stopped."
    }
} catch {
    $problem = $_.Exception.Message
} finally {
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $editor -Port $Port -Stop | Out-Host
}
if ($problem) { Stop-AAHarness "$problem (log: $log)" }

# The log from the first start to the end.
$lines = @(Get-Content $log)
$stretch = @()
if ($lines.Count -gt $firstLine) { $stretch = @($lines[$firstLine..($lines.Count - 1)]) }
$errors   = @($stretch | Where-Object { $_ -match 'Error:|Ensure condition failed|Assertion failed|Fatal error|Unhandled Exception' })
$warnings = @($stretch | Where-Object { $_ -match 'Warning:' })
$maps     = @($stretch | Where-Object { $_ -match 'Bringing World .* up for play' })
Write-Host "Log from the first start on: $($stretch.Count) lines, $($maps.Count) world(s) brought up for play, $($errors.Count) error line(s), $($warnings.Count) warning line(s)."
foreach ($line in ($warnings | Select-Object -First 20)) { Write-Host "  warning: $line" }
foreach ($line in ($errors | Select-Object -First 20)) { Write-Host "  error: $line" }
if ($maps.Count -ne $Sessions) { Stop-AAHarness "expected $Sessions world(s) brought up for play, the log shows $($maps.Count) (log: $log)" }
if ($errors.Count -gt 0) { Stop-AAHarness "$($errors.Count) error line(s) during Play-in-editor (log: $log)" }
Write-Host "PIE OK"
exit 0
