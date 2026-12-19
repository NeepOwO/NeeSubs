# NeeSubs

[English](README.md) · [Русский](README.ru.md) · **日本語**

NeeSubs は OBS Studio で選択した音声ソースをミックスし、仮想マイクに出力します。配信画面には音声認識の原文と最大 3 言語の翻訳を表示できます。

**[Windows x64 用インストーラー](https://github.com/NeepOwO/NeeSubs/releases/latest/download/NeeSubs-Setup.exe)**

## Windows での使い方

1. OBS Studio 33 を終了し、NeeSubs-Setup.exe を実行します。仮想マイクを使う場合は **Install VB-CABLE (optional)** を選びます。既に導入済みの場合はスキップされます。ドライバーを新規導入したら Windows を再起動します。
2. OBS の「ドック」から **NeeSubs** を開き、音声ソースまたは番組全体のミックスを選択します。マイクを開始し、通話アプリでは **CABLE Output (VB-Audio Virtual Cable)** を選びます。
3. 更新時は以前の字幕ウィンドウを一度閉じてください。マイクを再起動すると、既存のウィンドウを再利用します。通信が一時的に切れた場合は自動で再接続します。手動で停止した場合は停止状態を維持します。Chrome の字幕画面でマイクの使用を許可し、認識言語と翻訳先を設定します。クラウド認識では音声が Google に送信される場合があります。
4. **Add captions to scene** でシーンに字幕を追加します。長い字幕は行の幅に合わせて分割され、既定では 1.5 秒後に続きが表示されます。

## Linux と macOS

OBS を終了してアーカイブを展開し、展開先でコマンドを実行します。

- [Ubuntu 26.04 x86_64](https://github.com/NeepOwO/NeeSubs/releases/download/v0.4.4/NeeSubs-0.4.4-linux-x86_64.tar.gz) では `bash install/linux.sh` を実行します。PipeWire、pipewire-pulse、pactl が必要です。音声サービスが再起動します。
- [macOS Universal](https://github.com/NeepOwO/NeeSubs/releases/download/v0.4.4/NeeSubs-0.4.4-macos-universal.tar.gz) では `bash install/macos.sh` を実行し、Mac を再起動します。Intel と Apple Silicon に対応しています。ドライバーの導入には管理者権限が必要です。アドホック署名のみで Apple の公証を受けていないため、読み込みがブロックされる場合があります。

実機での音声転送は未確認です。[ビルド手順（ロシア語）](README.ru.md)

## 使用プロジェクト

| プロジェクト | 用途 |
| --- | --- |
| [OBS Studio](https://github.com/obsproject/obs-studio) | 音声キャプチャとドック API |
| [OBS Plugin Template](https://github.com/obsproject/obs-plugintemplate/tree/3e7d7ac3b5342cd7d9b88890b9c70b472d1520fc) | プロジェクト構成とビルドスクリプト |
| [Qt 6](https://www.qt.io/) | ドックの UI とローカル HTTP サーバー |
| [miniaudio 0.11.26](https://github.com/mackron/miniaudio/tree/0.11.26) | 仮想デバイスへの音声出力 |
| [VB-CABLE by VB-Audio](https://www.vb-cable.com/) | Windows 用のオプションドライバー |
| [PipeWire](https://pipewire.org/) | Linux の仮想入出力と pipewire-pulse |
| [BlackHole](https://github.com/ExistentialAudio/BlackHole/tree/6008d295ff00c8b57412a23564619963f4ecbeac) | macOS 用ドライバーのローカルビルド |
| [Microsoft Simple Audio Sample](https://github.com/microsoft/Windows-driver-samples/tree/main/audio/simpleaudiosample) | インストーラーに含まれない実験用[ドライバー](driver)のベース |
| [jimakuChan v2 · Ryota Nishimura](https://github.com/sayonari/jimakuChan/tree/8de904808a30a82670aef45cc713fecea1e8e260/v2) | 字幕 UI、音声認識、翻訳、オーバーレイのベース |
| [goodBadWordlist](https://github.com/sayonari/goodBadWordlist) | 言語別のフィルター辞書 |
| [obs-browser](https://github.com/obsproject/obs-browser) | ブラウザソースでの字幕表示 |
| [Google Chrome](https://www.google.com/chrome/) | Web Speech API と組み込みの Translator API |
| [Google Fonts](https://fonts.google.com/) | ウェブフォント |
| [Playwright](https://github.com/microsoft/playwright-python) | ブラウザテスト |

VB-CABLE is a donationware, all participations are welcome. [VB-Audio · Licensing and support](https://vb-audio.com/Services/licensing.htm)

[NeeSubs · GPL](LICENSE) · [jimakuChan · MIT](src/jimaku/LICENSE) · [NOTICE](src/jimaku/NOTICE.txt) · [Microsoft · MS-PL](driver/LICENSE)
