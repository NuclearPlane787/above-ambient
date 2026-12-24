# Runs Unreal automation tests headless and prints pass/fail counts.
#   test.ps1                  all project tests (names starting with AASim or AboveAmbient)
#   test.ps1 -Filter AASim    only tests whose name contains "AASim" (join several with +)
#   test.ps1 -Jobs 1          everything in one process, as before spec 004. The default splits the
#                             tests into up to 5 processes that run at the same time, by how long each
#                             test took last time (out/test-times.json). Use 1 to time something.
#   test.ps1 -Asan            for a build made with build.ps1 -Asan: puts the AddressSanitizer
#                             runtime on PATH; any AddressSanitizer report in the log fails the run.
#                             Limit: the editor keeps Unreal's own allocator, so heap blocks are not
#                             watched; stack and global memory of the project modules are.
#   test.ps1 -Stomp           runs the editor with Unreal's stomp allocator (-stompmalloc): every heap
#                             block gets its own pages with a guard page after it, so writing past
#                             the end of a heap block, or using one after it is freed, crashes the
#                             run at once. Slower and hungry for memory; use it with -Filter.
# The names come from the sources, and every one of them must have run: a test that is missing from
# the reports fails the run, however the tests were split.
# Logs: Tools/harness/out/test-N.log and test-ue-N.log for part N; the results of all parts together
# are in out/test-report/index.json. Exit code 0 only if at least -MinTests tests ran and none failed.
param(
    [string]$Filter = 'AASim+AboveAmbient',
    [switch]$Asan,
    [switch]$Stomp,
    [ValidateRange(0, 6)][int]$Jobs = 0,
    [int]$MinTests = 1,
    [int]$TimeoutSec = 900
)

. "$PSScriptRoot\_common.ps1"

if ($Filter -notmatch '^[A-Za-z0-9_.+]+$') { Stop-AAHarness "-Filter may only contain letters, digits, '_', '.' and '+'" }

$editor    = Get-AAEditorCmd
$reportDir = Join-Path $AAOutDir 'test-report'
$index     = Join-Path $reportDir 'index.json'
$timesFile = Join-Path $AAOutDir 'test-times.json'
if (-not (Test-Path $reportDir)) { New-Item -ItemType Directory -Path $reportDir | Out-Null }
if (Test-Path $index) { Remove-Item -Force $index }

# ---- Which tests: the names in the sources that contain one of the filter's fragments ----
$pattern = [regex]'IMPLEMENT_(\w*?)AUTOMATION_TEST\w*\(\s*\w+\s*,\s*(?:\w+\s*,\s*)?(?:TEXT\(\s*)?"([^"]+)"'
$fragments = @($Filter.Split('+') | Where-Object { $_ })
$tests = New-Object System.Collections.Generic.List[object]
foreach ($file in Get-ChildItem -Path (Join-Path $AARepoRoot 'Source') -Recurse -Filter '*.cpp') {
    foreach ($match in $pattern.Matches([System.IO.File]::ReadAllText($file.FullName))) {
        $name = $match.Groups[2].Value
        $wanted = $false
        foreach ($fragment in $fragments) { if ($name.IndexOf($fragment, [System.StringComparison]::OrdinalIgnoreCase) -ge 0) { $wanted = $true } }
        # A complex test runs as several, each with something added to its name.
        if ($wanted) { $tests.Add([pscustomobject]@{ Name = $name; Complex = ($match.Groups[1].Value -match 'COMPLEX'); Seconds = 0.5 }) }
    }
}
if ($tests.Count -eq 0) { Stop-AAHarness "no test in the sources has a name containing '$Filter'" }

# ---- Split them: longest first, each to the part that has the least to do ----
if (Test-Path $timesFile) {
    $times = Get-Content -Raw -Encoding UTF8 $timesFile | ConvertFrom-Json
    foreach ($test in $tests) {
        if ($times.PSObject.Properties.Name -contains $test.Name) { $test.Seconds = [math]::Max(0.02, [double]$times.($test.Name)) }
    }
}
$sum = ($tests | Measure-Object -Property Seconds -Sum).Sum
if ($Jobs -eq 0) { $Jobs = [int][math]::Min(5, [math]::Max(1, [math]::Ceiling($sum / 12.0))) }
$Jobs = [math]::Min($Jobs, $tests.Count)
$parts = @()
for ($i = 1; $i -le $Jobs; $i++) { $parts += [pscustomobject]@{ Number = $i; Names = (New-Object System.Collections.Generic.List[string]); Load = 0.0; Proc = $null; Slot = -1; Watch = $null; TimedOut = $false; Done = $false; Seconds = 0.0 } }
foreach ($test in ($tests | Sort-Object -Property Seconds -Descending)) {
    $part = $parts | Sort-Object -Property Load, Number | Select-Object -First 1
    $part.Names.Add($(if ($test.Complex) { '^' + $test.Name } else { '^' + $test.Name + '$' }))
    $part.Load += $test.Seconds
}

