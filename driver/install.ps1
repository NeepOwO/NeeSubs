#Requires -RunAsAdministrator
<#
.SYNOPSIS
    Signs and installs the OBS Virtual Microphone driver (test certificate + Test Mode).
#>
Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$Root = $PSScriptRoot
$HardwareId = "ROOT\SimpleAudioSample"
. (Join-Path $Root "signing\TestCert.ps1")

function Find-DevCon {
    Find-KitTool -Name "devcon.exe" -SubFolder "Tools"
}

Write-Host "OBS Virtual Mic driver installer"
Write-Host ""

$rebootNeeded = Enable-TestSigningMode
$cert = Install-TestCertificate -ExportDirectory (Join-Path $Root "certs")

$packageDir = Find-DriverPackageDir -Root $Root
if (-not $packageDir) {
    throw "SimpleAudioSample.inf not found. Build driver/SimpleAudioSample.sln (x64) with the WDK first."
}

Write-Host "Package: $packageDir"
Sign-DriverPackage -PackageDir $packageDir -Certificate $cert

$inf = Join-Path $packageDir "SimpleAudioSample.inf"
Write-Host "Using INF: $inf"

$devcon = Find-DevCon
if ($devcon) {
    Write-Host "Installing ROOT device with DevCon..."
    & $devcon install $inf $HardwareId
    if ($LASTEXITCODE -ne 0) {
        throw "DevCon install failed with exit code $LASTEXITCODE"
    }
} else {
    Write-Host "DevCon not found; adding the driver with pnputil."
    pnputil /add-driver $inf /install
    if ($LASTEXITCODE -ne 0) {
        Write-Warning "pnputil returned $LASTEXITCODE. Install the WDK so DevCon can create ROOT\SimpleAudioSample."
    }
}

Write-Host ""
Write-Host "Done. Check Windows Sound settings:"
Write-Host "  Playback:  OBS Virtual Cable Input"
Write-Host "  Recording: OBS Virtual Mic"
if ($rebootNeeded) {
    Write-Warning "Test Signing was just enabled. Reboot Windows, then run this script again if the device is missing."
}
