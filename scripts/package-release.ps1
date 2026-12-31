<#
.SYNOPSIS
    Builds the release zip: SushiGPS.dll, to drag into larp's mods folder, and the licence.
    Nothing else at the zip's top: AmericasLauncher installs a zip by itself only when every file
    there is a mod DLL or a licence or readme (the menu writes sushigps.ini when a setting changes).
#>
[CmdletBinding()]
param(
    [string]$Version = "dev",
    [switch]$SkipBuild
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$dist = Join-Path $root "dist"
$stage = Join-Path $dist "stage"
$zip = Join-Path $dist "SushiGPS-$Version.zip"

if (-not $SkipBuild) {
    cmake -S $root -B "$root\build" -A x64
    if ($LASTEXITCODE -ne 0) { throw "cmake configure failed" }
    cmake --build "$root\build" --config Release
    if ($LASTEXITCODE -ne 0) { throw "cmake build failed" }
}

Remove-Item $stage, $zip -Recurse -Force -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Path $stage -Force | Out-Null
Copy-Item "$root\build\Release\SushiGPS.dll" $stage
# One file for both licences: GPS-Tools' search is in the DLL.
(Get-Content "$root\LICENSE" -Raw) + "`n---`n`nSushi GPS is based on x3GPS by Alexr03 (https://github.com/Alexr03/x3GPS), under the licence above.`nParts of it are GPS-Tools (https://github.com/Broekmans/GPS-Tools):`n`n" + (Get-Content "$root\vendor\gps-tools\LICENSE" -Raw) |
    Set-Content "$stage\LICENSE.txt" -Encoding utf8
if ((Get-Item "$stage\SushiGPS.dll").Length -lt 10KB) { throw "SushiGPS.dll is missing or empty" }

Compress-Archive -Path "$stage\*" -DestinationPath $zip -Force
Remove-Item $stage -Recurse -Force
Write-Host "wrote $zip"
