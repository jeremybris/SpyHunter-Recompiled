# Presses a key in a test slot's window. usage: key.ps1 <slot> <virtual key code, hex> [count]
param([int]$Slot, [string]$Key, [int]$Count = 1)
Add-Type 'using System;using System.Runtime.InteropServices;public class PostKey{[DllImport("user32.dll")]public static extern bool PostMessage(IntPtr h,uint m,IntPtr w,IntPtr l);}'
$p = Get-Process SpyHunter* | Where-Object { $_.Path -like "*\sweep\$Slot\*" -and $_.MainWindowHandle -ne 0 } | Select-Object -First 1
if (-not $p) { 'no window'; exit 1 }
foreach ($i in 1..$Count) {
    foreach ($m in $(if ($Key -eq '79') { 0x104, 0x105 } else { 0x100, 0x101 })) { [void][PostKey]::PostMessage($p.MainWindowHandle, $m, [IntPtr][Convert]::ToInt32($Key, 16), [IntPtr]0) }
    Start-Sleep -Milliseconds 150
}
