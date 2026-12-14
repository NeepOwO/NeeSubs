# NeeSubs

**English** · [Русский](README.ru.md) · [日本語](README.ja.md)

NeeSubs mixes selected OBS Studio audio sources into a virtual microphone. It can also show live captions in the original language and up to three translations on your stream.

**[Download the Windows x64 installer](https://github.com/NeepOwO/NeeSubs/releases/latest/download/NeeSubs-Setup.exe)** · [Releases](https://github.com/NeepOwO/NeeSubs/releases)

## Start on Windows

1. Close OBS Studio 33 and run **NeeSubs-Setup.exe**. Leave **Install VB-CABLE (optional)** checked for virtual audio output. If the driver is already installed, setup skips it. Restart Windows after a new driver installation.
2. Open **Docks → NeeSubs** in OBS. Select one or more sources or the program mix. Start the microphone and choose **CABLE Output (VB-Audio Virtual Cable)** in your calling or recording app.
3. Chrome opens minimized by default. Open **Live captions · Chrome** to grant microphone permission, choose languages and adjust the layout. Cloud recognition may send audio to Google. Without VB-CABLE you can select a microphone manually in Chrome for captions.
4. Choose **Add captions to scene** when you want them on screen. In Studio Mode this targets the preview scene. A full line stays visible for 1.5 seconds before the next words appear. Adjust **Hold full line** in the appearance settings.

You can start the microphone with a stream and disable automatic Chrome launch independently. Upgrading from OBS Virtual Mic keeps its internal plugin ID and settings.

## Build and test

The Windows build targets OBS Studio 33.0.1. Use Visual Studio 2022 and CMake 3.28 or newer. The first build downloads dependencies.

~~~powershell
cmake --preset windows-x64
cmake --build --preset windows-x64 --config Release
.\tests\run.cmd
.\install\windows.ps1
~~~

For browser tests, install Chrome and Python Playwright, then run `python tests/captions.py` and `python tests/pagination.py`. They simulate speech and translation.

Linux and macOS require local builds. See the [Linux installer](install/linux.sh), [macOS installer](install/macos.sh) and [detailed build guide in Russian](README.ru.md). These platforms still need native testing. The [original driver guide](README.original.md) covers the earlier Windows prototype.

## Projects used

| Project | Role in NeeSubs |
| --- | --- |
| [OBS Studio](https://github.com/obsproject/obs-studio) | Audio capture and dock API |
| [OBS Plugin Template](https://github.com/obsproject/obs-plugintemplate/tree/3e7d7ac3b5342cd7d9b88890b9c70b472d1520fc) | Project structure and build scripts |
| [Qt 6](https://www.qt.io/) | Dock controls and the local HTTP server |
| [miniaudio 0.11.26](https://github.com/mackron/miniaudio/tree/0.11.26) | Audio output to the virtual device |
| [VB-CABLE by VB-Audio](https://www.vb-cable.com/) | Optional Windows audio driver |
| [PipeWire](https://pipewire.org/) | Linux virtual audio endpoints via pipewire-pulse |
| [BlackHole](https://github.com/ExistentialAudio/BlackHole/tree/6008d295ff00c8b57412a23564619963f4ecbeac) | macOS audio driver built locally |
| [Microsoft Simple Audio Sample](https://github.com/microsoft/Windows-driver-samples/tree/main/audio/simpleaudiosample) | Basis of the experimental [driver](driver), separate from the installer |
| [jimakuChan v2 · Ryota Nishimura](https://github.com/sayonari/jimakuChan/tree/8de904808a30a82670aef45cc713fecea1e8e260/v2) | Adapted caption UI, recognition, translation and overlay |
| [goodBadWordlist](https://github.com/sayonari/goodBadWordlist) | Optional language-specific word filters |
| [obs-browser](https://github.com/obsproject/obs-browser) | Renders captions in a browser source |
| [Google Chrome](https://www.google.com/chrome/) | Web Speech API and built-in Translator API |
| [Google Fonts](https://fonts.google.com/) | Optional web fonts |
| [Playwright](https://github.com/microsoft/playwright-python) | Browser tests |

VB-CABLE is a donationware, all participations are welcome. [VB-Audio · Licensing and support](https://vb-audio.com/Services/licensing.htm)

[NeeSubs · GPL](LICENSE) · [jimakuChan · MIT](src/jimaku/LICENSE) · [NOTICE](src/jimaku/NOTICE.txt) · [Microsoft · MS-PL](driver/LICENSE)
