#Requires -RunAsAdministrator
param([string]$PackageDir = "$PSScriptRoot\..\build_driver")
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\signing\TestCert.ps1"
$sign = Find-KitTool -Name signtool.exe
$catalog = "$PSScriptRoot\..\.deps\wdk\c\bin\10.0.26100.0\x86\Inf2Cat.exe"
if (!$sign -or !(Test-Path $catalog) -or !(Test-Path "$PackageDir\SimpleAudioSample.sys")) {
    throw 'Build with driver\build.cmd and install Windows SDK signing tools first.'
}
$cert = Install-TestCertificate
foreach ($ext in 'sys','cat') {
    if ($ext -eq 'cat') {
        & $catalog "/driver:$PackageDir" /os:10_GE_X64 /uselocaltime
        if ($LASTEXITCODE) { throw 'Inf2Cat failed' }
    }
    & $sign sign /fd SHA256 /sm /s My /sha1 $cert.Thumbprint "$PackageDir\SimpleAudioSample.$ext"
    if ($LASTEXITCODE) { throw "Signing $ext failed" }
}
