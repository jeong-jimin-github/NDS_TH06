# Grab the melonDS window into a PNG.
#
# Uses PrintWindow(PW_RENDERFULLCONTENT) so the capture is of the window's own
# content and survives other windows overlapping it (tooltips, notifications).
# Falls back to a screen grab if PrintWindow yields a blank image.
param([string]$Out = "shots/shot.png", [switch]$Screen)

$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing

Add-Type -Namespace Win32 -Name S -MemberDefinition @'
[System.Runtime.InteropServices.DllImport("user32.dll")]
public static extern bool SetForegroundWindow(System.IntPtr hWnd);
[System.Runtime.InteropServices.DllImport("user32.dll")]
public static extern bool ShowWindow(System.IntPtr hWnd, int nCmdShow);
[System.Runtime.InteropServices.DllImport("user32.dll")]
public static extern bool GetClientRect(System.IntPtr hWnd, out RECT lpRect);
[System.Runtime.InteropServices.DllImport("user32.dll")]
public static extern bool GetWindowRect(System.IntPtr hWnd, out RECT lpRect);
[System.Runtime.InteropServices.DllImport("user32.dll")]
public static extern bool ClientToScreen(System.IntPtr hWnd, ref POINT lpPoint);
[System.Runtime.InteropServices.DllImport("user32.dll")]
public static extern bool PrintWindow(System.IntPtr hWnd, System.IntPtr hdcBlt, uint nFlags);
public struct RECT { public int Left, Top, Right, Bottom; }
public struct POINT { public int X, Y; }
'@ -ErrorAction SilentlyContinue

$proc = Get-Process melonDS -ErrorAction Stop | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
if (-not $proc) { throw "no melonDS window" }
$hwnd = $proc.MainWindowHandle

$outFull = [System.IO.Path]::GetFullPath((Join-Path (Get-Location) $Out))
New-Item -ItemType Directory -Force (Split-Path $outFull) | Out-Null

function Save-Bitmap($bmp, $path) {
    $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
}

function Test-Blank($bmp) {
    # Sample a grid; a fully uniform image means PrintWindow gave us nothing.
    $first = $bmp.GetPixel(0, 0).ToArgb()
    for ($y = 0; $y -lt $bmp.Height; $y += 17) {
        for ($x = 0; $x -lt $bmp.Width; $x += 13) {
            if ($bmp.GetPixel($x, $y).ToArgb() -ne $first) { return $false }
        }
    }
    return $true
}

$wr = New-Object Win32.S+RECT
[Win32.S]::GetWindowRect($hwnd, [ref]$wr) | Out-Null
$ww = $wr.Right - $wr.Left; $wh = $wr.Bottom - $wr.Top

$done = $false
if (-not $Screen) {
    $bmp = New-Object System.Drawing.Bitmap $ww, $wh
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $hdc = $g.GetHdc()
    # 0x2 = PW_RENDERFULLCONTENT
    $ok = [Win32.S]::PrintWindow($hwnd, $hdc, 2)
    $g.ReleaseHdc($hdc)
    $g.Dispose()
    if ($ok -and -not (Test-Blank $bmp)) {
        Save-Bitmap $bmp $outFull
        Write-Output "shot -> $outFull (${ww}x${wh}, PrintWindow)  title=$($proc.MainWindowTitle)"
        $done = $true
    }
    $bmp.Dispose()
}

if (-not $done) {
    [Win32.S]::ShowWindow($hwnd, 9) | Out-Null
    [Win32.S]::SetForegroundWindow($hwnd) | Out-Null
    Start-Sleep -Milliseconds 400
    $r = New-Object Win32.S+RECT
    [Win32.S]::GetClientRect($hwnd, [ref]$r) | Out-Null
    $pt = New-Object Win32.S+POINT
    [Win32.S]::ClientToScreen($hwnd, [ref]$pt) | Out-Null
    $w = $r.Right - $r.Left; $h = $r.Bottom - $r.Top
    $bmp = New-Object System.Drawing.Bitmap $w, $h
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.CopyFromScreen($pt.X, $pt.Y, 0, 0, $bmp.Size)
    Save-Bitmap $bmp $outFull
    $g.Dispose(); $bmp.Dispose()
    Write-Output "shot -> $outFull (${w}x${h}, screen)  title=$($proc.MainWindowTitle)"
}
