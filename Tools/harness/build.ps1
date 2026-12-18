# Builds AboveAmbientEditor Win64 Development and prints the build time.
#   build.ps1                  incremental build
#   build.ps1 -Clean           delete this target's build products first (clean build time)
#   build.ps1 -ProjectFiles    also (re)generate the Visual Studio project files
# Log: Tools/harness/out/build.log. Exit code 0 only if the build succeeded.
param(
    [switch]$Clean,
    [switch]$ProjectFiles,
    [int]$TimeoutSec = 3600
)

. "$PSScriptRoot\_common.ps1"

$engine   = Get-AAEngineRoot
$buildBat = Join-Path $engine 'Engine\Build\BatchFiles\Build.bat'
$target   = 'AboveAmbientEditor Win64 Development -Project="' + $AAProjectFile + '" -WaitMutex'

Write-Host "Engine:  $engine"
Write-Host "Project: $AAProjectFile"

if ($ProjectFiles) {
    $log = Join-Path $AAOutDir 'projectfiles.log'
    $run = Invoke-AAProcess -FilePath $buildBat -LogFile $log -TimeoutSec $TimeoutSec `
        -Arguments ('-projectfiles -project="' + $AAProjectFile + '" -game -rocket -progress')
    if ($run.TimedOut)       { Stop-AAHarness "project file generation timed out after $TimeoutSec s (log: $log)" }
    if ($run.ExitCode -ne 0) { Stop-AAHarness "project file generation exited with $($run.ExitCode) (log: $log)" }
    Write-Host "Project files generated in $($run.Seconds) s"
}

if ($Clean) {
    $log = Join-Path $AAOutDir 'clean.log'
    $run = Invoke-AAProcess -FilePath $buildBat -LogFile $log -TimeoutSec $TimeoutSec -Arguments ($target + ' -clean')
    if ($run.TimedOut)       { Stop-AAHarness "clean timed out after $TimeoutSec s (log: $log)" }
    if ($run.ExitCode -ne 0) { Stop-AAHarness "clean exited with $($run.ExitCode) (log: $log)" }
    Write-Host "Cleaned in $($run.Seconds) s"
}

$log = Join-Path $AAOutDir 'build.log'
$run = Invoke-AAProcess -FilePath $buildBat -LogFile $log -TimeoutSec $TimeoutSec -Arguments $target -Echo

$toolchain = Select-String -Path $log -Pattern 'Using Visual Studio .* toolchain' -ErrorAction SilentlyContinue | Select-Object -First 1
if ($toolchain) {
    Write-Host "Toolchain: $($toolchain.Line.Trim())"
    # This project must build with Visual Studio 2026 (installed under ...\Microsoft Visual Studio\18).
    if ($toolchain.Line -notmatch '\\Microsoft Visual Studio\\18\\') {
        Write-Host "WARNING: the toolchain above is not from Visual Studio 2026. Check WindowsPlatform.Compiler in Source/*.Target.cs."
    }
}

if ($run.TimedOut)       { Stop-AAHarness "build timed out after $TimeoutSec s (log: $log)" }
if ($run.ExitCode -ne 0) { Stop-AAHarness "build exited with $($run.ExitCode) after $($run.Seconds) s (log: $log)" }

Write-Host "BUILD OK in $($run.Seconds) s (log: $log)"
exit 0
