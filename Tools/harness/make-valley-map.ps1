# Content owner only: builds the project's materials and Content/Maps/Valley.umap from text (headless).
#   make-valley-map.ps1                  materials (make_materials.py), then the map (make_valley_map.py)
#   make-valley-map.ps1 -Force           replaces an existing Valley.umap (the old file is deleted first)
#   make-valley-map.ps1 -MaterialsOnly   only Content/Materials; existing materials are replaced
#   make-valley-map.ps1 -MapOnly         only the map; the materials must exist
#   make-valley-map.ps1 -VisorOnly       only the thermal visor's material (M_AA_ThermalVisor)
#   make-valley-map.ps1 -PiecesOnly      only the boards, bricks and lamps of placed pieces (M_AA_Timber, _Brick, _Glow)
#   make-valley-map.ps1 -GhostOnly       only the build preview's material (M_AA_Ghost)
# Build the project first: the map uses C++ actors (AAAEnvironment, AAAFieldStation).
# Logs: Tools/harness/out/make-materials.log and make-valley-map.log (and the -ue.log beside each).
# Exit code 0 only if every script that ran printed its OK line.
param(
    [switch]$Force,
    [switch]$MaterialsOnly,
    [switch]$MapOnly,
    [switch]$VisorOnly,
    [switch]$PiecesOnly,
    [switch]$GhostOnly,
    [ValidateRange(30, 3600)][int]$TimeoutSec = 900
)

. "$PSScriptRoot\_common.ps1"

if ($MaterialsOnly -and $MapOnly) { Stop-AAHarness 'use -MaterialsOnly or -MapOnly, not both' }

$editor = Get-AAEditorCmd
$map    = Join-Path $AARepoRoot 'Content\Maps\Valley.umap'

# Runs one Python script in a headless editor and checks for its "<name>: OK" line.
function Invoke-AAPython {
    param([string]$ScriptName, [string]$LogName, [switch]$NeedsRenderer)
    $script = Join-Path $AAHarnessDir $ScriptName
    $log    = Join-Path $AAOutDir "$LogName.log"
    $ueLog  = Join-Path $AAOutDir "$LogName-ue.log"
    # Compiling a material needs a renderer, which a commandlet only has with -AllowCommandletRendering.
    # It still opens no window.
    $mode = if ($NeedsRenderer) { '-unattended -nosplash -nopause -nosound -AllowCommandletRendering' } else { $AAHeadlessArgs }
    $arguments = '"' + $AAProjectFile + '" -run=pythonscript -script="' + $script + '" ' + $mode +
        ' -abslog="' + $ueLog + '"'
    $run = Invoke-AAProcess -FilePath $editor -Arguments $arguments -LogFile $log -TimeoutSec $TimeoutSec
    if ($run.TimedOut) { Stop-AAHarness "$ScriptName timed out after $TimeoutSec s (log: $log)" }
    $marker = [System.IO.Path]::GetFileNameWithoutExtension($ScriptName) + ': OK'
    $ok = Select-String -Path $log, $ueLog -SimpleMatch $marker -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $ok) {
        $errors = @(Select-String -Path $log -Pattern 'Error:|Traceback|RuntimeError' -ErrorAction SilentlyContinue | Select-Object -First 8)
        foreach ($line in $errors) { Write-Host "    $($line.Line.Trim())" }
        Stop-AAHarness "$ScriptName did not finish; exit code $($run.ExitCode) (log: $log)"
    }
    Write-Host "$($ok.Line.Trim() -replace '^.*?(make_)', '$1') ($($run.Seconds) s)"
}

$only = @(if ($VisorOnly) { 'visor' }; if ($PiecesOnly) { 'pieces' }; if ($GhostOnly) { 'ghost' })
if ($only.Count -gt 1) { Stop-AAHarness 'use only one of -VisorOnly, -PiecesOnly and -GhostOnly' }
if ($only.Count -eq 1) {
    $env:AA_MATERIALS_ONLY = $only[0]
    try { Invoke-AAPython -ScriptName 'make_materials.py' -LogName 'make-materials' -NeedsRenderer }
    finally { $env:AA_MATERIALS_ONLY = $null }
    Write-Host "VALLEY OK"
    exit 0
}

if (-not $MapOnly) {
    Invoke-AAPython -ScriptName 'make_materials.py' -LogName 'make-materials' -NeedsRenderer
}

if (-not $MaterialsOnly) {
    if (Test-Path $map) {
        if (-not $Force) { Stop-AAHarness "$map already exists; use -Force to replace it" }
        Remove-Item -Force $map
    }
    Invoke-AAPython -ScriptName 'make_valley_map.py' -LogName 'make-valley-map'
    if (-not (Test-Path $map)) { Stop-AAHarness "the map was not written (log: $(Join-Path $AAOutDir 'make-valley-map.log'))" }
    Write-Host "Wrote $map ($((Get-Item $map).Length) bytes)"
}

Write-Host "VALLEY OK"
exit 0