$extra = if ($Stomp) { ' -stompmalloc' } else { '' }
$oldPath = $env:PATH
if ($Asan) {
    # The project DLLs need the AddressSanitizer runtime DLL, which lives beside the compiler.
    # The compiler folder is read from the log of the last build.ps1 -Asan.
    $asanLog = Join-Path $AAOutDir 'build-asan.log'
    $tool = Select-String -Path $asanLog -Pattern 'toolchain \((.+?)\)' -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $tool) { Stop-AAHarness "run build.ps1 -Asan first ($asanLog has no toolchain line)" }
    $asanBin = Join-Path $tool.Matches[0].Groups[1].Value 'bin\Hostx64\x64'
    if (-not (Test-Path (Join-Path $asanBin 'clang_rt.asan_dynamic-x86_64.dll'))) {
        Stop-AAHarness "AddressSanitizer runtime not found in $asanBin"
    }
    $env:PATH = $asanBin + ';' + $env:PATH
    # Not used: -ansimalloc (C runtime allocator, so AddressSanitizer would watch heap blocks too).
    # With it the editor's start-up allocations run AddressSanitizer's own bookkeeping out of
    # memory before the first test ("internal allocator is out of memory"), also with
    # malloc_context_size=0. Leak checking is off: the editor leaks on purpose at exit.
    $env:ASAN_OPTIONS = 'detect_leaks=0'
}

# ---- Run the parts side by side ----
# Several editors at once must not write the engine's list of assets (Intermediate/CachedAssetRegistry): the one that
# comes second cannot move its file into place, logs an error, and a test that is running at that moment fails.
if ($Jobs -gt 1) { $extra += ' -NoAssetRegistryCacheWrite' }
Write-Host "Running $($tests.Count) automation tests matching '$Filter' in $Jobs part(s) (headless, time cap $TimeoutSec s each)..."
$total = [System.Diagnostics.Stopwatch]::StartNew()
$waited = [System.Diagnostics.Stopwatch]::StartNew()
while (@($parts | Where-Object { -not $_.Done }).Count -gt 0) {
    foreach ($part in $parts) {
        if ($part.Done) { continue }
        if ($null -eq $part.Proc) {
            $part.Slot = Enter-AAEditorSlot
            if ($part.Slot -lt 0) {
                if ($waited.Elapsed.TotalSeconds -gt 1800) { Stop-AAHarness 'no free slot for an Unreal run after 30 minutes' }
                continue
            }
            $partReport = Join-Path $AAOutDir "test-report-$($part.Number)"
            if (Test-Path (Join-Path $partReport 'index.json')) { Remove-Item -Force (Join-Path $partReport 'index.json') }
            $arguments = '"' + $AAProjectFile + '" ' + $AAHeadlessArgs +
                ' -ExecCmds="Automation Now; RunTests ' + ($part.Names -join '+') + '; Quit"' +   # Now: without the engine's fixed wait of 5 s
                ' -ReportExportPath="' + $partReport + '"' +
                ' -abslog="' + (Join-Path $AAOutDir "test-ue-$($part.Number).log") + '"' + $extra
            if ($arguments.Length -gt 7600) { Stop-AAHarness "too many tests for one part's command line; use more -Jobs" }
            $part.Proc = Start-AAProcess -FilePath $editor -Arguments $arguments -LogFile (Join-Path $AAOutDir "test-$($part.Number).log")
            $part.Watch = [System.Diagnostics.Stopwatch]::StartNew()
            continue
        }
        $ended = $part.Proc.HasExited
        if (-not $ended -and $part.Watch.Elapsed.TotalSeconds -ge $TimeoutSec) {
            $part.TimedOut = $true
            Stop-AAProcessTree -RootId $part.Proc.Id
            $null = $part.Proc.WaitForExit(10000)
            $ended = $true
        }
        if ($ended) {
            $part.Seconds = [math]::Round($part.Watch.Elapsed.TotalSeconds, 1)
            $part.Done = $true
            Exit-AAEditorSlot $part.Slot
        }
    }
    Start-Sleep -Milliseconds 250
}
if ($Asan) {
    $env:ASAN_OPTIONS = $null
    $env:PATH = $oldPath
}

