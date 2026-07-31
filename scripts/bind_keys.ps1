# Bind melonDS's keyboard controls.
#
# A fresh melonDS config leaves every key at -1 (unbound), so the emulator
# ignores all keyboard input.  The values are Qt key codes.
$ErrorActionPreference = "Stop"

$toml = "$env:LOCALAPPDATA\Microsoft\WinGet\Packages\melonDS.melonDS_Microsoft.Winget.Source_8wekyb3d8bbwe\melonDS.toml"
if (-not (Test-Path $toml)) { throw "melonDS.toml not found at $toml" }

Get-Process melonDS -ErrorAction SilentlyContinue | Stop-Process -Force
Start-Sleep -Milliseconds 500

# Qt::Key_* codes
$map = @{
    "A"      = 0x5A         # Z
    "B"      = 0x58         # X
    "X"      = 0x53         # S
    "Y"      = 0x41         # A
    "L"      = 0x51         # Q
    "R"      = 0x57         # W
    "Start"  = 0x01000004   # Return
    "Select" = 0x01000003   # Backspace
    "Up"     = 0x01000013
    "Down"   = 0x01000015
    "Left"   = 0x01000012
    "Right"  = 0x01000014
}

$lines = Get-Content $toml
$inKeyboard = $false
$out = New-Object System.Collections.Generic.List[string]
foreach ($line in $lines) {
    if ($line -match '^\s*\[') { $inKeyboard = ($line -match '^\s*\[Instance0\.Keyboard\]') }
    if ($inKeyboard -and $line -match '^\s*(\w+)\s*=') {
        $name = $Matches[1]
        if ($map.ContainsKey($name)) {
            $out.Add("$name = $($map[$name])")
            continue
        }
    }
    $out.Add($line)
}
Set-Content -Path $toml -Value $out
Write-Output "bound $($map.Count) keys in $toml"
