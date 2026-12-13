# OBS Virtual Mic driver

This folder is a WaveRT virtual audio adapter derived from the
[Microsoft Simple Audio Sample](https://github.com/microsoft/Windows-driver-samples/tree/main/audio/simpleaudiosample)
(MS-PL). It exposes two endpoints connected by a kernel ring buffer:

- **OBS Virtual Cable Input** — playback device. The OBS plugin writes here via WASAPI.
- **OBS Virtual Mic** — recording device. Discord, Zoom, Chrome, and other apps can select it as a microphone.

## Build

Requirements:

- Visual Studio 2022
- [Windows Driver Kit (WDK)](https://learn.microsoft.com/windows-hardware/drivers/download-the-wdk)
- Matching Windows SDK

Open `SimpleAudioSample.sln`, set configuration to **Release** and platform to **x64**, then build the **package** project.

The built INF/SYS/CAT files are under a `package` folder next to the solution output (for example `x64\Release\package`).

## Sign and install (Test Mode)

Windows 10/11 will not load an unsigned kernel driver. This repo creates a **test code-signing certificate**, signs the `.sys` / `.cat`, and installs it into Trusted Root + Trusted Publishers. That is the correct local development flow. It still requires **Test Signing Mode** unless you pay for an EV certificate and submit the driver to Microsoft for attestation signing.

From an elevated PowerShell in `driver/`:

```powershell
powershell -ExecutionPolicy Bypass -File .\create-test-cert.ps1
```

Build `SimpleAudioSample.sln` (x64, Release) with the WDK, then:

```powershell
powershell -ExecutionPolicy Bypass -File .\install.ps1
```

`install.ps1` will create the cert if needed, sign the package (`signtool` + `inf2cat`), enable Test Mode, and install the device. If Test Mode was just turned on, reboot and run `install.ps1` again.

To sign without installing:

```powershell
powershell -ExecutionPolicy Bypass -File .\sign.ps1
```

The private key is exported to `certs/OBSVirtualMicTest.pfx` (gitignored). Remove the driver and test cert with `uninstall.ps1`.

You should then see **OBS Virtual Cable Input** under playback devices and **OBS Virtual Mic** under recording devices.

### Production signing (no Test Mode)

To load the driver on other PCs without Test Mode you need:

1. An **EV code-signing certificate** from a CA such as DigiCert or Sectigo (hardware token, organization verification, paid).
2. A [Microsoft Partner Center / Hardware Dev Center](https://partner.microsoft.com/dashboard/hardware) account.
3. Attestation (or WHQL) signing of the driver package by Microsoft.

A homemade or self-signed certificate cannot replace that on Windows 10/11 x64 with Secure Boot.

If Windows switches the default speakers to **OBS Virtual Cable Input**, set your real headphones/speakers back as the default playback device. Other apps should use **OBS Virtual Mic** as the microphone.

Do not enable Test Signing on a machine you use for banking, corporate VPN, or similar workloads if your security policy forbids it.
