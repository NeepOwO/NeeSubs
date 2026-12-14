#Requires -RunAsAdministrator
<#
.SYNOPSIS
    Creates the OBS Virtual Mic test-signing certificate and exports it.

    Kernel drivers on Windows 10/11 still need Test Mode unless the package is
    attestation-signed by Microsoft with a paid EV certificate. This script sets
    up the local test certificate the WDK/signtool flow expects.
#>
Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$Root = $PSScriptRoot
. (Join-Path $Root "signing\TestCert.ps1")

$exportDir = Join-Path $Root "certs"
$cert = Install-TestCertificate -ExportDirectory $exportDir

Write-Host ""
Write-Host "Certificate is ready."
Write-Host "  Subject:     $($cert.Subject)"
Write-Host "  Thumbprint:  $($cert.Thumbprint)"
Write-Host "  Valid until: $($cert.NotAfter)"
Write-Host "  Public CER:  $(Join-Path $exportDir 'OBSVirtualMicTest.cer')"
