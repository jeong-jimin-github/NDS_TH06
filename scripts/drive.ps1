# Drive melonDS in the background: a key sequence, then a screenshot.
#
# Every step goes through send_key.ps1 (PostMessage) and shot.ps1 (PrintWindow),
# so nothing here touches the foreground -- the emulator can be driven while you
# work in another window.
#
#   .\scripts\drive.ps1 -Rom th06ds.nds -Keys "Z,Z,Z,Z" -Out shots\game.png
#   .\scripts\drive.ps1 -Keys "Down,Z" -Out shots\x.png -NoLaunch
#
# -Keys is comma separated; a step may carry a hold time and a wait after it as
# "Key:hold:wait", e.g. "Down:600:200".
param(
    [string]$Rom = "th06ds.nds",
    [string]$Keys = "",
    [string]$Out = "shots/drive.png",
    [int]$BootWait = 14,
    [int]$Settle = 1200,
    [switch]$NoLaunch
)

$ErrorActionPreference = "Stop"
$here = Split-Path -Parent $MyInvocation.MyCommand.Path

if (-not $NoLaunch) {
    Get-Process melonDS -ErrorAction SilentlyContinue | Stop-Process -Force
    Start-Sleep -Milliseconds 600
    Start-Process melonDS -ArgumentList @((Resolve-Path $Rom).Path)
    Start-Sleep -Seconds $BootWait
}

foreach ($step in ($Keys -split "," | Where-Object { $_ -ne "" })) {
    $parts = $step.Trim() -split ":"
    $key = $parts[0]
    $hold = if ($parts.Count -gt 1) { [int]$parts[1] } else { 250 }
    $wait = if ($parts.Count -gt 2) { [int]$parts[2] } else { 400 }
    & "$here\send_key.ps1" -Key $key -Ms $hold | Out-Null
    Start-Sleep -Milliseconds $wait
}

Start-Sleep -Milliseconds $Settle
& "$here\shot.ps1" -Out $Out
