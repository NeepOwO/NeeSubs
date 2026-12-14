#Requires -RunAsAdministrator
param([switch]$RemoveTestCertificate)
$ErrorActionPreference = 'Stop'
if (Get-Process obs64 -ErrorAction SilentlyContinue) { throw 'Close OBS before uninstalling.' }
Get-PnpDevice -Class MEDIA | Where-Object { $_.HardwareID -contains 'ROOT\OBSVirtualMic' } | ForEach-Object {
    & pnputil.exe /remove-device $_.InstanceId
    if ($LASTEXITCODE -notin 0,3010) { throw 'Could not remove OBS Virtual Mic.' }
}
$target = "$env:ProgramData\obs-studio\plugins\obs-virtual-mic"
foreach ($file in 'obs-virtual-mic.dll','bin\64bit\obs-virtual-mic.dll','data\locale\en-US.ini','data\locale\ru-RU.ini') {
    $path = Join-Path $target $file
    if (Test-Path -LiteralPath $path) { Remove-Item -LiteralPath $path }
}
if ($RemoveTestCertificate) {
    . "$PSScriptRoot\signing\TestCert.ps1"
    Remove-TestCertificates
}
