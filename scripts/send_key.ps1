# Send a key to melonDS *without* taking the foreground.
#
# The older press.ps1 synthesises global input with keybd_event, which only lands
# in whichever window currently has focus -- so it has to click melonDS first and
# steals the desktop out from under whatever else is running.  PostMessage
# delivers WM_KEYDOWN/WM_KEYUP straight to the emulator's window queue instead,
# so the emulator can be driven while another application stays focused.
#
#   .\scripts\send_key.ps1 -Key Z -Ms 250
#   .\scripts\send_key.ps1 -Key Down -Ms 900 -Repeat 2
param([string]$Key = "Return", [int]$Ms = 250, [int]$Repeat = 1, [int]$Gap = 250)

$ErrorActionPreference = "Stop"

Add-Type -Namespace Bg -Name K -MemberDefinition @'
[System.Runtime.InteropServices.DllImport("user32.dll", CharSet=System.Runtime.InteropServices.CharSet.Auto)]
public static extern bool PostMessage(System.IntPtr hWnd, uint Msg, System.IntPtr wParam, System.IntPtr lParam);
[System.Runtime.InteropServices.DllImport("user32.dll")]
public static extern uint MapVirtualKey(uint uCode, uint uMapType);
[System.Runtime.InteropServices.DllImport("user32.dll")]
public static extern System.IntPtr GetWindow(System.IntPtr hWnd, uint uCmd);
[System.Runtime.InteropServices.DllImport("user32.dll")]
public static extern bool EnumChildWindows(System.IntPtr hWnd, EnumProc cb, System.IntPtr p);
public delegate bool EnumProc(System.IntPtr hWnd, System.IntPtr p);
'@ -ErrorAction SilentlyContinue

$vk = @{
    "Return" = 0x0D; "Enter" = 0x0D; "Space" = 0x20; "Escape" = 0x1B; "Back" = 0x08;
    "Left" = 0x25; "Up" = 0x26; "Right" = 0x27; "Down" = 0x28;
    "A" = 0x41; "B" = 0x42; "S" = 0x53; "W" = 0x57; "X" = 0x58; "Z" = 0x5A; "Q" = 0x51;
}[$Key]
if (-not $vk) { throw "unknown key $Key" }

$proc = Get-Process melonDS -ErrorAction Stop | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
if (-not $proc) { throw "no melonDS window" }

# Collect the top-level window and every child; Qt routes key messages to the
# widget that owns focus, and which HWND that is depends on the render backend,
# so post to all of them.
$targets = New-Object System.Collections.Generic.List[IntPtr]
$targets.Add($proc.MainWindowHandle)
$cb = [Bg.K+EnumProc] { param($h, $p) $script:targets.Add($h); return $true }
[Bg.K]::EnumChildWindows($proc.MainWindowHandle, $cb, [IntPtr]::Zero) | Out-Null

$WM_KEYDOWN = 0x0100
$WM_KEYUP   = 0x0101
$scan = [Bg.K]::MapVirtualKey([uint32]$vk, 0)

for ($i = 0; $i -lt $Repeat; $i++) {
    $lpDown = [IntPtr](1 -bor ($scan -shl 16))
    $lpUp   = [IntPtr](1 -bor ($scan -shl 16) -bor 0xC0000000)
    foreach ($h in $targets) { [Bg.K]::PostMessage($h, $WM_KEYDOWN, [IntPtr]$vk, $lpDown) | Out-Null }
    Start-Sleep -Milliseconds $Ms
    foreach ($h in $targets) { [Bg.K]::PostMessage($h, $WM_KEYUP, [IntPtr]$vk, $lpUp) | Out-Null }
    if ($i -lt $Repeat - 1) { Start-Sleep -Milliseconds $Gap }
}
Write-Output "posted $Key x$Repeat (${Ms}ms) to $($targets.Count) window(s), no focus change"
