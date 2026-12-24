# Checks what a person gets who starts the packaged game with a double click, without showing it to anyone.
#   window-check.ps1                 the game of package.ps1: Saved\Package\AboveAmbient.exe
#   window-check.ps1 -Exe C:\...\AboveAmbient.exe
# input-check.ps1 runs the game without a window. This starts it with one, on a Windows desktop of its own that
# is never shown: nothing appears on the screen or in the task bar, and no key or mouse event goes to the desktop
# that people use. As on a first start there are no settings of the user yet. It fails unless
#   - the window covers the whole screen without a frame (windowed fullscreen at the desktop's size),
#   - the game's first map comes up, and its log has no error and nothing that did not load,
#   - Alt+F4, posted to that window only, ends the program with exit code 0.
# Log: Tools/harness/out/window-ue.log. Settings of this run: Tools/harness/out/window-user.
# Caps: -StartSec until the window is there and the map is up, -PlaySec, -ExitSec from Alt+F4 to the end of the
# program (with a cold shader cache the engine needs up to half a minute there). Whatever happens, the game does
# not outlive this script.
param(
    [string]$Exe = '',
    [string]$Map = 'Valley',
    [ValidateRange(10, 600)][int]$StartSec = 120,
    [ValidateRange(1, 60)][int]$PlaySec = 3,
    [ValidateRange(10, 600)][int]$ExitSec = 120
)

. "$PSScriptRoot\_common.ps1"

$Exe = [System.IO.Path]::GetFullPath($(if ($Exe) { $Exe } else { Join-Path $AAPackageDir 'AboveAmbient.exe' }))
if (-not (Test-Path $Exe)) { Stop-AAHarness "no such program: $Exe (package.ps1 makes Saved\Package\AboveAmbient.exe)" }
$packageLock = Enter-AAPackageRun $Exe

$log  = Join-Path $AAOutDir 'window-ue.log'
$user = Join-Path $AAOutDir 'window-user'
Remove-AAOldLog $log
$settings = Join-Path $user 'Saved\Config\Windows\GameUserSettings.ini'
if (Test-Path $settings) { Remove-Item -Force $settings }

Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;

public static class AAHiddenDesktop
{
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    struct StartupInfo
    {
        public int Size; public string Reserved, Desktop, Title;
        public int X, Y, XSize, YSize, XCountChars, YCountChars, FillAttribute, Flags;
        public short ShowWindow, Reserved2Size; public IntPtr Reserved2, StdInput, StdOutput, StdError;
    }
    [StructLayout(LayoutKind.Sequential)] struct ProcessInfo { public IntPtr Process, Thread; public int ProcessId, ThreadId; }
    [StructLayout(LayoutKind.Sequential)] struct Rect { public int Left, Top, Right, Bottom; }
    [StructLayout(LayoutKind.Sequential)]
    struct JobLimits
    {
        public long ProcessTime, JobTime; public uint Flags; public UIntPtr MinSet, MaxSet; public uint Processes; public UIntPtr Affinity; public uint Priority, Scheduling;
        public ulong ReadOps, WriteOps, OtherOps, ReadBytes, WriteBytes, OtherBytes; public UIntPtr ProcessMemory, JobMemory, PeakProcess, PeakJob;
    }
    delegate bool EnumProc(IntPtr window, IntPtr unused);

