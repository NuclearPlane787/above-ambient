# Builds AboveAmbientEditor Win64 Development and prints the build time.
#   build.ps1                  incremental build
#   build.ps1 -Target Game     build the non-editor AboveAmbient target instead (log: build-game.log)
#   build.ps1 -Asan            build with MSVC AddressSanitizer (UnrealBuildTool -EnableASan);
#                              run test.ps1 afterwards, then build again without -Asan
#   build.ps1 -Analyze         run MSVC static analysis (/analyze) on the project's modules instead of
#                              building them (UnrealBuildTool -StaticAnalyzer=VisualCpp, project only).
#                              Prints how many warnings each module got; the full text is in
#                              out/build-analyze.log. Nothing is linked: build again without it after.
#   build.ps1 -Clean           delete this target's build products first (clean build time)
#   build.ps1 -ProjectFiles    also (re)generate the Visual Studio project files
# Log: Tools/harness/out/build.log. Exit code 0 only if the build succeeded.
param(
    [ValidateSet('Editor', 'Game')][string]$Target = 'Editor',
    [switch]$Asan,
    [switch]$Analyze,
    [switch]$Clean,
    [switch]$ProjectFiles,
    [int]$TimeoutSec = 3600
)

. "$PSScriptRoot\_common.ps1"

$engine   = Get-AAEngineRoot
$buildBat = Join-Path $engine 'Engine\Build\BatchFiles\Build.bat'
$targetName = if ($Target -eq 'Game') { 'AboveAmbient' } else { 'AboveAmbientEditor' }
$logSuffix  = if ($Target -eq 'Game') { '-game' } else { '' }
$ubtArgs    = $targetName + ' Win64 Development -Project="' + $AAProjectFile + '" -WaitMutex'
if ($Asan) { $ubtArgs += ' -EnableASan'; $logSuffix += '-asan' }
if ($Analyze) { $ubtArgs += ' -StaticAnalyzer=VisualCpp -StaticAnalyzerProjectOnly'; $logSuffix += '-analyze' }

Write-Host "Engine:  $engine"
Write-Host "Project: $AAProjectFile"
Write-Host "Target:  $targetName$(if ($Asan) { ' (AddressSanitizer)' })"

if ($ProjectFiles) {
    $log = Join-Path $AAOutDir 'projectfiles.log'
    $run = Invoke-AAProcess -FilePath $buildBat -LogFile $log -TimeoutSec $TimeoutSec `
        -Arguments ('-projectfiles -project="' + $AAProjectFile + '" -game -rocket -progress')
    if ($run.TimedOut)       { Stop-AAHarness "project file generation timed out after $TimeoutSec s (log: $log)" }
    if ($run.ExitCode -ne 0) { Stop-AAHarness "project file generation exited with $($run.ExitCode) (log: $log)" }
    Write-Host "Project files generated in $($run.Seconds) s"
}

if ($Clean) {
    $log = Join-Path $AAOutDir ('clean' + $logSuffix + '.log')
    $run = Invoke-AAProcess -FilePath $buildBat -LogFile $log -TimeoutSec $TimeoutSec -Arguments ($ubtArgs + ' -clean')
    if ($run.TimedOut)       { Stop-AAHarness "clean timed out after $TimeoutSec s (log: $log)" }
    if ($run.ExitCode -ne 0) { Stop-AAHarness "clean exited with $($run.ExitCode) (log: $log)" }
    Write-Host "Cleaned in $($run.Seconds) s"
}

$log = Join-Path $AAOutDir ('build' + $logSuffix + '.log')
$run = Invoke-AAProcess -FilePath $buildBat -LogFile $log -TimeoutSec $TimeoutSec -Arguments $ubtArgs -Echo

$toolchain = Select-String -Path $log -Pattern 'Using Visual Studio .* toolchain' -ErrorAction SilentlyContinue | Select-Object -First 1
if ($toolchain) {
    Write-Host "Toolchain: $($toolchain.Line.Trim())"
    # This project must build with Visual Studio 2026 (installed under ...\Microsoft Visual Studio\18).
    if ($toolchain.Line -notmatch '\\Microsoft Visual Studio\\18\\') {
        Write-Host "WARNING: the toolchain above is not from Visual Studio 2026. Check WindowsPlatform.Compiler in Source/*.Target.cs."
    }
}

if ($run.TimedOut)       { Stop-AAHarness "build timed out after $TimeoutSec s (log: $log)" }

if ($Analyze) {
    # One line per analyzer warning: <file>(<line>): warning C6xxx or C26xxx or C28xxx: <text>.
    $warnings = @(Select-String -Path $log -Pattern '\\Source\\(\w+)\\.*: warning (C6\d{3}|C26\d{3}|C28\d{3})' -ErrorAction SilentlyContinue)
    $byModule = $warnings | Group-Object { $_.Matches[0].Groups[1].Value } | Sort-Object Name
    foreach ($group in $byModule) {
        $distinct = @($group.Group | ForEach-Object { $_.Line.Trim() } | Sort-Object -Unique)
        Write-Host ("  {0}: {1} analyzer warning(s)" -f $group.Name, $distinct.Count)
        foreach ($line in $distinct) { Write-Host "    $line" }
    }
    if ($run.ExitCode -ne 0) { Stop-AAHarness "static analysis exited with $($run.ExitCode) after $($run.Seconds) s (log: $log)" }
    Write-Host "ANALYZE DONE in $($run.Seconds) s: $($warnings.Count) analyzer warning line(s) in project code (log: $log)"
    exit 0
}
if ($run.ExitCode -ne 0) { Stop-AAHarness "build exited with $($run.ExitCode) after $($run.Seconds) s (log: $log)" }

Write-Host "BUILD OK in $($run.Seconds) s (log: $log)"
exit 0
