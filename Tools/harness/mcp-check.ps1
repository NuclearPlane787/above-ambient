# Checks the editor's MCP server: sends initialize and tools/list, prints the tool count and names.
#   mcp-check.ps1 -Port 8001
# Needs an editor started with editor.ps1 on that port. Result: Tools/harness/out/mcp-<port>.json.
# With the engine's default "tool search" mode, tools/list returns 4 meta-tools and the real tools
# are grouped in toolsets, so the toolset names are listed too.
# Exit code 0 only if both requests succeeded.
param(
    [Parameter(Mandatory = $true)][ValidateRange(1024, 65535)][int]$Port,
    [ValidateRange(1, 200)][int]$Show = 20,
    [ValidateRange(1, 300)][int]$RequestTimeoutSec = 30
)

. "$PSScriptRoot\_common.ps1"

$url = "http://127.0.0.1:$Port/mcp"
$protocol = '2025-11-25'
$session = $null

# One JSON-RPC POST. Returns the parsed reply, or $null for a notification (HTTP 202, no body).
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
        # Server-sent events: the reply is the last "data:" payload.
        $data = @($text -split "`n" | Where-Object { $_ -like 'data:*' } | ForEach-Object { $_.Substring(5).Trim() })
        if ($data.Count -eq 0) { throw 'empty event stream' }
        $text = $data[-1]
    }
    $reply = $text | ConvertFrom-Json
    if ($reply.PSObject.Properties.Name -contains 'error') {
        throw "MCP error $($reply.error.code): $($reply.error.message)"
    }
    return $reply
}

try {
    $init = Invoke-AAMcp @{ jsonrpc = '2.0'; id = 1; method = 'initialize'; params = @{
        protocolVersion = $protocol; capabilities = @{}; clientInfo = @{ name = 'aa-harness'; version = '1' } } }
    if (-not $init.result.serverInfo) { throw 'initialize returned no serverInfo' }
    $null = Invoke-AAMcp @{ jsonrpc = '2.0'; method = 'notifications/initialized' }

    # tools/list, following nextCursor for at most 50 pages.
    $tools = @()
    $cursor = $null
    for ($page = 0; $page -lt 50; $page++) {
        $params = @{}
        if ($cursor) { $params.cursor = $cursor }
        $list = Invoke-AAMcp @{ jsonrpc = '2.0'; id = 2 + $page; method = 'tools/list'; params = $params }
        $tools += @($list.result.tools | ForEach-Object { [string]$_.name })
        $cursor = $null
        if ($list.result.PSObject.Properties.Name -contains 'nextCursor') { $cursor = $list.result.nextCursor }
        if (-not $cursor) { break }
    }

    $toolsets = @()
    if ($tools -contains 'list_toolsets') {
        $reply = Invoke-AAMcp @{ jsonrpc = '2.0'; id = 100; method = 'tools/call'; params = @{ name = 'list_toolsets'; arguments = @{} } }
        $text = (@($reply.result.content | Where-Object { $_.type -eq 'text' } | ForEach-Object { $_.text })) -join "`n"
        $toolsets = @([regex]::Matches($text, '(?m)^- ([A-Za-z0-9_.]+):') | ForEach-Object { $_.Groups[1].Value } | Sort-Object)
    }
} catch {
    Stop-AAHarness "MCP check failed at ${url}: $($_.Exception.Message)"
}

$server = $init.result.serverInfo
Write-Host "MCP server: $($server.name) $($server.version) at $url (protocol $($init.result.protocolVersion))"
Write-Host "tools/list: $($tools.Count) tools"
foreach ($name in ($tools | Select-Object -First $Show)) { Write-Host "  $name" }
if ($toolsets.Count -gt 0) {
    Write-Host "list_toolsets: $($toolsets.Count) toolsets; first $([math]::Min($Show, $toolsets.Count)):"
    foreach ($name in ($toolsets | Select-Object -First $Show)) { Write-Host "  $name" }
}

$outFile = Join-Path $AAOutDir "mcp-$Port.json"
$result = [ordered]@{
    url             = $url
    server          = "$($server.name) $($server.version)"
    protocolVersion = [string]$init.result.protocolVersion
    toolCount       = $tools.Count
    tools           = $tools
    toolsetCount    = $toolsets.Count
    toolsets        = $toolsets
}
[System.IO.File]::WriteAllText($outFile, (ConvertTo-Json $result -Depth 5))
Write-Host "Wrote $outFile"

if ($tools.Count -lt 1) { Stop-AAHarness 'tools/list returned no tools' }
Write-Host "MCP OK"
exit 0
