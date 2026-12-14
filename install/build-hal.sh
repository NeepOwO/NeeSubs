#!/usr/bin/env bash
set -euo pipefail
out="$1"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
rev=6008d295ff00c8b57412a23564619963f4ecbeac
git clone --no-checkout https://github.com/ExistentialAudio/BlackHole.git "$work/driver"
git -C "$work/driver" archive --format=tar.gz --prefix=BlackHole/ -o "$out/BlackHole-source.tar.gz" "$rev"
(
  cd "$work/driver"
  git checkout --detach "$rev"
  bundle=com.obsvirtualmic.audio
  sed -i '' -e 's/"BlackHole"$/"OBSVirtualMic"/' \
    -e 's/"audio.existential.BlackHole2ch"/"com.obsvirtualmic.audio"/' \
    -e '/^#define *kDevice_Name /s/kDriver_Name ".*"/"OBS Virtual Mic"/' BlackHole/BlackHole.c
  grep -q 'kDevice_Name .*"OBS Virtual Mic"' BlackHole/BlackHole.c
  xcodebuild -project BlackHole.xcodeproj -target BlackHole -configuration Release \
    CONFIGURATION_BUILD_DIR="$PWD/build" PRODUCT_BUNDLE_IDENTIFIER="$bundle" \
    CODE_SIGNING_ALLOWED=NO ARCHS="arm64 x86_64" ONLY_ACTIVE_ARCH=NO
  hal=build/BlackHole.driver
  plutil -convert xml1 "$hal/Contents/Info.plist"
  sed -i '' "s/e395c745-4eea-4d94-bb92-46224221047c/10e9289a-93bc-4030-8d61-14a2a502020e/g" "$hal/Contents/Info.plist"
  codesign --force --sign - "$hal"
  ditto "$hal" "$out/OBSVirtualMic.driver"
  cp LICENSE "$out/BlackHole-LICENSE"
)
