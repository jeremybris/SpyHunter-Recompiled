# Runs a private copy of the port and saves the game's own final image at one or more moments (the runtime's F3 capture).
#
# usage: powershell -File tools\capture.ps1 -At 34,47 [-Name run] [-Script tools\drive.txt] [-Slot 0] [-Classic]
#   -At        seconds after launch; each frame is saved as analysis\<Name>-<seconds>.png
#   -Script    scripted pad input (see src\common\pad_input.cpp)
#   -Slot n    the copy to run, out\sweep\n: different slots can run side by side
#   -Classic   start the 1983 game's executable
#   -Fresh     forget the slot's saves first
#   -Settings  more settings lines, separated by ;   -Renderer d3d11|d3d12|vulkan   -Size 1280x720
# The release folder's own settings and saves are never touched.
param([string]$At = '34', [string]$Name = 'run', [string]$Script = '', [int]$Slot = 0, [switch]$Classic, [switch]$Fresh, [switch]$Window,
      [string]$Settings = '', [string]$Renderer = '', [string]$Size = '960x720')
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System; using System.Runtime.InteropServices;
public class Native { [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr w, IntPtr l); }
'@
$root = Split-Path $PSScriptRoot -Parent
$build = Join-Path $root 'out\build\release'
$out = Join-Path $root "out\sweep\$Slot"
$images = 'SpyHunter', 'SpyHunterClassic'
New-Item -ItemType Directory -Force (Join-Path $root 'analysis'), $out | Out-Null
function Get-Game { Get-Process $images -ErrorAction SilentlyContinue | Where-Object { $_.Path -and (Split-Path $_.Path) -eq $out } }
if (Get-Game) { "slot $Slot is running already"; exit 1 }
$files = 'SpyHunter.exe', 'SpyHunter.dll', 'SpyHunterClassic.exe', 'SpyHunterClassic.dll', 'dxcompiler.dll', 'dxil.dll'
$gone = $files | Where-Object { -not (Test-Path (Join-Path $build $_)) }
if ($gone) { "the build is not finished: $gone"; exit 1 }   # a copy without its DLL would start building it itself
foreach ($f in $files) {
    $t = Join-Path $out $f; if (Test-Path $t) { Remove-Item -LiteralPath $t -Force }
    New-Item -ItemType HardLink -Path $t -Target (Join-Path $build $f) | Out-Null
}
foreach ($d in 'capture', 'logs', 'CrashDumps') { Remove-Item (Join-Path $out $d) -Recurse -Force -ErrorAction SilentlyContinue }
if ($Fresh) { Remove-Item (Join-Path $out 'hdd') -Recurse -Force -ErrorAction SilentlyContinue }
$w, $h = $Size -split 'x'
$lines = @("display_mode = 'windowed'", "width = $w", "height = $h", 'hdr_output = false', 'pause_on_focus_loss = false')
if ($Renderer) { $lines += "renderer = '$Renderer'" }
$lines += $Settings -split ';' | Where-Object { $_ }
[IO.File]::WriteAllText((Join-Path $out 'settings.toml'), ($lines -join "`n") + "`n")
$env:XBE_VERBOSE = '1'
$env:XBE_CAPTURE_DIR = 'capture'
$env:SPY_INPUT_SCRIPT = if ($Script) { (Resolve-Path $Script).Path } else { '' }
$env:SPY_INPUT_T0 = [string][DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()   # script times run on through a relaunch
$cap = Join-Path $out 'capture'
Add-Type 'using System;using System.Runtime.InteropServices;public class WinShot{[StructLayout(LayoutKind.Sequential)]public struct R{public int l,t,r,b;}[DllImport("user32.dll")]public static extern bool SetProcessDPIAware();[DllImport("user32.dll")]public static extern bool GetClientRect(IntPtr h,out R r);[DllImport("user32.dll")]public static extern bool PrintWindow(IntPtr h,IntPtr dc,uint f);}'
[void][WinShot]::SetProcessDPIAware()
Start-Process -FilePath (Join-Path $out ($images[[int][bool]$Classic] + '.exe')) -WorkingDirectory $out | Out-Null
$start = Get-Date
foreach ($t in ($At -split ',' | ForEach-Object { [double]$_ } | Sort-Object)) {
    $wait = $t - ((Get-Date) - $start).TotalSeconds
    if ($wait -gt 0) { Start-Sleep -Milliseconds ([int]($wait * 1000)) }
    $game = Get-Game | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -Last 1
    if (-not $game) { "${t}s: the game is not running"; break }
    if ($Window) {   # the window as shown, bars and gamma included, at half size
        $r = New-Object WinShot+R; [void][WinShot]::GetClientRect($game.MainWindowHandle, [ref]$r)
        $b = New-Object System.Drawing.Bitmap $r.r, $r.b; $g = [System.Drawing.Graphics]::FromImage($b); $dc = $g.GetHdc()
        [void][WinShot]::PrintWindow($game.MainWindowHandle, $dc, 3); $g.ReleaseHdc($dc); $g.Dispose()
        $h = New-Object System.Drawing.Bitmap $b, ([int]($r.r / 2)), ([int]($r.b / 2))
        $h.Save((Join-Path $root "analysis\$Name-$t.png")); $b.Dispose(); $h.Dispose()
        continue
    }
    Remove-Item $cap -Recurse -Force -ErrorAction SilentlyContinue
    foreach ($m in 0x100, 0x101) { [void][Native]::PostMessage($game.MainWindowHandle, $m, [IntPtr]0x72, [IntPtr]0) }   # F3
    $final = $null
    foreach ($try in 1..24) {   # written at the game's next presents
        Start-Sleep -Milliseconds 125
        $final = Get-ChildItem $cap -Recurse -Filter final.bmp -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($final) { break }
    }
    if (-not $final) { "${t}s: no frame (the game is not presenting)"; continue }
    Start-Sleep -Milliseconds 200
    $img = [System.Drawing.Image]::FromFile($final.FullName)
    $png = New-Object System.Drawing.Bitmap $img.Width, $img.Height, ([System.Drawing.Imaging.PixelFormat]::Format24bppRgb)
    $g = [System.Drawing.Graphics]::FromImage($png); $g.DrawImage($img, 0, 0, $img.Width, $img.Height)
    $png.Save((Join-Path $root "analysis\$Name-$t.png")); $g.Dispose(); $img.Dispose(); $png.Dispose()
    Copy-Item (Join-Path $final.DirectoryName 'frame.txt') (Join-Path $root "analysis\$Name-$t.frame.txt") -ErrorAction SilentlyContinue
}
Get-Game | ForEach-Object { Stop-Process -Id $_.Id -Force -ErrorAction SilentlyContinue }
