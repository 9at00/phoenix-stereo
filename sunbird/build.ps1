# Builds the native library and writes the ready-to-use plugin into dist\sunbird.
# -Install also copies both into Sunbird. Needs gcc (MinGW-w64) on PATH.
param([switch]$Install)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$out = Join-Path $root 'dist\sunbird'
New-Item -ItemType Directory -Force $out | Out-Null

gcc -shared -static -O2 -Wall -s -o "$out\phoenix-stereo.dll" "$PSScriptRoot\native.c" "$root\src\engine.c"
if ($LASTEXITCODE) { throw 'compile failed' }

$sha = (Get-FileHash "$out\phoenix-stereo.dll" -Algorithm SHA256).Hash.ToLower()
# Sunbird uses native\<sha256>.dll without downloading when that file exists, so a
# local build only needs its own hash. To publish one, commit the DLL and point
# LIBRARY in phoenix-stereo.js at that commit.
$utf8 = New-Object Text.UTF8Encoding $false
$js = [IO.File]::ReadAllText("$PSScriptRoot\phoenix-stereo.js", $utf8)
$js = $js -replace '(?<=SHA256 = ")[0-9a-f]{64}', $sha
[IO.File]::WriteAllText("$out\phoenix-stereo.js", $js, $utf8)
"SHA256 $sha"

if ($Install) {
    $home_ = Join-Path $env:LOCALAPPDATA 'DiscordPhoenix\sunbird'
    New-Item -ItemType Directory -Force "$home_\native", "$home_\plugins" | Out-Null
    Copy-Item "$out\phoenix-stereo.dll" "$home_\native\$sha.dll" -Force
    Copy-Item "$out\phoenix-stereo.js" "$home_\plugins\phoenix-stereo.js" -Force
    "Installed to $home_"
}
