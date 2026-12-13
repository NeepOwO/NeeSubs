#Requires -RunAsAdministrator
<#
.SYNOPSIS
    Signs the built OBS Virtual Mic driver package with the test certificate.
#>
Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$Root = $PSScriptRoot
. (Join-Path $Root "signing\TestCert.ps1")

$packageDir = Find-DriverPackageDir -Root $Root
if (-not $packageDir) {
    throw "SimpleAudioSample.inf not found. Build driver/SimpleAudioSample.sln (x64) with the WDK first."
}

Write-Host "Package: $packageDir"
$cert = Install-TestCertificate -ExportDirectory (Join-Path $Root "certs")
Sign-DriverPackage -PackageDir $packageDir -Certificate $cert
Write-Host "Driver package signed."
