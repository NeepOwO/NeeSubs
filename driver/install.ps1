#Requires -RunAsAdministrator
param([switch]$TestDriver)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$driver = "$root\build_driver"
$dll = "$root\build_x64\RelWithDebInfo\obs-virtual-mic.dll"
$target = "$env:ProgramData\obs-studio\plugins\obs-virtual-mic"
$id = 'ROOT\OBSVirtualMic'

foreach ($path in $dll,"$root\data\locale","$driver\register.exe","$driver\SimpleAudioSample.inf","$driver\SimpleAudioSample.sys","$driver\SimpleAudioSample.cat") {
    if (!(Test-Path -LiteralPath $path)) { throw "Missing $path" }
}
if ($TestDriver) {
    $options = (Get-ItemProperty 'HKLM:\SYSTEM\CurrentControlSet\Control').SystemStartOptions
    if ($options -notmatch '\bTESTSIGNING\b') { throw 'Test signing is not active. No settings changed.' }
    if (Get-Process obs64 -ErrorAction SilentlyContinue) { throw 'Close OBS before installing.' }
    & "$PSScriptRoot\sign.ps1" -PackageDir $driver
}
$sig = Get-AuthenticodeSignature "$driver\SimpleAudioSample.cat"
if ($sig.Status -ne 'Valid' -or (!$TestDriver -and $sig.SignerCertificate.Subject -notmatch 'O=Microsoft Corporation')) {
    throw 'A Microsoft-signed driver package is required for normal installation.'
}
if (Get-Process obs64 -ErrorAction SilentlyContinue) { throw 'Close OBS before installing.' }
$existing = Get-PnpDevice -Class MEDIA -PresentOnly | Where-Object { $_.HardwareID -contains $id }
$action = if ($existing) { 'update' } else { 'create' }
& "$driver\register.exe" "$driver\SimpleAudioSample.inf" $action
$restart = $LASTEXITCODE -eq 3010
if ($LASTEXITCODE -and !$restart) { throw 'Windows rejected the device or driver.' }
if (!$restart) {
    for ($i=0; $i -lt 15; $i++) {
        $mic = Get-PnpDevice -Class AudioEndpoint -PresentOnly | Where-Object {
            $_.InstanceId -like 'SWD\MMDEVAPI\{0.0.1.*' -and $_.FriendlyName -like '*OBS Virtual Mic*' -and $_.Status -eq 'OK'
        }
        if ($mic) { break }
        Start-Sleep -Seconds 1
    }
    if (!$mic) { throw 'Recording endpoint did not appear. Check Device Manager.' }
}
New-Item -ItemType Directory -Force -Path "$target\data" | Out-Null
Copy-Item $dll "$target" -Force
Copy-Item "$root\data\locale" "$target\data" -Recurse -Force
if ($restart) { Write-Warning 'Restart Windows to complete device installation.' }
else { Write-Host "Installed OBS Virtual Mic: $($mic.FriendlyName)" }
