# One picture of the machines' map from the running game, offscreen: no window.
#   shot.ps1 -Place bay-crusher -Hour 12 -Out ..\out\crusher-day.jpg      places are listed in unreal/out/places.json
#   shot.ps1 -View 0,10,0,-5,-90 -Hour 0
# The shadows are drawn anew in every frame. The sun stands still in these pictures, so Unreal would keep the shadows it drew from coarse meshes while they were still loading: dark splinters on round shapes, in some runs and not in others.
# -Exec runs more console commands first, with commas between them. .png is kept as it is; .jpg is made small enough for -MaxKB. Time cap: -TimeoutSec.
param(
    [string]$Place, [string]$View, [double]$Hour = 12, [string]$Out, [int]$Width = 1600, [int]$Height = 900,
    [ValidateRange(1, 10000)][int]$WarmupFrames = 240, [string]$Exec, [string]$Map = '/Game/Machines/Machines', [int]$MaxKB = 480, [ValidateRange(30, 1800)][int]$TimeoutSec = 300
)
. "$PSScriptRoot\..\..\..\Tools\harness\_common.ps1"
$dir = Join-Path $PSScriptRoot 'out'
if ($Place) {
    $places = Get-Content -Raw (Join-Path $dir 'places.json') | ConvertFrom-Json
    if ($places.PSObject.Properties.Name -notcontains $Place) { Stop-AAHarness "no place '$Place'; there are: $($places.PSObject.Properties.Name -join ', ')" }
    $View = $places.$Place
}
if ($View -notmatch '^[0-9.,-]+$') { Stop-AAHarness '-View is x,y,z,pitch,yaw' }
if (-not $Out) { $Out = Join-Path $dir "shot-$Place.jpg" }
$Out = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Out); $png = Join-Path $dir ('shot-' + [IO.Path]::GetFileNameWithoutExtension($Out) + '.png')
foreach ($f in $png, $Out) { if (Test-Path $f) { Remove-Item -Force $f } }
$arguments = '"' + $AAProjectFile + "`" $Map -game -RenderOffScreen -windowed -ResX=$Width -ResY=$Height -ForceRes -unattended -nosplash -nopause -nosound -NoLoadingScreen" +
    " -AACapture=`"$png`" -AACaptureWarmupFrames=$WarmupFrames -AACaptureMaxFrames=$($WarmupFrames + 2000) -AACaptureMaxSeconds=$($TimeoutSec - 15) -AAHud=0 -AAGameSpeed=0 -AAHour=$Hour -AAView=$View" +
    " -ExecCmds=`"$((@('r.Shadow.Virtual.Cache.ForceInvalidateDirectional 1') + @($Exec | Where-Object { $_ })) -join ', ')`"" + ' -abslog="' + (Join-Path $dir 'shot-ue.log') + '"'
$run = Invoke-AAProcess -FilePath (Get-AAEditorCmd) -Arguments $arguments -LogFile (Join-Path $dir 'shot.log') -TimeoutSec $TimeoutSec
if (-not (Test-Path $png)) { Stop-AAHarness "no picture; exit code $($run.ExitCode), timed out: $($run.TimedOut) (log: $dir\shot-ue.log)" }
if ($Out -match '\.jpe?g$') {
    Add-Type -AssemblyName System.Drawing; $codec = [Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object { $_.MimeType -eq 'image/jpeg' }; $image = New-Object Drawing.Bitmap($png)
    foreach ($quality in 92, 86, 80, 72, 62, 50) {
        $p = New-Object Drawing.Imaging.EncoderParameters(1); $p.Param[0] = New-Object Drawing.Imaging.EncoderParameter([Drawing.Imaging.Encoder]::Quality, [long]$quality); $image.Save($Out, $codec, $p)
        if ((Get-Item $Out).Length -le $MaxKB * 1000) { break }
    }
    $image.Dispose()
} elseif ($png -ne $Out) { Copy-Item $png $Out }
Write-Host "SHOT OK $Out ($([int]((Get-Item $Out).Length / 1000)) KB, $($run.Seconds) s)"
exit 0
