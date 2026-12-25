# Makes the game into a program that runs without the editor, and checks it.
#   package.ps1                the game is then Saved\Package\AboveAmbient.exe, and beside it lies
#                              AboveAmbient-at-14.cmd: the same game from 14:00 on, not 16:30
#   package.ps1 -Machines      builds Content/Machines again first, not only if it is empty (6 to 10 minutes)
#   package.ps1 -Fresh         cooks everything again, not only what changed (after an engine update, or if
#                              something looks stale)
#   package.ps1 -SkipCheck     does not run the game: it is put in place unchecked
# What it does: builds Content/Machines if it is empty (Art/machines/build.ps1 -Unreal), builds the editor and
# the game, prepares the machines' meshes for the crosshair (prepare-machines.ps1), cooks and stages a Development Win64 game into Saved\PackageNext with the engine's own BuildCookRun,
# puts it in the place of the one before, and checks it there: input-check.ps1 (the keys, the picture, the log, and
# whether every asset and plain file of the project is in it) and window-check.ps1 (its window, and Alt+F4). If
# that fails, the one before comes back and the new one stays in Saved\PackageNext\Windows for a look. It is
# checked in its place and not before, because the graphics driver keeps its compiled shaders by the program's
# path: so the first start by a person is a quick one.
# Which maps, folders and plain files go in: [/Script/UnrealEd.ProjectPackagingSettings] in Config/DefaultGame.ini.
# A game that people start keeps its saves, settings and log in %LOCALAPPDATA%\AboveAmbient\Saved, so a new
# package leaves them alone. Harness runs of it (-Exe) keep theirs in Tools/harness/out/packaged-user.
# It refuses to run while another package.ps1 or a packaged game of this checkout is running.
# Logs: Tools/harness/out/package.log and out/package-uat/ (cooking and staging), out/capture-ue.log and
# out/window-ue.log (the game).
# Time cap: -TimeoutSec for cooking and staging; the scripts it calls have their own.
# Exit code 0 only if the game is in place and passed.
param(
    [switch]$Machines,
    [switch]$Fresh,
    [switch]$SkipCheck,
    [ValidateRange(300, 14400)][int]$TimeoutSec = 5400
)

. "$PSScriptRoot\_common.ps1"

$clock    = [System.Diagnostics.Stopwatch]::StartNew()
$content  = Join-Path $AARepoRoot 'Content'
$meshDir  = Join-Path $content 'Machines'
$nextGame = Join-Path $AAPackageNextDir 'Windows'     # 'Windows' is the engine's own name for the platform
$oldGame  = Join-Path $AAPackageNextDir 'Old'         # the one before, while the new one is checked
$times    = New-Object System.Collections.Specialized.OrderedDictionary

# Runs another script and shows only its result lines; its last lines if it fails. -Undo is done before giving
# up and says what it did.
function Invoke-AAStep {
    param([string]$What, [string]$Script, [string[]]$ScriptArgs = @(), [string]$Show = '^BUILD OK', [scriptblock]$Undo = { '' })
    Write-Host "$What..."
    $watch = [System.Diagnostics.Stopwatch]::StartNew()
    $output = @(& powershell.exe -NoProfile -ExecutionPolicy Bypass -File $Script @ScriptArgs)
    $code = $LASTEXITCODE
    $times[$What] = $watch.Elapsed.TotalSeconds
    if ($code -ne 0) {
        $output | Select-Object -Last 40 | ForEach-Object { Write-Host "  $_" }
        Stop-AAHarness "'$What' failed with $code, see above. $(& $Undo)"
    }
    $output | Where-Object { $_ -cmatch $Show } | ForEach-Object { Write-Host "  $_" }
}

# A running game keeps its files open, so its package cannot be replaced.
function Assert-AANoPackagedGame {
    param([string]$State)
    $games = @(Get-AAGamesRunningFrom $AAPackageDir, $AAPackageNextDir)
    if ($games.Count -gt 0) {
        $list = ($games | ForEach-Object { "$($_.ProcessId) $($_.ExecutablePath)" }) -join '; '
        Stop-AAHarness "the packaged game is running (process $list). Close it with Alt+F4 and start package.ps1 again; after closing it can need half a minute to be gone. $State"
    }
}

# Renames a folder. One that was just in use can stay open for a moment (a virus scanner, the crash monitor of
# the game), so this tries for 20 s.
function Move-AAFolder {
    param([string]$From, [string]$To)
    for ($attempt = 1; ; $attempt++) {
        try { [System.IO.Directory]::Move($From, $To); return }
        catch { if ($attempt -ge 40) { throw } ; Start-Sleep -Milliseconds 500 }
    }
}

# The new game out of the way, the one before back in its place. Returns what there is now, for a message.
function Restore-AAOldGame {
    if (Test-Path $AAPackageDir) { Move-AAFolder $AAPackageDir $nextGame }
    if (-not (Test-Path $oldGame)) { return "The new game is in $nextGame for a look; there was none before it." }
    Move-AAFolder $oldGame $AAPackageDir
    return "The new game is in $nextGame for a look; the one before is back in $AAPackageDir."
}

