# Measures and photographs Content/Maps/World.umap (build-world.ps1 makes it). Offscreen, no window.
#   measure-world.ps1                      size on disk, eight pictures with load time and memory, frame times at four places
#   measure-world.ps1 -Only pictures       only the eight pictures of views.json, 1920x1080, with load time and memory
#   measure-world.ps1 -Only first          only the first of them; build-world.ps1 ends with that
#   measure-world.ps1 -Only frames         only the frame times at the station, Saltgrass, Windpan and Long Strand (the best of -Rounds)
#   measure-world.ps1 -Only formations     one picture of each of the 47 formations and sheets of twelve: to look them over
#   measure-world.ps1 -To docs/reports/004d   puts the eight pictures there; without it they go to Tools/world/out/pictures
# Each view in views.json may have an hour of its own; -Hour is for the others and for everything else.
# Pictures are jpg files of at most -MaxKB. Results: Tools/world/out/measures.json and pictures.json.
# Caps: -TimeoutSec for each game run. Exit code 0 only if everything asked for was measured.
param(
    [ValidateSet('all', 'first', 'pictures', 'frames', 'formations')][string]$Only = 'all',
    [string]$To = '',
    [string]$Data = '',
    [ValidateRange(0, 23.99)][double]$Hour = 12,
    [ValidateRange(30, 5000)][int]$Frames = 300,
    [ValidateRange(1, 5)][int]$Rounds = 2,
    [ValidateRange(50, 2000)][int]$MaxKB = 480,
    [ValidateRange(60, 3600)][int]$TimeoutSec = 900
)
$harness = if ($env:AA_WORLD_HARNESS) { $env:AA_WORLD_HARNESS } else { Join-Path $PSScriptRoot '..\harness' }
. (Join-Path $harness '_common.ps1')
Add-Type -AssemblyName System.Drawing

$out = Join-Path $PSScriptRoot 'out'
if (-not (Test-Path $out)) { New-Item -ItemType Directory -Path $out | Out-Null }
$export = if ($Data) { [System.IO.Path]::GetFullPath($Data) } else { Join-Path $AARepoRoot 'Saved\world\above-ambient-mockup\world\export' }
if (-not (Test-Path (Join-Path $export 'world.json'))) { Stop-AAHarness "no world.json in $export (build-world.ps1 gets the data)" }
$map = Join-Path $AARepoRoot 'Content\Maps\World.umap'
if (-not (Test-Path $map)) { Stop-AAHarness 'there is no Content\Maps\World.umap: run build-world.ps1 first' }
$places = Get-Content -Raw -Encoding UTF8 (Join-Path $PSScriptRoot 'views.json') | ConvertFrom-Json
$measures = [ordered]@{}

