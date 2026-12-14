#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
platform=$1
version=$(jq -er .version buildspec.json)
name="NeeSubs-$version-$platform"
out="$PWD/dist/$name"
mkdir -p "$out/install" "$out/src/jimaku"
cp LICENSE README*.md "$out/"
cp src/jimaku/{LICENSE,NOTICE.txt} "$out/src/jimaku/"
case "$platform" in
  linux-x86_64)
    cat > "$out/INSTALL.txt" <<'EOF'
NeeSubs for native OBS Studio 33 on Ubuntu 26.04 x86_64
Close OBS and finish audio calls. Install PipeWire, pipewire-pulse and pactl.
Open a terminal in this extracted folder and run
  bash install/linux.sh
This installs the plugin for your user and restarts the user audio services.
Open OBS, choose Docks > NeeSubs and select your sources.
EOF
    lib=build_x86_64/obs-virtual-mic.so
    file "$lib" | grep 'x86-64'
    nm -D "$lib" | grep ' T obs_module_load$'
    ldd "$lib" | tee "${RUNNER_TEMP:-$PWD/dist}/neesubs-libs.txt"
    if grep 'not found' "${RUNNER_TEMP:-$PWD/dist}/neesubs-libs.txt"; then exit 1; fi
    mkdir -p "$out/build_x86_64"
    cp "$lib" "$out/build_x86_64/"
    cp -R data "$out/"
    cp install/{linux.sh,obs-virtual-mic.conf} "$out/install/"
    bash -n "$out/install/linux.sh"
    ;;
  macos-universal)
    cat > "$out/INSTALL.txt" <<'EOF'
NeeSubs for OBS Studio 33 on macOS, Intel and Apple Silicon
Close OBS. Open Terminal in this extracted folder and run
  bash install/macos.sh
The installer copies the OBS plugin to your user account and installs an
OBS Virtual Mic HAL driver system-wide with sudo. Restart macOS afterwards.
The binaries are ad-hoc signed, without Apple Developer ID or notarization.
macOS security settings may block loading them.
EOF
    mkdir -p "$out/build_macos"
    plugin="$out/build_macos/obs-virtual-mic.plugin"
    ditto build_macos/rundir/Release/obs-virtual-mic.plugin "$plugin"
    codesign --force --sign - "$plugin"
    binary="$plugin/Contents/MacOS/obs-virtual-mic"
    lipo "$binary" -verify_arch x86_64 arm64
    otool -L "$binary"
    test -f "$plugin/Contents/Resources/locale/en-US.ini"
    cp install/{macos.sh,build-hal.sh} "$out/install/"
    bash install/build-hal.sh "$out"
    lipo "$out/OBSVirtualMic.driver/Contents/MacOS/BlackHole" -verify_arch x86_64 arm64
    codesign --verify "$plugin"
    codesign --verify "$out/OBSVirtualMic.driver"
    bash -n "$out/install/macos.sh"
    ;;
  *) exit 2 ;;
esac
COPYFILE_DISABLE=1 tar -C dist -czf "dist/$name.tar.gz" "$name"
