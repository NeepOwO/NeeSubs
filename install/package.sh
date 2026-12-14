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
    lib=build_x86_64/obs-virtual-mic.so
    file "$lib" | grep 'x86-64'
    nm -D "$lib" | grep ' T obs_module_load$'
    ldd "$lib" | tee /tmp/neesubs-libs.txt
    if grep 'not found' /tmp/neesubs-libs.txt; then exit 1; fi
    mkdir -p "$out/build_x86_64"
    cp "$lib" "$out/build_x86_64/"
    cp -R data "$out/"
    cp install/{linux.sh,obs-virtual-mic.conf} "$out/install/"
    bash -n "$out/install/linux.sh"
    ;;
  macos-universal)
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
