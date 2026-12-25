# What Windows shows as the mouse cursor over the game in each display mode, in test slot 0. Runs one after another, since
# there is one cursor; the pointer is put back afterwards. usage: powershell -File tools\cursor.ps1
Add-Type @'
using System; using System.Runtime.InteropServices;
public class Cur {
  [StructLayout(LayoutKind.Sequential)] public struct P { public int x, y; }
  [StructLayout(LayoutKind.Sequential)] public struct R { public int l, t, r, b; }
  [StructLayout(LayoutKind.Sequential)] public struct I { public int size, flags; public IntPtr cursor; public P at; }
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern bool GetCursorInfo(ref I i);
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r);
  [DllImport("user32.dll")] public static extern int GetWindowLong(IntPtr h, int i);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern IntPtr WindowFromPoint(P p);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern IntPtr LoadCursor(IntPtr m, int id);
  public static I Now() { I i = new I(); i.size = Marshal.SizeOf(typeof(I)); GetCursorInfo(ref i); return i; }
}
'@
[void][Cur]::SetProcessDPIAware()
$out = Join-Path (Split-Path $PSScriptRoot -Parent) 'out\sweep\0'
$home0 = [Cur]::Now().at
function Show([string]$what, $h) {
    $i = [Cur]::Now(); $r = New-Object Cur+R; [void][Cur]::GetWindowRect($h, [ref]$r)
    $shown = if (($i.flags -band 1) -and $i.cursor -ne 0) { switch ($i.cursor) { ([Cur]::LoadCursor(0, 32512)) { 'ARROW' } ([Cur]::LoadCursor(0, 32650)) { 'STARTING' } ([Cur]::LoadCursor(0, 32514)) { 'WAIT' } default { 'SHOWN' } } } else { 'hidden' }
    '{0,-34} cursor {1,-8} front {2,-5} pointer over game {3,-5} popup {4,-5} {5},{6} {7}x{8}' -f $what, $shown, ([Cur]::GetForegroundWindow() -eq $h),
        ([Cur]::WindowFromPoint($i.at) -eq $h), ([bool]([Cur]::GetWindowLong($h, -16) -band 0x80000000)), $r.l, $r.t, ($r.r - $r.l), ($r.b - $r.t)
}
$env:SPY_INPUT_SCRIPT = ''
foreach ($case in @('SpyHunter', ''), @('SpyHunter', 'borderless'), @('SpyHunter', 'fullscreen'), @('SpyHunter', 'windowed'), @('SpyHunterClassic', '')) {
    $exe, $mode = $case
    $file = Join-Path $out 'settings.toml'
    if ($mode) { [IO.File]::WriteAllText($file, "display_mode = '$mode'`n") } elseif (Test-Path $file) { Remove-Item -LiteralPath $file }
    $p = Start-Process -FilePath (Join-Path $out "$exe.exe") -WorkingDirectory $out -PassThru
    Start-Sleep -Milliseconds 4500
    $p.Refresh(); $h = $p.MainWindowHandle; $name = "$exe " + $(if ($mode) { $mode } else { 'no settings file' })
    if ($p.HasExited -or $h -eq 0) { "$name`: no window"; continue }
    Show "$name, as started" $h
    $r = New-Object Cur+R; [void][Cur]::GetWindowRect($h, [ref]$r); $x = [int](($r.l + $r.r) / 2); $y = [int](($r.t + $r.b) / 2)
    foreach ($d in 0, 9, 21) { [void][Cur]::SetCursorPos($x + $d, $y); Start-Sleep -Milliseconds 120 }
    Show '  mouse moved over it' $h
    if ($mode -eq 'borderless') {
        foreach ($step in 'F10 panel open', 'F10 panel closed') {
            foreach ($m in 0x104, 0x105) { [void][Cur]::PostMessage($h, $m, [IntPtr]0x79, [IntPtr]0) }
            Start-Sleep -Milliseconds 700; [void][Cur]::SetCursorPos($x + 40, $y); Start-Sleep -Milliseconds 200
            Show "  $step" $h
        }
    }
    Stop-Process -Id $p.Id -Force; [void]$p.WaitForExit(3000)
    if ($env:CURSOR_FIRST) { break }
}
[void][Cur]::SetCursorPos($home0.x, $home0.y)
