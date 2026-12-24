# Builds map F, "Three summits" (8 x 8 km), in Unreal: Content/Maps/World.umap and Content/Maps/World/. One command, no window.
#   build-world.ps1             gets the map's data if it isn't there, compiles the project if nobody has, builds the map
#   build-world.ps1 -Force      replaces an existing World.umap
#   build-world.ps1 -Data DIR   takes the data from another folder: the one with world.json, height.png, layers and formations
# The data is the folder world/export of github.com/NuclearPlane787/above-ambient-mockup, cloned into Saved/world/ (git ignores Saved).
# Nothing that this script makes is committed. check-world.ps1 checks the result, measure-world.ps1 measures and photographs it.
# Time cap: -TimeoutSec for all of it, 45 minutes at most. Logs and results: Tools/world/out/. Exit code 0 only if the map was saved without a problem
# and the game could show it.
# AA_WORLD_HARNESS names another harness folder than Tools/harness, to share that one's limit of Unreal runs at a time.
param(
    [switch]$Force,
    [string]$Data = '',
    [ValidateRange(60, 2700)][int]$TimeoutSec = 2700
)
$clock = [System.Diagnostics.Stopwatch]::StartNew()
$harness = if ($env:AA_WORLD_HARNESS) { $env:AA_WORLD_HARNESS } else { Join-Path $PSScriptRoot '..\harness' }
. (Join-Path $harness '_common.ps1')

$repository = 'https://github.com/NuclearPlane787/above-ambient-mockup.git'
$testedWith = '1e1d4a9'
$out = Join-Path $PSScriptRoot 'out'
if (-not (Test-Path $out)) { New-Item -ItemType Directory -Path $out | Out-Null }

# What is left of the time cap, for one more step.
function Get-SecondsLeft {
    $left = $TimeoutSec - [int]$clock.Elapsed.TotalSeconds
    if ($left -lt 10) { Stop-AAHarness "out of time after $TimeoutSec s" }
    return $left
}

