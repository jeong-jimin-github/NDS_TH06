# Launch a .nds ROM in melonDS, hold keys for a while, screenshot the window, exit.
#
#   .\scripts\run_emu.ps1 -Rom th06ds.nds -Seconds 8 -Out shots\boot.png
#
# Verification loop helper: melonDS 1.1 has no headless/CLI screenshot mode, so we
# bring the window to the foreground and grab its client area off the screen.
param(
    [string]$Rom = "th06ds.nds",
    [double]$Seconds = 8,
    [string]$Out = "shots/shot.png",
    [double[]]$Shots = @(),
    [switch]$KeepOpen
)

$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName System.Windows.Forms

if (-not (Get-Command -Name Add-Win32 -ErrorAction SilentlyContinue)) {
    Add-Type -Namespace Win32 -Name U -MemberDefinition @'
[System.Runtime.InteropServices.DllImport("user32.dll")]
public static extern bool SetForegroundWindow(System.IntPtr hWnd);
[System.Runtime.InteropServices.DllImport("user32.dll")]
public static extern bool ShowWindow(System.IntPtr hWnd, int nCmdShow);
[System.Runtime.InteropServices.DllImport("user32.dll")]
public static extern bool GetClientRect(System.IntPtr hWnd, out RECT lpRect);
[System.Runtime.InteropServices.DllImport("user32.dll")]
public static extern bool ClientToScreen(System.IntPtr hWnd, ref POINT lpPoint);
public struct RECT { public int Left, Top, Right, Bottom; }
public struct POINT { public int X, Y; }
'@
}

$romFull = (Resolve-Path $Rom).Path
$outFull = [System.IO.Path]::GetFullPath((Join-Path (Get-Location) $Out))
New-Item -ItemType Directory -Force (Split-Path $outFull) | Out-Null

Get-Process melonDS -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Milliseconds 400

$p = Start-Process -FilePath "melonDS" -ArgumentList @("-b", "never", $romFull) -PassThru
Start-Sleep -Milliseconds 2500

# Find the emulator's main window
$proc = Get-Process -Id $p.Id
for ($i = 0; $i -lt 40 -and $proc.MainWindowHandle -eq 0; $i++) {
    Start-Sleep -Milliseconds 250
    $proc.Refresh()
}
$hwnd = $proc.MainWindowHandle
if ($hwnd -eq 0) { throw "melonDS window never appeared" }

function Grab([string]$path) {
    [Win32.U]::ShowWindow($hwnd, 9) | Out-Null   # SW_RESTORE
    [Win32.U]::SetForegroundWindow($hwnd) | Out-Null
    Start-Sleep -Milliseconds 350
    $r = New-Object Win32.U+RECT
    [Win32.U]::GetClientRect($hwnd, [ref]$r) | Out-Null
    $pt = New-Object Win32.U+POINT
    [Win32.U]::ClientToScreen($hwnd, [ref]$pt) | Out-Null
    $w = $r.Right - $r.Left; $h = $r.Bottom - $r.Top
    if ($w -le 0 -or $h -le 0) { throw "bad client rect" }
    $bmp = New-Object System.Drawing.Bitmap $w, $h
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen($pt.X, $pt.Y, 0, 0, $bmp.Size)
    New-Item -ItemType Directory -Force (Split-Path $path) | Out-Null
    $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    $g.Dispose(); $bmp.Dispose()
    Write-Output "shot -> $path (${w}x${h})"
}

if ($Shots.Count -gt 0) {
    $prev = 0.0
    $idx = 0
    $base = [System.IO.Path]::Combine([System.IO.Path]::GetDirectoryName($outFull),
                                      [System.IO.Path]::GetFileNameWithoutExtension($outFull))
    foreach ($t in $Shots) {
        $wait = $t - $prev
        if ($wait -gt 0) { Start-Sleep -Milliseconds ([int]($wait * 1000)) }
        $prev = $t
        Grab "$base`_$([int]($t*1000))ms.png"
        $idx++
    }
} else {
    Start-Sleep -Milliseconds ([int](($Seconds - 2.5) * 1000))
    Grab $outFull
}

if (-not $KeepOpen) {
    Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
}
