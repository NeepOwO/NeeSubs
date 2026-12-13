# Shared helpers for the OBS Virtual Mic test-signing certificate.
# Dot-source from create-test-cert.ps1, sign.ps1, install.ps1, uninstall.ps1.

Set-StrictMode -Version Latest

$script:CertSubject = "CN=OBS Virtual Mic Test"
$script:CertFriendlyName = "OBS Virtual Mic Test"
$script:CertStores = @(
    "Cert:\LocalMachine\My",
    "Cert:\LocalMachine\Root",
    "Cert:\LocalMachine\TrustedPublisher"
)

function Get-WindowsKitRoot {
    $kits = Join-Path ${env:ProgramFiles(x86)} "Windows Kits\10"
    if (Test-Path $kits) { return $kits }
    return $null
}

function Find-KitTool {
    param(
        [Parameter(Mandatory = $true)]
        [string] $Name,
        [string] $SubFolder = "bin"
    )

    $root = Get-WindowsKitRoot
    if (-not $root) { return $null }

    $matches = Get-ChildItem (Join-Path $root $SubFolder) -Recurse -Filter $Name -ErrorAction SilentlyContinue |
        Where-Object { $_.DirectoryName -match "\\x64$" } |
        Sort-Object FullName -Descending

    if ($matches) { return $matches[0].FullName }
    return $null
}

function Get-TestCertificate {
    Get-ChildItem Cert:\LocalMachine\My -ErrorAction SilentlyContinue |
        Where-Object {
            $_.Subject -eq $script:CertSubject -or
            $_.FriendlyName -eq $script:CertFriendlyName
        } |
        Sort-Object NotAfter -Descending |
        Select-Object -First 1
}

function Copy-CertificateToStore {
    param(
        [Parameter(Mandatory = $true)]
        [System.Security.Cryptography.X509Certificates.X509Certificate2] $Certificate,
        [Parameter(Mandatory = $true)]
        [string] $StorePath
    )

    $storeName = Split-Path $StorePath -Leaf
    $existing = Get-ChildItem $StorePath -ErrorAction SilentlyContinue |
        Where-Object { $_.Thumbprint -eq $Certificate.Thumbprint }
    if ($existing) { return }

    $store = New-Object System.Security.Cryptography.X509Certificates.X509Store $storeName, "LocalMachine"
    $store.Open("ReadWrite")
    try {
        $store.Add($Certificate)
    } finally {
        $store.Close()
    }
}

