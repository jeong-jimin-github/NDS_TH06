# Hold a key down in the melonDS window long enough for the emulator to sample it.
#
# SendKeys taps last a couple of milliseconds, which a 60 Hz scanKeys() loop
# regularly misses; this holds for -Ms milliseconds instead.
#
#   .\scripts\press.ps1 -Key Return -Ms 250
param([string]$Key = "Return", [int]$Ms = 250, [int]$Repeat = 1, [int]$Gap = 300)

$ErrorActionPreference = "Stop"

Add-Type -Namespace Kb -Name N -MemberDefinition @'
[System.Runtime.InteropServices.DllImport("user32.dll")]
public static extern void keybd_event(byte bVk, byte bScan, uint dwFlags, System.UIntPtr dwExtraInfo);
[System.Runtime.InteropServices.DllImport("user32.dll")]
public static extern bool SetForegroundWindow(System.IntPtr hWnd);
[System.Runtime.InteropServices.DllImport("user32.dll")]
public static extern bool ShowWindow(System.IntPtr hWnd, int nCmdShow);
[System.Runtime.InteropServices.DllImport("user32.dll")]
public static extern bool SetCursorPos(int x, int y);
[System.Runtime.InteropServices.DllImport("user32.dll")]
public static extern void mouse_event(uint f, uint dx, uint dy, uint d, System.UIntPtr e);
[System.Runtime.InteropServices.DllImport("user32.dll")]
public static extern bool ClientToScreen(System.IntPtr hWnd, ref POINT p);
public struct POINT { public int X, Y; }
'@ -ErrorAction SilentlyContinue

$vk = @{
    "Return" = 0x0D; "Enter" = 0x0D; "Space" = 0x20; "Escape" = 0x1B; "Back" = 0x08;
    "Left" = 0x25; "Up" = 0x26; "Right" = 0x27; "Down" = 0x28;
    "A" = 0x41; "B" = 0x42; "S" = 0x53; "W" = 0x57; "X" = 0x58; "Z" = 0x5A; "Q" = 0x51;
}[$Key]
if (-not $vk) { throw "unknown key $Key" }

$proc = Get-Process melonDS -ErrorAction Stop | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
[Kb.N]::ShowWindow($proc.MainWindowHandle, 9) | Out-Null
[Kb.N]::SetForegroundWindow($proc.MainWindowHandle) | Out-Null

# SetForegroundWindow is frequently refused by Windows' foreground lock, and
# melonDS then never sees the keystrokes.  A real click always grants focus;
# click the TOP screen, because the bottom half registers as a stylus touch.
$pt = New-Object Kb.N+POINT
[Kb.N]::ClientToScreen($proc.MainWindowHandle, [ref]$pt) | Out-Null
[Kb.N]::SetCursorPos($pt.X + 128, $pt.Y + 120) | Out-Null
[Kb.N]::mouse_event(0x0002, 0, 0, 0, [UIntPtr]::Zero)
Start-Sleep -Milliseconds 40
[Kb.N]::mouse_event(0x0004, 0, 0, 0, [UIntPtr]::Zero)
Start-Sleep -Milliseconds 250

for ($i = 0; $i -lt $Repeat; $i++) {
    [Kb.N]::keybd_event([byte]$vk, 0, 0, [UIntPtr]::Zero)          # key down
    Start-Sleep -Milliseconds $Ms
    [Kb.N]::keybd_event([byte]$vk, 0, 2, [UIntPtr]::Zero)          # KEYEVENTF_KEYUP
    if ($i -lt $Repeat - 1) { Start-Sleep -Milliseconds $Gap }
}
Write-Output "pressed $Key x$Repeat (${Ms}ms hold)"