# ---- Put the results together ----
$problems = New-Object System.Collections.Generic.List[string]
$all = New-Object System.Collections.Generic.List[object]
foreach ($part in $parts) {
    $log = Join-Path $AAOutDir "test-$($part.Number).log"
    $ueLog = Join-Path $AAOutDir "test-ue-$($part.Number).log"
    $partIndex = Join-Path $AAOutDir "test-report-$($part.Number)\index.json"
    if ($Asan) {
        $asanHits = @(Select-String -Path $log -Pattern 'AddressSanitizer' -ErrorAction SilentlyContinue)
        if ($asanHits.Count -gt 0) { $problems.Add("AddressSanitizer reported an error in part $($part.Number): $($asanHits[0].Line) (log: $log)") }
    }
    if ($part.TimedOut) { $problems.Add("part $($part.Number) timed out after $TimeoutSec s (log: $ueLog)") }
    if (-not (Test-Path $partIndex)) {
        # A crash: say in which test, and where.
        $started = @(Select-String -Path $ueLog -Pattern 'Test Started\. Name=\{(.+?)\}(?: Path=\{(.+?)\})?' -ErrorAction SilentlyContinue)
        $during = if ($started.Count -gt 0) { $started[-1].Matches[0].Value } else { 'before the first test' }
        $code = if ($part.TimedOut) { 'was stopped' } else { "exited with $($part.Proc.ExitCode)" }
        $problems.Add("part $($part.Number) wrote no report; the editor $code after $($part.Seconds) s, last: $during (log: $ueLog)")
        $fatal = @(Select-String -Path $ueLog -Pattern 'Fatal error|Assertion failed|Unhandled Exception|\[Callstack\]|appError' -ErrorAction SilentlyContinue | Select-Object -First 14)
        foreach ($line in $fatal) { Write-Host "    $($line.Line)" }
        continue
    }
    $report = Get-Content -Raw -Encoding UTF8 $partIndex | ConvertFrom-Json
    foreach ($test in @($report.tests)) { $all.Add($test) }
    if ($part.Proc.ExitCode -ne 0 -and [int]$report.failed -eq 0) { $problems.Add("part $($part.Number): the editor exited with $($part.Proc.ExitCode) although its tests passed (log: $ueLog)") }
}

$passed = @($all | Where-Object { [string]$_.state -eq 'Success' }).Count
$failed = @($all | Where-Object { [string]$_.state -eq 'Fail' }).Count
$notRun = $all.Count - $passed - $failed
foreach ($test in ($all | Sort-Object -Property fullTestPath)) {
    $state = [string]$test.state
    $mark = if ($state -eq 'Success') { 'PASS' } elseif ($state -eq 'Fail') { 'FAIL' } else { $state.ToUpper() }
    Write-Host ("  {0,-5} {1}" -f $mark, $test.fullTestPath)
    if ($state -ne 'Success') {
        foreach ($entry in @($test.entries)) {
            if ($entry.event.type -ne 'Info') { Write-Host ("        {0}: {1}" -f $entry.event.type, $entry.event.message) }
        }
    }
}

# Every name in the sources must be among the results.
$ran = New-Object 'System.Collections.Generic.HashSet[string]'
foreach ($test in $all) { $null = $ran.Add([string]$test.fullTestPath) }
$missing = New-Object System.Collections.Generic.List[string]
foreach ($test in $tests) {
    $found = $ran.Contains($test.Name)
    if (-not $found -and $test.Complex) { foreach ($name in $ran) { if ($name.StartsWith($test.Name + '.')) { $found = $true; break } } }
    if (-not $found) { $missing.Add($test.Name) }
}

# How long each took, for the next split, and one report for all parts.
$newTimes = @{}
if (Test-Path $timesFile) { foreach ($property in (Get-Content -Raw -Encoding UTF8 $timesFile | ConvertFrom-Json).PSObject.Properties) { $newTimes[$property.Name] = $property.Value } }
foreach ($test in $all) { $newTimes[[string]$test.fullTestPath] = [math]::Round([double]$test.duration, 3) }
[System.IO.File]::WriteAllText($timesFile, ($newTimes | ConvertTo-Json))
$merged = [pscustomobject]@{ parts = $Jobs; succeeded = $passed; succeededWithWarnings = 0; failed = $failed; notRun = $notRun; totalDuration = [math]::Round($total.Elapsed.TotalSeconds, 1); tests = $all }
[System.IO.File]::WriteAllText($index, ($merged | ConvertTo-Json -Depth 12))

Write-Host "Tests: $($all.Count) run, $passed passed, $failed failed, $notRun not run, in $([math]::Round($total.Elapsed.TotalSeconds, 1)) s ($Jobs part(s): $(($parts | ForEach-Object { $_.Seconds }) -join ', ') s)"

foreach ($problem in $problems) { Write-Host "FAIL: $problem" }
if ($problems.Count -gt 0) { exit 1 }
if ($failed -gt 0)            { Stop-AAHarness "$failed test(s) failed (report: $index)" }
if ($notRun -gt 0)            { Stop-AAHarness "$notRun test(s) did not run (report: $index)" }
if ($missing.Count -gt 0)     { Stop-AAHarness "$($missing.Count) test(s) in the sources did not run (is the build up to date?): $($missing -join ', ')" }
if ($all.Count -lt $MinTests) { Stop-AAHarness "only $($all.Count) test(s) matched '$Filter'; expected at least $MinTests" }

Write-Host "TESTS OK"
exit 0