function Install-TestCertificate {
    param(
        [string] $ExportDirectory
    )

    $cert = Get-TestCertificate
    if (-not $cert) {
        Write-Host "Creating code-signing certificate '$script:CertFriendlyName'..."
        $cert = New-SelfSignedCertificate `
            -Type CodeSigningCert `
            -Subject $script:CertSubject `
            -FriendlyName $script:CertFriendlyName `
            -CertStoreLocation Cert:\LocalMachine\My `
            -HashAlgorithm SHA256 `
            -KeyExportPolicy Exportable `
            -NotAfter (Get-Date).AddYears(5)

        if (-not $cert) {
            throw "New-SelfSignedCertificate failed."
        }
        Write-Host "Created certificate thumbprint $($cert.Thumbprint)"
    } else {
        Write-Host "Using existing certificate $($cert.Thumbprint)"
    }

    Copy-CertificateToStore -Certificate $cert -StorePath "Cert:\LocalMachine\Root"
    Copy-CertificateToStore -Certificate $cert -StorePath "Cert:\LocalMachine\TrustedPublisher"
    Write-Host "Certificate installed in LocalMachine My, Root, and TrustedPublisher."

    if ($ExportDirectory) {
        if (-not (Test-Path $ExportDirectory)) {
            New-Item -ItemType Directory -Path $ExportDirectory | Out-Null
        }

        $cerPath = Join-Path $ExportDirectory "OBSVirtualMicTest.cer"
        $pfxPath = Join-Path $ExportDirectory "OBSVirtualMicTest.pfx"
        $passwordPath = Join-Path $ExportDirectory "OBSVirtualMicTest.pfx.password.txt"

        Export-Certificate -Cert $cert -FilePath $cerPath -Force | Out-Null
        Write-Host "Exported public certificate: $cerPath"

        if (-not (Test-Path $passwordPath)) {
            $bytes = New-Object byte[] 24
            [System.Security.Cryptography.RandomNumberGenerator]::Create().GetBytes($bytes)
            $passwordText = [Convert]::ToBase64String($bytes)
            Set-Content -Path $passwordPath -Value $passwordText -Encoding ASCII
        } else {
            $passwordText = (Get-Content -Path $passwordPath -Raw).Trim()
        }

        $secure = ConvertTo-SecureString -String $passwordText -Force -AsPlainText
        try {
            Export-PfxCertificate -Cert $cert -FilePath $pfxPath -Password $secure -Force | Out-Null
            Write-Host "Exported private PFX (keep this folder private): $pfxPath"
        } catch {
            Write-Warning "Could not export PFX (certificate key may be non-exportable). Signing will still use the machine store. $_"
        }
    }

    return $cert
}

function Remove-TestCertificates {
    foreach ($storePath in $script:CertStores) {
        Get-ChildItem $storePath -ErrorAction SilentlyContinue |
            Where-Object {
                $_.Subject -eq $script:CertSubject -or
                $_.FriendlyName -eq $script:CertFriendlyName
            } |
            ForEach-Object {
                Write-Host "Removing $($_.Thumbprint) from $storePath"
                $_ | Remove-Item -Force
            }
    }
}

function Find-DriverPackageDir {
    param([string] $Root)

    $dirs = @(
        (Join-Path $Root "package"),
        (Join-Path $Root "x64\Release\package"),
        (Join-Path $Root "x64\Debug\package"),
        (Join-Path $Root "x64\RelWithDebInfo\package"),
        (Join-Path $Root "Package\x64\Release"),
        (Join-Path $Root "Package\x64\Debug")
    )

    foreach ($dir in $dirs) {
        $inf = Join-Path $dir "SimpleAudioSample.inf"
        if (Test-Path $inf) { return (Resolve-Path $dir).Path }
    }

    $found = Get-ChildItem -Path $Root -Recurse -Filter "SimpleAudioSample.inf" -ErrorAction SilentlyContinue |
        Select-Object -First 1
    if ($found) { return $found.Directory.FullName }
    return $null
}

function New-DriverCatalog {
    param(
        [Parameter(Mandatory = $true)]
        [string] $PackageDir
    )

    $inf2cat = Find-KitTool -Name "inf2cat.exe"
    if (-not $inf2cat) {
        throw "inf2cat.exe not found. Install the Windows Driver Kit."
    }

    Write-Host "Building catalog with inf2cat..."
    & $inf2cat /driver:$PackageDir /os:10_X64,11_X64 /verbose
    if ($LASTEXITCODE -ne 0) {
        Write-Host "inf2cat with Win11 SKU failed, retrying 10_X64..."
        & $inf2cat /driver:$PackageDir /os:10_X64 /verbose
        if ($LASTEXITCODE -ne 0) {
            throw "inf2cat failed with exit code $LASTEXITCODE"
        }
    }
}

function Sign-DriverPackage {
    param(
        [Parameter(Mandatory = $true)]
        [string] $PackageDir,
        [Parameter(Mandatory = $true)]
        [System.Security.Cryptography.X509Certificates.X509Certificate2] $Certificate
    )

    $signtool = Find-KitTool -Name "signtool.exe"
    if (-not $signtool) {
        throw "signtool.exe not found. Install the Windows SDK or WDK."
    }

    $sys = Get-ChildItem $PackageDir -Filter "*.sys" | Select-Object -First 1
    if (-not $sys) {
        throw "No .sys file in $PackageDir. Build the WDK package first."
    }

    $catPath = Join-Path $PackageDir "SimpleAudioSample.cat"
    if (-not (Test-Path $catPath)) {
        New-DriverCatalog -PackageDir $PackageDir
    }

    $files = @($sys.FullName)
    if (Test-Path $catPath) { $files += $catPath }

    $timestampServers = @(
        "http://timestamp.digicert.com",
        "http://timestamp.sectigo.com"
    )

    foreach ($file in $files) {
        Write-Host "Signing $file"
        $signed = $false
        foreach ($server in $timestampServers) {
            & $signtool sign /v /fd SHA256 /td SHA256 /tr $server /s LocalMachine /sha1 $Certificate.Thumbprint $file
            if ($LASTEXITCODE -eq 0) {
                $signed = $true
                break
            }
        }
        if (-not $signed) {
            Write-Warning "Timestamp servers failed; signing without a timestamp."
            & $signtool sign /v /fd SHA256 /s LocalMachine /sha1 $Certificate.Thumbprint $file
            if ($LASTEXITCODE -ne 0) {
                throw "signtool failed for $file (exit $LASTEXITCODE)"
            }
        }
    }

    Write-Host "Verifying signatures..."
    foreach ($file in $files) {
        & $signtool verify /v /pa $file
        if ($LASTEXITCODE -ne 0) {
            Write-Warning "signtool verify returned $LASTEXITCODE for $file (expected for test-signed kernel files until Test Mode is on)."
        }
    }
}

function Enable-TestSigningMode {
    $current = bcdedit /enum "{current}" 2>$null | Out-String
    if ($current -match "testsigning\s+Yes") {
        Write-Host "Test Signing is already enabled."
        return $false
    }

    Write-Host "Enabling Test Signing Mode (kernel test certificates require it on Windows 10/11)..."
    bcdedit /set testsigning on | Out-Host
    return $true
}
