# Crop a region out of a screenshot and scale it up with nearest-neighbour, so
# individual DS pixels stay readable when inspecting a capture.
#
#   .\scripts\zoom.ps1 -In shots\game.png -X 8 -Y 60 -W 256 -H 192 -Scale 3 -Out shots\game_top.png
param(
    [string]$In,
    [string]$Out = "shots/zoom.png",
    [int]$X = 0, [int]$Y = 0, [int]$W = 0, [int]$H = 0,
    [int]$Scale = 3
)
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing

$src = [System.Drawing.Bitmap]::FromFile((Resolve-Path $In).Path)
if ($W -le 0) { $W = $src.Width - $X }
if ($H -le 0) { $H = $src.Height - $Y }
$rect = New-Object System.Drawing.Rectangle $X, $Y, $W, $H
$crop = $src.Clone($rect, $src.PixelFormat)

$dst = New-Object System.Drawing.Bitmap ($W * $Scale), ($H * $Scale)
$g = [System.Drawing.Graphics]::FromImage($dst)
$g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::NearestNeighbor
$g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::Half
$g.DrawImage($crop, 0, 0, ($W * $Scale), ($H * $Scale))
$g.Dispose()

$outFull = [System.IO.Path]::GetFullPath((Join-Path (Get-Location) $Out))
New-Item -ItemType Directory -Force (Split-Path $outFull) | Out-Null
$dst.Save($outFull, [System.Drawing.Imaging.ImageFormat]::Png)
$dst.Dispose(); $crop.Dispose(); $src.Dispose()
Write-Output "zoom -> $outFull (${W}x${H} @ ${Scale}x)"