    [DllImport("user32.dll", SetLastError = true, CharSet = CharSet.Unicode)] static extern IntPtr CreateDesktop(string name, IntPtr device, IntPtr mode, int flags, uint access, IntPtr security);
    [DllImport("user32.dll")] static extern bool CloseDesktop(IntPtr desktop);
    [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Unicode)] static extern bool CreateProcess(string program, StringBuilder commandLine, IntPtr processSecurity, IntPtr threadSecurity, bool inherit, uint flags, IntPtr environment, string folder, ref StartupInfo startup, out ProcessInfo info);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr handle);
    [DllImport("kernel32.dll")] static extern uint ResumeThread(IntPtr thread);
    [DllImport("kernel32.dll")] static extern IntPtr CreateJobObject(IntPtr security, IntPtr name);
    [DllImport("kernel32.dll")] static extern bool SetInformationJobObject(IntPtr job, int kind, ref JobLimits limits, int size);
    [DllImport("kernel32.dll")] static extern bool AssignProcessToJobObject(IntPtr job, IntPtr process);
    [DllImport("user32.dll")] static extern bool EnumDesktopWindows(IntPtr desktop, EnumProc callback, IntPtr unused);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassName(IntPtr window, StringBuilder text, int size);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowText(IntPtr window, StringBuilder text, int size);
    [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr window, out Rect rect);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32.dll")] static extern int GetWindowLong(IntPtr window, int index);
    [DllImport("user32.dll")] static extern int GetSystemMetrics(int index);
    [DllImport("user32.dll")] static extern IntPtr SetThreadDpiAwarenessContext(IntPtr context);
    [DllImport("user32.dll")] static extern bool PostMessage(IntPtr window, uint message, IntPtr wParam, IntPtr lParam);

    static IntPtr desktop, window, job;
    public static string Title = "", Bounds = "", Screen = "";
    public static bool Frameless;

    // Starts the program on the hidden desktop and returns its process id, or 0. Nobody could close it there by
    // hand, so it is tied to this script: Windows ends it, and all it started, when the script lets go of the
    // job, no matter how the script ends.
    public static int Start(string program, string arguments, string folder)
    {
        SetThreadDpiAwarenessContext(new IntPtr(-4));   // real pixels, also where Windows enlarges everything
        Screen = "0,0 " + GetSystemMetrics(0) + "x" + GetSystemMetrics(1);
        string name = "AAHarness" + System.Diagnostics.Process.GetCurrentProcess().Id;
        desktop = CreateDesktop(name, IntPtr.Zero, IntPtr.Zero, 0, 0x10000000, IntPtr.Zero);
        job = CreateJobObject(IntPtr.Zero, IntPtr.Zero);
        JobLimits limits = new JobLimits();
        limits.Flags = 0x2000;   // JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE
        if (desktop == IntPtr.Zero || !SetInformationJobObject(job, 9, ref limits, Marshal.SizeOf(typeof(JobLimits)))) return 0;
        StartupInfo startup = new StartupInfo();
        startup.Size = Marshal.SizeOf(typeof(StartupInfo));
        startup.Desktop = "WinSta0\\" + name;
        ProcessInfo info;
        if (!CreateProcess(program, new StringBuilder("\"" + program + "\" " + arguments), IntPtr.Zero, IntPtr.Zero, false, 4, IntPtr.Zero, folder, ref startup, out info)) return 0;   // 4: suspended
        AssignProcessToJobObject(job, info.Process);
        ResumeThread(info.Thread);
        CloseHandle(info.Thread); CloseHandle(info.Process);
        return info.ProcessId;
    }

    // Looks for the game's window and notes its title, place and style.
    public static bool FindWindow()
    {
        window = IntPtr.Zero;
        EnumDesktopWindows(desktop, delegate(IntPtr candidate, IntPtr unused)
        {
            StringBuilder text = new StringBuilder(256);
            GetClassName(candidate, text, text.Capacity);
            if (text.ToString() != "UnrealWindow" || !IsWindowVisible(candidate)) return true;
            window = candidate;
            GetWindowText(candidate, text, text.Capacity); Title = text.ToString().Trim();
            Rect r; GetWindowRect(candidate, out r);
            Bounds = r.Left + "," + r.Top + " " + (r.Right - r.Left) + "x" + (r.Bottom - r.Top);
            Frameless = (GetWindowLong(candidate, -16) & 0x00C40000) == 0;   // no title bar, no sizing border
            return false;
        }, IntPtr.Zero);
        return window != IntPtr.Zero;
    }

    // Alt+F4 as Windows hands it to a window: Alt down, F4 down and up with Alt held, Alt up.
    public static void PostAltF4()
    {
        PostMessage(window, 0x0104, new IntPtr(0x12), new IntPtr(0x20380001));
        PostMessage(window, 0x0104, new IntPtr(0x73), new IntPtr(0x203E0001));
        PostMessage(window, 0x0105, new IntPtr(0x73), new IntPtr(0xE03E0001L));
        PostMessage(window, 0x0101, new IntPtr(0x12), new IntPtr(0xC0380001L));
    }

    // Ends whatever still runs of what Start started, and removes the desktop.
    public static void Close()
    {
        if (job != IntPtr.Zero) CloseHandle(job);
        if (desktop != IntPtr.Zero) CloseDesktop(desktop);
        job = desktop = IntPtr.Zero;
    }
}
'@