# Saves a picture as a jpg of at most -MaxKB, with the best quality that fits.
function Save-Jpeg([System.Drawing.Image]$Picture, [string]$Path) {
    $codec = [System.Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object { $_.MimeType -eq 'image/jpeg' }
    foreach ($quality in 92, 88, 84, 80, 75, 70, 60, 50) {
        $with = New-Object System.Drawing.Imaging.EncoderParameters 1
        $with.Param[0] = New-Object System.Drawing.Imaging.EncoderParameter ([System.Drawing.Imaging.Encoder]::Quality), ([long]$quality)
        $Picture.Save($Path, $codec, $with)
        if ((Get-Item $Path).Length -le $MaxKB * 1KB) { return $quality }
    }
    Stop-AAHarness "$Path does not fit into $MaxKB KB"
}

# One game run that takes these pictures (pictures.py), as png files into out\pictures.
function Get-Pictures([object[]]$Views, [double]$At, [int]$Width, [int]$Height, [int]$SettleFrames) {
    $folder = Join-Path $out 'pictures'
    if (-not (Test-Path $folder)) { New-Item -ItemType Directory -Path $folder | Out-Null }
    $result = Join-Path $out 'pictures.json'
    if (Test-Path $result) { Remove-Item -Force $result }
    # The list goes through a file: a command line or an environment variable is too short for 47 of them.
    $job = @{ export = $export.Replace('\', '/'); out = $out.Replace('\', '/'); folder = $folder.Replace('\', '/'); settle_frames = $SettleFrames; views = $Views }
    [System.IO.File]::WriteAllText((Join-Path $out 'pictures-job.json'), ($job | ConvertTo-Json -Depth 6), (New-Object System.Text.UTF8Encoding $false))
    $env:AA_WORLD_JOB = (Join-Path $out 'pictures-job.json').Replace('\', '/')
    $ue = Join-Path $out 'pictures-ue.log'
    $arguments = '"' + $AAProjectFile + '" /Game/Maps/World -game -RenderOffScreen -windowed -ResX=' + $Width + ' -ResY=' + $Height + ' -ForceRes' +
        ' -ExecutePythonScript="' + (Join-Path $PSScriptRoot 'pictures.py').Replace('\', '/') + '" -unattended -nosplash -nopause -nosound' +
        ' -AAHud=0 -AAGameSpeed=0 -AAHour=' + $At.ToString([System.Globalization.CultureInfo]::InvariantCulture) + ' -abslog="' + $ue + '"'
    Write-Host "Taking $($Views.Count) picture(s) at ${Width}x${Height}, hour $At (time cap $TimeoutSec s) ..."
    $run = Invoke-AAProcess -FilePath (Get-AAEditorCmd) -Arguments $arguments -LogFile (Join-Path $out 'pictures.log') -TimeoutSec $TimeoutSec
    Select-String -Path $ue -Pattern 'LogPython: (Warning: )?world: (.*)$' -ErrorAction SilentlyContinue | ForEach-Object { Write-Host "  $($_.Matches[0].Groups[2].Value)" }
    if ($run.TimedOut)            { Stop-AAHarness "stopped: over the time cap of $TimeoutSec s (log: $ue)" }
    if (-not (Test-Path $result)) { Stop-AAHarness "no result; exit code $($run.ExitCode) (log: $ue)" }
    $report = Get-Content -Raw $result | ConvertFrom-Json
    if (@($report.problems).Count) { @($report.problems) | ForEach-Object { Write-Host "  - $_" }; Stop-AAHarness 'the pictures broke off' }
    $load = Select-String -Path $ue -Pattern 'Took ([0-9.]+) seconds to LoadMap\(/Game/Maps/World' | Select-Object -First 1
    return [pscustomobject]@{ Folder = $folder; Report = $report; LoadSeconds = $(if ($load) { [double]$load.Matches[0].Groups[1].Value } else { $null }) }
}

# ---- size on disk ----
$parts = @(Get-ChildItem (Join-Path $AARepoRoot 'Content\Maps\World') -Recurse -File)
$measures.disk = [ordered]@{ world_umap_mb = [math]::Round((Get-Item $map).Length / 1MB, 1); other_files = $parts.Count; other_mb = [math]::Round(($parts | Measure-Object Length -Sum).Sum / 1MB, 1) }
Write-Host "On disk: World.umap $($measures.disk.world_umap_mb) MB and $($parts.Count) other files with $($measures.disk.other_mb) MB"

# ---- pictures ----
if ($Only -in 'all', 'first', 'pictures') {
    $wanted = @(if ($Only -eq 'first') { $places.pictures[0] } else { $places.pictures })
    $target = if ($To) { [System.IO.Path]::GetFullPath((Join-Path $AARepoRoot $To)) } else { Join-Path $out 'pictures' }
    if (-not (Test-Path $target)) { New-Item -ItemType Directory -Path $target | Out-Null }
    # The clock stands still while pictures are taken, so each hour is a run of its own. The run with the most pictures comes last: its numbers count.
    $hours = @($wanted | Group-Object { if ($_.PSObject.Properties.Name -contains 'hour') { [double]$_.hour } else { $Hour } } | Sort-Object Count)
    foreach ($group in $hours) {
        $taken = Get-Pictures @($group.Group) ([double]$group.Name) 1920 1080 150
        foreach ($view in $group.Group) {
            $picture = [System.Drawing.Image]::FromFile((Join-Path $taken.Folder ($view.name + '.png')))
            try { $quality = Save-Jpeg $picture (Join-Path $target ($view.name + '.jpg')) } finally { $picture.Dispose() }
            Write-Host ('  {0}.jpg, {1:N0} KB, quality {2}' -f $view.name, ((Get-Item (Join-Path $target ($view.name + '.jpg'))).Length / 1KB), $quality)
        }
    }
    $measures.load_map_s = $taken.LoadSeconds
    $measures.memory_at_start = $taken.Report.memory_at_start
    $measures.memory_at_end = $taken.Report.memory_at_end
    Write-Host ('Loading the map: {0:N1} s. Memory of the game in the editor program: {1:N0} MB resident at most, {2:N0} MB asked for' -f $taken.LoadSeconds,
        $taken.Report.memory_at_end.peak_resident_mb, $taken.Report.memory_at_end.private_mb)
}

# ---- every formation, to look over ----
if ($Only -eq 'formations') {
    $world = Get-Content -Raw -Encoding UTF8 (Join-Path $export 'world.json') | ConvertFrom-Json
    $shapes = @($world.formations | Where-Object { $_.PSObject.Properties.Name -contains 'file' })
    $views = @($shapes | ForEach-Object { @{ name = 'formation-' + $_.id; formation = $_.id } })
    $taken = Get-Pictures $views $Hour 960 540 60
    $sheets = [math]::Ceiling($shapes.Count / 12)
    $font = New-Object System.Drawing.Font 'Segoe UI', 13
    for ($s = 0; $s -lt $sheets; $s++) {
        $sheet = New-Object System.Drawing.Bitmap 1920, 1440
        $pen = [System.Drawing.Graphics]::FromImage($sheet)
        $pen.InterpolationMode = 'HighQualityBicubic'
        for ($i = 0; $i -lt 12 -and $s * 12 + $i -lt $shapes.Count; $i++) {
            $one = $shapes[$s * 12 + $i]
            $picture = [System.Drawing.Image]::FromFile((Join-Path $taken.Folder ('formation-' + $one.id + '.png')))
            $x = ($i % 3) * 640; $y = [math]::Floor($i / 3) * 360
            $pen.DrawImage($picture, $x, $y, 640, 360)
            $picture.Dispose()
            $pen.DrawString($one.name, $font, [System.Drawing.Brushes]::Black, $x + 9, $y + 7)
            $pen.DrawString($one.name, $font, [System.Drawing.Brushes]::White, $x + 8, $y + 6)
        }
        $pen.Dispose()
        $null = Save-Jpeg $sheet (Join-Path $out "formations-$($s + 1).jpg")
        $sheet.Dispose()
        Write-Host "  wrote $out\formations-$($s + 1).jpg"
    }
}

# ---- frame times ----
# The game measures itself, as for the harness's perf.ps1: -Frames frames at one place, all of them drawn at 1920x1080, without a limit.
function Measure-Place([object]$Place) {
    $json = Join-Path $out 'frames.json'
    if (Test-Path $json) { Remove-Item -Force $json }
    $view = ($Place.view | ForEach-Object { ([double]$_).ToString([System.Globalization.CultureInfo]::InvariantCulture) }) -join ','
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $harness 'capture.ps1') -Map World -Width 1920 -Height 1080 `
        -WarmupFrames 300 -MaxFrames (300 + 2 * $Frames + 1000) -TimeoutSec $TimeoutSec -Out (Join-Path $out 'frames.png') `
        -GameArgs "-AAPerfOut=$($json.Replace('\', '/')) -AAPerfFrames=$Frames -AAView=$view -AAHour=$Hour -AAFrameLimit=0" | Out-Null
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path $json)) { Stop-AAHarness "the frame times at $($Place.name) could not be measured (log: $AAOutDir\capture-ue.log)" }
    return (Get-Content -Raw $json | ConvertFrom-Json).visor_off
}

if ($Only -in 'all', 'frames') {
    # Round after round over all places, so that a busy minute of the PC does not hit one place alone.
    $taken = @{}
    for ($round = 1; $round -le $Rounds; $round++) {
        foreach ($place in $places.frames) { $taken[$place.name] = @($taken[$place.name] | Where-Object { $_ }) + @(Measure-Place $place) }
    }
    $rows = @()
    foreach ($place in $places.frames) {
        # Other programs on the PC only ever make a round slower, so the fastest one says most.
        $best = $taken[$place.name] | Sort-Object frame_ms_mean | Select-Object -First 1
        $every = @($taken[$place.name] | ForEach-Object { $_.frame_ms_mean })
        $rows += [pscustomobject][ordered]@{ place = $place.name; frame_ms = $best.frame_ms_mean; median_ms = $best.frame_ms_p50; p99_ms = $best.frame_ms_p99
            gpu_ms = $best.gpu_ms_mean; game_ms = $best.game_thread_ms_mean; render_ms = $best.render_thread_ms_mean; every_round_ms = $every }
        Write-Host ('  {0,-12} frame {1:N1} ms ({2:N0} a second), median {3:N1}, 99th percentile {4:N1}, GPU {5:N1}, game thread {6:N1}, render thread {7:N1}; rounds: {8}' -f $place.name,
            $best.frame_ms_mean, (1000 / $best.frame_ms_mean), $best.frame_ms_p50, $best.frame_ms_p99, $best.gpu_ms_mean, $best.game_thread_ms_mean, $best.render_thread_ms_mean,
            (($every | ForEach-Object { '{0:N1}' -f $_ }) -join ', '))
    }
    $measures.frames = $rows
}

$measures | ConvertTo-Json -Depth 6 | Set-Content -Encoding UTF8 (Join-Path $out 'measures.json')
Write-Host 'MEASURES OK'
exit 0
