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
            $_.Subject -eq $script:CertSubject -and $_.HasPrivateKey -and $_.NotAfter -gt (Get-Date)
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
            -KeyExportPolicy NonExportable `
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
        Export-Certificate -Cert $cert -FilePath $cerPath -Force | Out-Null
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