# ---- 1. the data ----
if ($Data) {
    $export = [System.IO.Path]::GetFullPath($Data)
    Write-Host "Data: $export"
} else {
    $clone = Join-Path $AARepoRoot 'Saved\world\above-ambient-mockup'
    $export = Join-Path $clone 'world\export'
    if (-not (Test-Path (Join-Path $export 'world.json'))) {
        if (Test-Path $clone) { Stop-AAHarness "$clone is there but has no world\export\world.json; move it away and run this again" }
        Write-Host "Getting the map's data from $repository ..."
        $git = (Get-Command git.exe -ErrorAction SilentlyContinue | Select-Object -First 1).Source
        if (-not $git) { Stop-AAHarness 'git is not installed' }
        New-Item -ItemType Directory -Path (Split-Path -Parent $clone) -Force | Out-Null
        $run = Invoke-AAProcess -FilePath $git -Arguments ('clone --depth 1 ' + $repository + ' "' + $clone + '"') `
            -LogFile (Join-Path $out 'clone.log') -TimeoutSec ([math]::Min(600, (Get-SecondsLeft)))
        if ($run.TimedOut -or $run.ExitCode -ne 0) { Stop-AAHarness "the data could not be cloned (log: $out\clone.log)" }
    }
    $commit = (& git.exe -C $clone rev-parse --short HEAD)
    Write-Host "Data: $export, commit $commit$(if ($commit -ne $testedWith) { " (this script was tested with $testedWith)" })"
}
if (-not (Test-Path (Join-Path $export 'world.json'))) { Stop-AAHarness "no world.json in $export" }
$world = Get-Content -Raw -Encoding UTF8 (Join-Path $export 'world.json') | ConvertFrom-Json
$wanted = @($world.height.file) + @($world.biomes | ForEach-Object { $_.layer }) +
    @($world.formations | Where-Object { $_.PSObject.Properties.Name -contains 'file' } | ForEach-Object { $_.file })
$missing = @($wanted | Where-Object { -not (Test-Path (Join-Path $export $_)) })
if ($missing.Count) { Stop-AAHarness "the data lacks $($missing.Count) file(s): $(($missing | Select-Object -First 5) -join ', ')" }

# ---- 2. the project's own code: the map's sky is one of its classes ----
if (-not (Test-Path (Join-Path $AARepoRoot 'Binaries\Win64\UnrealEditor-AboveAmbient.dll'))) {
    Write-Host 'The project was never compiled here: building it first ...'
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $harness 'build.ps1') -TimeoutSec (Get-SecondsLeft) | Select-Object -Last 2
    if ($LASTEXITCODE -ne 0) { Stop-AAHarness 'the project did not build' }
}

# ---- 3. the map ----
$map = Join-Path $AARepoRoot 'Content\Maps\World.umap'
if (Test-Path $map) {
    if (-not $Force) { Stop-AAHarness "$map already exists; use -Force to replace it" }
    Remove-Item -Force $map      # Unreal makes no new map over an old one
}
$result = Join-Path $out 'build.json'
if (Test-Path $result) { Remove-Item -Force $result }
$env:AA_WORLD = @{ export = $export.Replace('\', '/'); out = $out.Replace('\', '/') } | ConvertTo-Json -Compress
# Materials and the landscape's layers are made on the graphics card, which a commandlet may only use with -AllowCommandletRendering. Still no window.
$arguments = '"' + $AAProjectFile + '" -run=pythonscript -script="' + (Join-Path $PSScriptRoot 'in_unreal.py') + '"' +
    ' -unattended -nosplash -nopause -nosound -AllowCommandletRendering -abslog="' + (Join-Path $out 'build-ue.log') + '"'
Write-Host 'Building the map ...'
$run = Invoke-AAProcess -FilePath (Get-AAEditorCmd) -Arguments $arguments -LogFile (Join-Path $out 'build.log') -TimeoutSec (Get-SecondsLeft)
Select-String -Path (Join-Path $out 'build-ue.log') -Pattern 'LogPython: (Warning: )?world: (.*)$' -ErrorAction SilentlyContinue |
    ForEach-Object { Write-Host "  $($_.Matches[0].Groups[2].Value)" }
if ($run.TimedOut)             { Stop-AAHarness "stopped: over the time cap of $TimeoutSec s (log: $out\build-ue.log)" }
if (-not (Test-Path $result))  { Stop-AAHarness "no result; exit code $($run.ExitCode) (log: $out\build-ue.log)" }
$problems = @((Get-Content -Raw $result | ConvertFrom-Json).problems)
if ($problems.Count)           { $problems | ForEach-Object { Write-Host "  - $_" }; Stop-AAHarness "$($problems.Count) problem(s)" }
if (-not (Test-Path $map))     { Stop-AAHarness "the map was not written (log: $out\build-ue.log)" }

# ---- 4. a first look ----
# The game compiles the landscape's shaders when it first draws it, and shows a grey grid until then. So one run of the game now: it
# leaves the shaders in the PC's cache and a picture from the field station in Tools/world/out/pictures, which shows that the map works.
& powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'measure-world.ps1') -Only first -Data $export -TimeoutSec ([math]::Max(60, (Get-SecondsLeft)))
if ($LASTEXITCODE -ne 0) { Stop-AAHarness 'the map was built, but the game could not show it' }

$parts = @(Get-ChildItem (Join-Path $AARepoRoot 'Content\Maps\World') -Recurse -File)
Write-Host ('World.umap {0:N0} MB, {1} other files {2:N0} MB' -f ((Get-Item $map).Length / 1MB), $parts.Count, (($parts | Measure-Object Length -Sum).Sum / 1MB))
Write-Host "WORLD OK in $([int]$clock.Elapsed.TotalSeconds) s"
exit 0
