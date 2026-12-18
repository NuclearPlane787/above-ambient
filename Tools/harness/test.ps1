# Runs Unreal automation tests headless and prints pass/fail counts.
#   test.ps1                  all project tests (names starting with AASim or AboveAmbient)
#   test.ps1 -Filter AASim    only tests whose name contains "AASim" (join several with +)
# Logs: Tools/harness/out/test.log and out/test-report/index.json.
# Exit code 0 only if at least -MinTests tests ran and none failed.
param(
    [string]$Filter = 'AASim+AboveAmbient',
    [int]$MinTests = 1,
    [int]$TimeoutSec = 900
)

. "$PSScriptRoot\_common.ps1"

if ($Filter -notmatch '^[A-Za-z0-9_.+]+$') { Stop-AAHarness "-Filter may only contain letters, digits, '_', '.' and '+'" }

$editor    = Get-AAEditorCmd
$log       = Join-Path $AAOutDir 'test.log'
$reportDir = Join-Path $AAOutDir 'test-report'
$index     = Join-Path $reportDir 'index.json'
if (Test-Path $index) { Remove-Item -Force $index }

$arguments = '"' + $AAProjectFile + '" ' + $AAHeadlessArgs +
    ' -ExecCmds="Automation RunTests ' + $Filter + '; Quit"' +
    ' -ReportExportPath="' + $reportDir + '"' +
    ' -abslog="' + (Join-Path $AAOutDir 'test-ue.log') + '"'

Write-Host "Running automation tests matching '$Filter' (headless, time cap $TimeoutSec s)..."
$run = Invoke-AAProcess -FilePath $editor -Arguments $arguments -LogFile $log -TimeoutSec $TimeoutSec

if ($run.TimedOut) { Stop-AAHarness "tests timed out after $TimeoutSec s (log: $log)" }
if (-not (Test-Path $index)) {
    Stop-AAHarness "no test report was written; editor exited with $($run.ExitCode) after $($run.Seconds) s (log: $log)"
}

$report = Get-Content -Raw -Encoding UTF8 $index | ConvertFrom-Json
$passed = [int]$report.succeeded + [int]$report.succeededWithWarnings
$failed = [int]$report.failed
$notRun = [int]$report.notRun
$total  = @($report.tests).Count

foreach ($test in @($report.tests)) {
    $state = [string]$test.state
    $mark = if ($state -eq 'Success') { 'PASS' } elseif ($state -eq 'Fail') { 'FAIL' } else { $state.ToUpper() }
    Write-Host ("  {0,-5} {1}" -f $mark, $test.fullTestPath)
    if ($state -ne 'Success') {
        foreach ($entry in @($test.entries)) {
            if ($entry.event.type -ne 'Info') { Write-Host ("        {0}: {1}" -f $entry.event.type, $entry.event.message) }
        }
    }
}

Write-Host "Tests: $total run, $passed passed, $failed failed, $notRun not run, in $($run.Seconds) s"

if ($failed -gt 0)        { Stop-AAHarness "$failed test(s) failed (report: $index)" }
if ($notRun -gt 0)        { Stop-AAHarness "$notRun test(s) did not run (report: $index)" }
if ($total -lt $MinTests) { Stop-AAHarness "only $total test(s) matched '$Filter'; expected at least $MinTests" }
if ($passed -ne $total)   { Stop-AAHarness "$($total - $passed) test(s) did not pass (report: $index)" }
if ($run.ExitCode -ne 0)  { Stop-AAHarness "editor exited with $($run.ExitCode) although the tests passed (log: $log)" }

Write-Host "TESTS OK"
exit 0
