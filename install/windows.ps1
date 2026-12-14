param([ValidateSet('Release','RelWithDebInfo')][string]$Configuration = 'Release')
$ErrorActionPreference = 'Stop'
Push-Location (Split-Path $PSScriptRoot)
try {
    $package = '.deps\VBCABLE_Driver_Pack46.zip'
    New-Item -ItemType Directory -Force .deps,dist | Out-Null
    if (!(Test-Path $package)) {
        Invoke-WebRequest -UseBasicParsing https://download.vb-audio.com/Download_CABLE/VBCABLE_Driver_Pack46.zip -OutFile $package
    }
    if ((Get-FileHash $package).Hash -ne 'BC44E8974191A5A2427D6C979E2DAB08DBB09925F3F435DFA2F0BA3E45B6EB90') {
        throw 'Unexpected VB-CABLE archive. Check the upstream release before updating the hash.'
    }
    Expand-Archive -LiteralPath $package -DestinationPath .deps\vb-verify -Force
    foreach ($file in 'VBCABLE_Setup_x64.exe','vbaudio_cable64_win10.cat') {
        $signature = Get-AuthenticodeSignature ".deps\vb-verify\$file"
        if ($signature.Status -ne 'Valid') { throw "Invalid signature on $file" }
    }
    & "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /target:winexe /platform:x64 /codepage:65001 /optimize+ /win32manifest:install\setup.manifest /out:dist\NeeSubs-Setup.exe /r:System.IO.Compression.dll /r:System.IO.Compression.FileSystem.dll "/resource:$package,vbcable" "/resource:build_x64\$Configuration\obs-virtual-mic.dll,plugin" /resource:data\locale\ru-RU.ini,ru /resource:data\locale\en-US.ini,en install\Setup.cs install\Endpoint.cs
    if ($LASTEXITCODE) { throw 'Installer compilation failed' }
} finally { Pop-Location }
