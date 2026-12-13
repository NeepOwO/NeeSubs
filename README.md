# Obs-v-audiodevice

[Русский](#ru) · [English](#en)

<a id="ru"></a>
## Русский

Плагин для Windows передаёт звук из источника, сцены или программного микса OBS в виртуальный микрофон.

<a id="en"></a>
## English

Route audio from an OBS source, scene or program mix to a virtual microphone on Windows.

[OBS plugin](src) · [Driver](driver) · [CMake](CMakeLists.txt)

Исходный проект / Upstream · [obsproject/obs-plugintemplate](https://github.com/obsproject/obs-plugintemplate) · [3e7d7ac3](https://github.com/obsproject/obs-plugintemplate/commit/3e7d7ac3b5342cd7d9b88890b9c70b472d1520fc)

---

<!-- source-docs -->
# OBS Virtual Mic

Windows OBS Studio plugin that sends audio from any source, scene, or the Program mix to a system microphone.

```
OBS source / scene / Program  →  plugin  →  OBS Virtual Cable Input  →  kernel ring  →  OBS Virtual Mic  →  Discord / Zoom / Chrome
```

The plugin is a dock in OBS. The virtual microphone is a WaveRT driver derived from Microsoft's Simple Audio Sample. Other apps see **OBS Virtual Mic** as a normal recording device.

## Requirements

- Windows 10/11 x64
- OBS Studio 30 or newer
- Visual Studio 2022, CMake 3.28+, Qt 6 (plugin)
- Windows Driver Kit (driver)

## Build the plugin

```powershell
cmake --preset windows-x64
cmake --build --preset windows-x64 --config RelWithDebInfo
```

Copy the built `obs-virtual-mic.dll` and the `data` folder into:

`%APPDATA%\obs-studio\plugins\obs-virtual-mic\bin\64bit\`  
`%APPDATA%\obs-studio\plugins\obs-virtual-mic\data\`

The CMake rundir output under `build_x64/rundir/RelWithDebInfo` already uses this layout. You can also point OBS at that rundir with `--plugin-path`.

## Build and install the driver

See [driver/README.md](driver/README.md). Short version:

1. Build `driver/SimpleAudioSample.sln` (x64, Release) with the WDK.
2. From an elevated PowerShell in `driver/`: `.\create-test-cert.ps1` then `.\install.ps1` (creates a test certificate, signs the package, enables Test Mode).
3. Reboot if Test Mode was just enabled, then run `install.ps1` again if the device is missing.

The test certificate is the correct local signing setup. Windows still will not load the driver on a normal Secure Boot PC without Test Mode. Skipping Test Mode requires a paid EV certificate and Microsoft attestation signing (see [driver/README.md](driver/README.md)).

If you do not want to install the driver yet, the plugin can write to any WASAPI playback device (VB-CABLE, VoiceMeeter, etc.). Select that device in the dock, then choose the matching recording endpoint in Discord/Zoom.

## Use

1. Start OBS and open **Docks → Virtual Microphone**.
2. Choose a source (any source with audio), a scene, or **Program (OBS mix)**.
3. Leave the device on **Automatic (OBS Virtual Cable Input)** if the driver is installed, or pick another playback device.
4. Press **Start Virtual Mic**.
5. In Discord, Zoom, Chrome, or Windows Sound settings, set the microphone to **OBS Virtual Mic**.

If Windows made **OBS Virtual Cable Input** the default speakers after driver install, switch default playback back to your real device.

Audio flows only while OBS is running and the dock is started.

## Limitations (v1)

- Windows only
- One virtual microphone
- Sources without audio are not listed
- Unsigned / test-signed driver requires Test Mode (EV + Microsoft attestation needed otherwise)

## License

- Plugin: GPL-2.0-or-later (OBS plugin template)
- Driver: MS-PL (Microsoft Windows driver samples), with loopback changes for this project
