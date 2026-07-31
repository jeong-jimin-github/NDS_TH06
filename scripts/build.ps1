# Build th06ds.nds with the devkitARM toolchain.
#   .\scripts\build.ps1            -> incremental build
#   .\scripts\build.ps1 -Clean     -> full rebuild
param([switch]$Clean, [switch]$Quiet)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Push-Location $root
try {
    $env:DEVKITPRO = 'C:/devkitPro'
    $env:DEVKITARM = 'C:/devkitPro/devkitARM'
    $env:PATH = "C:\devkitPro\devkitARM\bin;C:\devkitPro\tools\bin;C:\devkitPro\msys2\usr\bin;$env:PATH"
    $make = 'C:\devkitPro\msys2\usr\bin\make.exe'
    if ($Clean) { & $make clean 2>&1 | Out-Null }
    $out = & $make -j8 2>&1
    $code = $LASTEXITCODE
    if ($code -ne 0 -or -not $Quiet) { $out | Out-String -Width 200 | Write-Output }
    if ($code -ne 0) { throw "build failed ($code)" }
    $nds = Join-Path $root 'th06ds.nds'
    $size = (Get-Item $nds).Length
    Write-Output ("OK  th06ds.nds  {0:N0} bytes ({1:N2} MiB)" -f $size, ($size / 1MB))
} finally { Pop-Location }
