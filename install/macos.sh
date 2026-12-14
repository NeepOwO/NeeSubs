#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
plugin=$(find build_macos -name obs-virtual-mic.plugin -type d -print -quit)
test -n "$plugin"
hal="$PWD/OBSVirtualMic.driver"
if [[ ! -d "$hal" ]]; then
  work=$(mktemp -d)
  trap 'rm -rf "$work"' EXIT
  bash install/build-hal.sh "$work"
  hal="$work/OBSVirtualMic.driver"
fi
codesign --verify "$hal"
sudo ditto "$hal" /Library/Audio/Plug-Ins/HAL/OBSVirtualMic.driver
sudo chown -R root:wheel /Library/Audio/Plug-Ins/HAL/OBSVirtualMic.driver
ditto "$plugin" "$HOME/Library/Application Support/obs-studio/plugins/obs-virtual-mic.plugin"
echo "Restart macOS to load OBS Virtual Mic."