$lock = Enter-AAPackageLock -Alone
if (-not $lock) { Stop-AAHarness "$(Get-AAPackageLockHolder). Wait until it has finished. Nothing was changed." }
$env:AA_PACKAGE_LOCK = $AARepoRoot   # the harness scripts started below: this lock is held for you
Assert-AANoPackagedGame 'Nothing was changed.'
if (-not (Test-Path $AAPackageNextDir)) { New-Item -ItemType Directory -Path $AAPackageNextDir | Out-Null }
# A run that was stopped before its game had passed.
if (Test-Path $oldGame) { Write-Host "The last run was stopped in the middle. $(Restore-AAOldGame)" }

# ---- 1. The machines: built content that is not in the repository ----
$meshes = @(Get-ChildItem $meshDir -Recurse -Filter *.uasset -ErrorAction SilentlyContinue)
$plain  = @(Get-ChildItem (Join-Path $meshDir 'Json') -Filter *.json -ErrorAction SilentlyContinue)
if ($Machines -or $meshes.Count -eq 0 -or $plain.Count -eq 0) {
    Write-Host "Content/Machines has $($meshes.Count) assets and $($plain.Count) descriptions. It is built now, which takes minutes."
    Invoke-AAStep 'Building the machines' (Join-Path $AARepoRoot 'Art\machines\build.ps1') @('-Unreal') '^(BUILD OK|IMPORT|\d+ files built)'
    $meshes = @(Get-ChildItem $meshDir -Recurse -Filter *.uasset -ErrorAction SilentlyContinue)
    $plain  = @(Get-ChildItem (Join-Path $meshDir 'Json') -Filter *.json -ErrorAction SilentlyContinue)
    if ($meshes.Count -eq 0) { Stop-AAHarness "Art/machines/build.ps1 -Unreal left no assets in $meshDir" }
    if ($plain.Count -eq 0)  { Stop-AAHarness "Art/machines/build.ps1 -Unreal left no descriptions in $meshDir\Json" }
}
$built = ($meshes | Measure-Object -Property LastWriteTime -Maximum).Maximum
Write-Host "Machines: $($meshes.Count) assets, $($plain.Count) descriptions, built $(Get-Date $built -Format 'yyyy-MM-dd HH:mm')."
$newer = @(Get-ChildItem (Join-Path $AARepoRoot 'Art\machines') -Recurse -File -Include *.py, *.ps1, *.hlsl |
    Where-Object { $_.LastWriteTime -gt $built -and $_.FullName -notmatch '\\(out|export|drafts)\\' } | Sort-Object LastWriteTime -Descending)
if ($newer.Count -gt 0) {
    $old = "WARNING: Content/Machines is older than its code ($($newer.Count) file(s), the last one $($newer[0].Name)). package.ps1 -Machines builds it again."
    Write-Host $old
}

# ---- 2. The code: the editor cooks with the same classes that the game then runs ----
$build = Join-Path $AAHarnessDir 'build.ps1'
Invoke-AAStep 'Building the editor' $build
Invoke-AAStep 'Building the game' $build @('-Target', 'Game')
# The import leaves out the triangles that the crosshair goes by; the cooker takes what the meshes say.
Invoke-AAStep 'Preparing the machines' (Join-Path $AAHarnessDir 'prepare-machines.ps1') @() '^MACHINES READY'

# ---- 3. Cook and stage ----
$uat = Join-Path (Get-AAEngineRoot) 'Engine\Build\BatchFiles\RunUAT.bat'
$log = Join-Path $AAOutDir 'package.log'
$env:uebp_LogFolder = Join-Path $AAOutDir 'package-uat'
$arguments = 'BuildCookRun -project="' + $AAProjectFile + '" -target=AboveAmbient -platform=Win64 -clientconfig=Development' +
    ' -nop4 -utf8output -unattended -WaitForUATMutex -installed -nocompile -nocompileuat -nocompileeditor -skipbuildeditor -skipbuild' +
    ' -cook' + $(if ($Fresh) { '' } else { ' -cookincremental' }) + ' -stage -pak -iostore -compressed' +
    ' -stagingdirectory="' + $AAPackageNextDir + '"'
Write-Host "Cooking and staging$(if ($Fresh) { ' everything' })... (time cap $TimeoutSec s, log: $log)"
$run = Invoke-AAProcess -FilePath $uat -Arguments $arguments -LogFile $log -TimeoutSec $TimeoutSec -UnrealRun
$times['Cooking and staging'] = $run.Seconds
if ($run.TimedOut) { Stop-AAHarness "cooking and staging timed out after $TimeoutSec s (log: $log)" }
if ($run.ExitCode -ne 0) {
    Select-String -Path $log -Pattern '\bError: |^ERROR|Unhandled|AutomationException' | ForEach-Object { $_.Line.Trim() } |
        Select-Object -Unique -First 20 | ForEach-Object { Write-Host "  $_" }
    Stop-AAHarness "cooking and staging failed with $($run.ExitCode) (log: $log). The game before is untouched."
}
if (-not (Test-Path (Join-Path $nextGame 'AboveAmbient.exe'))) { Stop-AAHarness "no game was made in $nextGame (log: $log)" }