Write-Host "Starting $Exe with a window that nobody sees..."
$slot  = Wait-AAEditorSlot
$watch = [System.Diagnostics.Stopwatch]::StartNew()
$id = [AAHiddenDesktop]::Start($Exe, ('-nosound -UserDir="' + $user.Replace('\', '/') + '/" -abslog="' + $log + '"'), (Split-Path $Exe))
if ($id -eq 0) { [AAHiddenDesktop]::Close(); Stop-AAHarness "could not start $Exe on a hidden desktop" }
$game = Get-Process -Id $id
$null = $game.Handle   # keeps the handle so ExitCode is readable after exit

$fail = ''
try {
    # The window is there before the map: wait for both.
    $up = $false
    $mapLine = 'Bringing World /Game/Maps/' + [regex]::Escape($Map) + '\.'
    while (-not $game.HasExited -and $watch.Elapsed.TotalSeconds -lt $StartSec) {
        if ([AAHiddenDesktop]::FindWindow() -and (Test-Path $log) -and (Select-String -Path $log -Pattern $mapLine -Quiet)) { $up = $true; break }
        Start-Sleep -Milliseconds 100
    }
    if ($game.HasExited)  { $fail = "the game ended by itself with $($game.ExitCode)" }
    elseif (-not $up)     { $fail = "no window with the map $Map after $StartSec s" }
    else {
        Write-Host ('Window and map {0:N1} s after the start' -f $watch.Elapsed.TotalSeconds)
        $null = $game.WaitForExit($PlaySec * 1000)
        if ($game.HasExited)                              { $fail = "the game ended by itself with $($game.ExitCode)" }
        elseif (-not [AAHiddenDesktop]::FindWindow())     { $fail = 'the window is gone' }
        else {
            Write-Host "'$([AAHiddenDesktop]::Title)' at $([AAHiddenDesktop]::Bounds); the screen is $([AAHiddenDesktop]::Screen)"
            if ([AAHiddenDesktop]::Bounds -ne [AAHiddenDesktop]::Screen) { $fail = 'the window does not cover the screen' }
            elseif (-not [AAHiddenDesktop]::Frameless)                   { $fail = 'the window has a frame' }
            $before = $watch.Elapsed.TotalSeconds
            [AAHiddenDesktop]::PostAltF4()
            if (-not $game.WaitForExit($ExitSec * 1000)) { $fail = "Alt+F4 did not end the game within $ExitSec s" }
            elseif ($game.ExitCode -ne 0)                { $fail = "after Alt+F4 the game ended with $($game.ExitCode)" }
            else { Write-Host ('Alt+F4 ended the game after {0:N1} s' -f ($watch.Elapsed.TotalSeconds - $before)) }
        }
    }
} finally {
    $cut = -not $game.HasExited
    [AAHiddenDesktop]::Close()
    if ($cut) { Start-Sleep -Seconds 2 }   # Windows needs a moment to clear a game away that was cut off
    Exit-AAEditorSlot $slot
}

$problems = @(Get-AAGameLogProblems $log)
$problems | Select-Object -First 25 | ForEach-Object { Write-Host "  LOG: $_" }
if ($fail) { Stop-AAHarness "$fail (log: $log)" }
if ($problems.Count -gt 0) { Stop-AAHarness "the game's log has $($problems.Count) error(s) or missing thing(s), see above (log: $log)" }
Write-Host 'WINDOW OK'
exit 0
