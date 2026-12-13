#Requires -RunAsAdministrator
<#
.SYNOPSIS
    Removes the OBS Virtual Microphone driver and its test-signing certificate.
#>
Set-StrictMode -Version Latest
$ErrorActionPreference = "Continue"

$Root = $PSScriptRoot
$HardwareId = "ROOT\SimpleAudioSample"
. (Join-Path $Root "signing\TestCert.ps1")

Write-Host "Removing OBS Virtual Mic driver..."

$devcon = Find-KitTool -Name "devcon.exe" -SubFolder "Tools"
if ($devcon) {
    & $devcon remove $HardwareId
}

Get-PnpDevice -ErrorAction SilentlyContinue |
    Where-Object { $_.InstanceId -like "*SimpleAudioSample*" -or $_.FriendlyName -like "*OBS Virtual*" } |
    ForEach-Object {
        Write-Host "Removing device $($_.FriendlyName) ($($_.InstanceId))"
        $_ | Disable-PnpDevice -Confirm:$false -ErrorAction SilentlyContinue
        $_ | Remove-PnpDevice -Confirm:$false -ErrorAction SilentlyContinue
    }

pnputil /enum-drivers | Out-String | Tee-Object -Variable enumOut | Out-Null
$lines = $enumOut -split "`r?`n"
for ($i = 0; $i -lt $lines.Count; $i++) {
    if ($lines[$i] -match "SimpleAudioSample\.inf" -or $lines[$i] -match "OBS Virtual Microphone") {
        for ($j = $i; $j -ge 0; $j--) {
            if ($lines[$j] -match "Published Name:\s+(oem\d+\.inf)") {
                $oem = $Matches[1]
                Write-Host "Deleting $oem"
                pnputil /delete-driver $oem /uninstall /force
                break
            }
        }
    }
}

Write-Host "Removing test-signing certificate..."
Remove-TestCertificates

Write-Host "Uninstall finished."
Write-Host "Test Signing Mode was left as-is. Disable it with: bcdedit /set testsigning off"
