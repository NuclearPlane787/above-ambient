# Rebuilds every machine from its code: builds, checks, exports. With -Unreal it also brings them into Unreal and builds the map.
#   build.ps1                                everything in machines/ and drafts/, checked and exported
#   build.ps1 -Unreal                        and into Unreal: from a clean checkout to the finished map with one command
#   build.ps1 -Names crusher,belts -Shots front,back,near,cold,night
#   build.ps1 -Drafts                        only the drafts in drafts/, which never go into Unreal
# Three Blenders at once at most (make.py makes further ones wait). Time cap: -TimeoutSec for all of it; what is still running then is stopped by its process id.
# Exit code 0 only if every machine passes. Blender is looked for in $env:AA_BLENDER, then in Program Files.
param(
    [string[]]$Names, [string]$Shots = '', [ValidateSet('A', 'B', 'C', 'D')][string]$Style = 'C', [switch]$Drafts, [switch]$Unreal, [ValidateSet('rows', 'field', 'line')][string]$Layout = 'rows',
    [ValidateRange(60, 7200)][int]$TimeoutSec = 2400
)
$ErrorActionPreference = 'Stop'; $here = $PSScriptRoot; $clock = [Diagnostics.Stopwatch]::StartNew()
$blender = @($env:AA_BLENDER) + @(Get-ChildItem 'C:\Program Files\Blender Foundation\*\blender.exe' -ErrorAction SilentlyContinue | Sort-Object FullName -Descending | ForEach-Object { $_.FullName }) | Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
if (-not $blender) { Write-Host 'FAIL: no Blender. Install 5.2 LTS (winget install BlenderFoundation.Blender.LTS.5.2) or set AA_BLENDER to blender.exe'; exit 2 }
$all = @(foreach ($folder in $(if ($Drafts) { 'drafts' } else { 'machines', 'drafts' })) { Get-ChildItem (Join-Path $here $folder) -Filter *.py -ErrorAction SilentlyContinue | Where-Object { $_.BaseName -notin '__init__', 'kit_parts', 'kit_heavy' } | Sort-Object Name | ForEach-Object { "$folder.$($_.BaseName)" } })
$Names = @($Names | Where-Object { $_ } | ForEach-Object { $_ -split ',' })
$unknown = @($Names | Where-Object { $n = $_; -not ($all | Where-Object { $_ -like "*.$n" }) }); if ($unknown) { Write-Host "FAIL: no file for $($unknown -join ', ')"; exit 2 }
if ($Names) { $all = @($all | Where-Object { $_.Split('.')[1] -in $Names }) }
$logs = Join-Path $here 'out\log'; if (-not (Test-Path $logs)) { New-Item -ItemType Directory -Path $logs -Force | Out-Null }
$what = @($Shots -split ',' | Where-Object { $_ }) + 'export' -join ','; $waiting = New-Object Collections.Queue (, $all); $running = @(); $bad = @(); $done = 0
try {
    while ($waiting.Count -or $running.Count) {
        while ($waiting.Count -and $running.Count -lt 3) {
            $file = $waiting.Dequeue(); $n = $file.Split('.')[1]; $log = Join-Path $logs "$n.log"
            $p = Start-Process -FilePath $blender -ArgumentList "-b --python-exit-code 1 -P make.py -- $file $what $Style" -WorkingDirectory $here -RedirectStandardOutput $log -RedirectStandardError "$log.err" -WindowStyle Hidden -PassThru; $null = $p.Handle      # reading Handle keeps the exit code
            $running += @{ name = $n; process = $p; log = $log }
        }
        Start-Sleep -Milliseconds 300
        foreach ($r in @($running | Where-Object { $_.process.HasExited })) {
            $done++; $text = Get-Content $r.log -ErrorAction SilentlyContinue; $text | Where-Object { $_ -match 'PASSES|FAILS|^  - |Error:|time cap' } | ForEach-Object { Write-Host $_ }
            if ($r.process.ExitCode) { $bad += $r.name; if (-not ($text -match 'FAILS')) { Write-Host "$($r.name): exit code $($r.process.ExitCode), see $($r.log)" } }
        }
        $running = @($running | Where-Object { -not $_.process.HasExited })
        if ($clock.Elapsed.TotalSeconds -gt $TimeoutSec) { Write-Host "FAIL: stopped after $TimeoutSec s; still running: $(@($running | ForEach-Object { $_.name }) -join ', '); not begun: $($waiting.Count)"; exit 3 }
    }
} finally { foreach ($r in $running) { if (-not $r.process.HasExited) { Stop-Process -Id $r.process.Id -Force -ErrorAction SilentlyContinue } } }      # only ones started here
Write-Host "$done files built in $([int]$clock.Elapsed.TotalSeconds) s"
if ($bad) { Write-Host "FAIL: $($bad -join ', ')"; exit 1 }
if ($Unreal) {
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $here '..\..\Tools\harness\build.ps1')           # the project's own code, which the map needs; seconds if it is up to date
    if ($LASTEXITCODE -ne 0) { Write-Host 'FAIL: the project does not build'; exit 1 }
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $here 'unreal\import.ps1') -Style $Style -Layout $Layout -TimeoutSec ([math]::Max(60, $TimeoutSec - [int]$clock.Elapsed.TotalSeconds))
    if ($LASTEXITCODE -ne 0) { Write-Host 'FAIL: not all of it is in Unreal'; exit 1 }
}
Write-Host "BUILD OK in $([int]$clock.Elapsed.TotalSeconds) s"; exit 0
