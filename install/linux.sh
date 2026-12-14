#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
command -v pactl >/dev/null
systemctl --user is-active --quiet pipewire.service
config="$(printenv XDG_CONFIG_HOME || echo "$HOME/.config")"
dest="${XDG_DATA_HOME:-$HOME/.local/share}/obs-studio/plugins/obs-virtual-mic"
lib=$(find build_x86_64 -name obs-virtual-mic.so -type f -print -quit)
test -n "$lib"
install -Dm755 "$lib" "$dest/obs-virtual-mic.so"
mkdir -p "$dest/data"
cp -R data/locale "$dest/data/"
install -Dm644 install/obs-virtual-mic.conf "$config/pipewire/pipewire.conf.d/90-obs-virtual-mic.conf"
systemctl --user restart pipewire.service pipewire-pulse.service
for i in {1..15}; do
  if pactl list short sources | awk '$2=="obs_virtual_mic"{found=1} END{exit !found}' &&
     pactl list short sinks | awk '$2=="obs_virtual_mic_input"{found=1} END{exit !found}'; then
    echo "Installed NeeSubs"
    exit 0
  fi
  sleep 1
done
echo "PipeWire endpoints missing" >&2
exit 1