# The engine's mark of an installed game: it then keeps what the player makes in the user's own folder.
$mark = Join-Path $nextGame 'Engine\Build\InstalledProjectBuild.txt'
if (-not (Test-Path (Split-Path $mark))) { New-Item -ItemType Directory -Path (Split-Path $mark) -Force | Out-Null }
Set-Content -Path $mark -Value 'AboveAmbient/AboveAmbient.uproject' -Encoding ASCII

# A second way in, for a double click: from 14:00 there are six minutes until the night's test, not 100 seconds.
$early = 'AboveAmbient-at-14.cmd'
Set-Content -Path (Join-Path $nextGame $early) -Value '@start "" "%~dp0AboveAmbient.exe" -AAHour=14 %*' -Encoding ASCII

# ---- 4. Into its place ----
Assert-AANoPackagedGame "The new game is in $nextGame; the one before is untouched."
try {
    if (Test-Path $AAPackageDir) { Move-AAFolder $AAPackageDir $oldGame }
    Move-AAFolder $nextGame $AAPackageDir
} catch {
    $why = $_.Exception.Message
    if (-not (Test-Path $AAPackageDir)) { Move-AAFolder $oldGame $AAPackageDir }
    Stop-AAHarness "could not put the new game in the place of the old one: $why Is a file or folder in $AAPackageDir open somewhere? The new game is in $nextGame; the one before is untouched."
}
$exe = Join-Path $AAPackageDir 'AboveAmbient.exe'

# ---- 5. Does it play, and is everything in it? ----
if ($SkipCheck) {
    Write-Host 'Not checked (-SkipCheck).'
} else {
    # The game looks for each of these itself (AAContentProbe.h): all assets, maps and plain files of the project,
    # and whatever the code loads by path from the engine.
    $list = New-Object System.Collections.Generic.List[string]
    foreach ($file in Get-ChildItem $content -Recurse -File) {
        if ($file.FullName -like '*\Content\Developers\*') { continue }   # a person's own trials: never cooked
        $package = '/Game' + $file.FullName.Substring($content.Length, $file.FullName.Length - $content.Length - $file.Extension.Length).Replace('\', '/')
        if ($file.Extension -eq '.umap')   { $list.Add("has $package") }
        if ($file.Extension -eq '.uasset') { $list.Add("load $package.$($file.BaseName)") }
    }
    foreach ($file in Get-ChildItem (Join-Path $AARepoRoot 'Source\AboveAmbient') -Recurse -Include *.cpp, *.h) {
        if ($file.FullName -like '*\Tests\*') { continue }
        foreach ($match in [regex]::Matches([System.IO.File]::ReadAllText($file.FullName), '"(/(Engine|Game)/[^"%]+\.[^"%]+)"')) { $list.Add("load $($match.Groups[1].Value)") }
    }
    foreach ($folder in 'Data', 'Content\Machines\Json') {
        foreach ($file in Get-ChildItem (Join-Path $AARepoRoot $folder) -Recurse -File) {
            $list.Add('file ' + $file.FullName.Substring($AARepoRoot.Length + 1).Replace('\', '/'))
        }
    }
    $listFile = Join-Path $AAOutDir 'package-content.txt'
    $list | Select-Object -Unique | Set-Content -Path $listFile -Encoding ASCII

    Invoke-AAStep 'Checking the game' (Join-Path $AAHarnessDir 'input-check.ps1') `
        @('-Exe', $exe, '-GameArgs', ('-AAContentList=' + $listFile.Replace('\', '/'))) `
        '^(First picture|Frame rate|INPUT OK)' { Restore-AAOldGame }
    $looked = Select-String -Path (Join-Path $AAOutDir 'capture-ue.log') -Pattern 'AAContent: (looked for .*)' | Select-Object -First 1
    if (-not $looked) { Stop-AAHarness "the game did not look for its content. $(Restore-AAOldGame)" }
    Write-Host "  $($looked.Matches[0].Groups[1].Value)"
    Invoke-AAStep 'Checking its window' (Join-Path $AAHarnessDir 'window-check.ps1') @('-Exe', $exe) `
        "^(Window and map|'.* at |Alt\+F4|WINDOW OK)" { Restore-AAOldGame }
}
if (Test-Path $oldGame) { Move-AAFolder $oldGame $nextGame }   # the next run clears it away before it stages

$size = (Get-ChildItem $AAPackageDir -Recurse -File | Measure-Object -Property Length -Sum).Sum
Write-Host ''
foreach ($name in $times.Keys) { Write-Host ('  {0,-24} {1,8:N1} s' -f $name, $times[$name]) }
Write-Host ('  {0,-24} {1,8:N0} MB' -f 'Size', ($size / 1MB))
if ($newer.Count -gt 0) { Write-Host $old }
Write-Host "PACKAGE OK in $([math]::Round($clock.Elapsed.TotalSeconds, 1)) s"
Write-Host "The game: $exe"
Write-Host "The game from 14:00 on: $(Join-Path $AAPackageDir $early)"
exit 0
