#!/bin/sh
# Build every form of the app icon from assets/Bloodcast.icon. Only needed after changing it.
#
# Needs Macbuild (https://github.com/ChloeVPin/Macbuild). ICTOOL can name Icon Composer's ictool.
set -eu
cd "$(dirname "$0")/.."
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
SET="$TMP/Bloodcast.iconset"
mkdir "$SET"
clang -fobjc-arc -framework AppKit scripts/make-icon.m -o "$TMP/make-icon"

# draw RENDITION BODY SIZE OUT: BODY pixels of icon on a SIZE pixel canvas.
draw() {
    set -- "$@" "$TMP/body.png"
    if [ -n "${ICTOOL:-}" ]; then run() { "$ICTOOL" "$@"; }; else run() { macbuild ictool "$@"; }; fi
    run assets/Bloodcast.icon --export-image --output-file "$5" --platform macOS --rendition "$1" \
        --width "$2" --height "$2" --scale 1 >/dev/null
    "$TMP/make-icon" "$5" "$3" "$4"
}
draw Default 14 16 "$SET/icon_16x16.png"
draw Default 26 32 "$SET/icon_32x32.png"
draw Default 52 64 "$SET/icon_32x32@2x.png"
draw Default 104 128 "$SET/icon_128x128.png"
draw Default 206 256 "$SET/icon_256x256.png"
draw Default 412 512 "$SET/icon_512x512.png"
draw Default 824 1024 "$SET/icon_512x512@2x.png"
cp "$SET/icon_32x32.png" "$SET/icon_16x16@2x.png"
cp "$SET/icon_256x256.png" "$SET/icon_128x128@2x.png"
cp "$SET/icon_512x512.png" "$SET/icon_256x256@2x.png"
iconutil -c icns "$SET" -o assets/Bloodcast.icns
cp "$SET/icon_512x512.png" assets/icon.png
echo "wrote assets/Bloodcast.icns and icon.png"

# The layered Liquid Glass icon. It is kept in the project, so building the app needs no Xcode.
macbuild icon assets/Bloodcast.icon "$TMP/layered"
cp "$TMP/layered/Assets.car" assets/Assets.car
echo "wrote assets/Assets.car"
