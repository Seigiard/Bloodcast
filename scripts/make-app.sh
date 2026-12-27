#!/bin/sh
# Build Bloodcast and wrap it in dist/Bloodcast.app.
#
# It is signed ad hoc unless BLOODCAST_SIGN_ID names a signing identity. macOS ties the permission
# to paste to the signature, so an ad hoc build has to be allowed again after every rebuild.
#
# The hardened runtime keeps other programs from loading code into Bloodcast and borrowing its
# permissions. The one entitlement lets the system actions talk to Finder and System Events.
set -eu
cd "$(dirname "$0")/.."
# The packages named in package.lock, checked against its hashes. Quick when they are there already.
blood pkg fetch
# The oldest macOS that Bloodcast runs on, for the executable and for Info.plist below.
export MACOSX_DEPLOYMENT_TARGET=15.0
blood build --release --opt s
APP=dist/Bloodcast.app
VERSION=$(sed -n 's/^ *version: "\(.*\)"$/\1/p' package.blood)
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
cp bloodcast "$APP/Contents/MacOS/bloodcast"
cp assets/Bloodcast.icns "$APP/Contents/Resources/Bloodcast.icns"
cp LICENSE THIRD_PARTY.md "$APP/Contents/Resources/"
cp -R licenses "$APP/Contents/Resources/"
# The layered icon that macOS shows. The .icns is for tools that only read that.
rm -f "$APP/Contents/Resources/Assets.car"
ICON_NAME=
if [ -f assets/Assets.car ]; then
    cp assets/Assets.car "$APP/Contents/Resources/Assets.car"
    ICON_NAME='<key>CFBundleIconName</key><string>AppIcon</string>'
fi
cat > "$APP/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleExecutable</key><string>bloodcast</string>
    <key>CFBundleIconFile</key><string>Bloodcast</string>
    $ICON_NAME
    <key>CFBundleIdentifier</key><string>io.github.chloevpin.bloodcast</string>
    <key>CFBundleName</key><string>Bloodcast</string>
    <key>CFBundlePackageType</key><string>APPL</string>
    <key>CFBundleShortVersionString</key><string>$VERSION</string>
    <key>LSMinimumSystemVersion</key><string>$MACOSX_DEPLOYMENT_TARGET</string>
    <key>LSUIElement</key><true/>
    <key>NSAppleEventsUsageDescription</key><string>Bloodcast uses this for the system actions you choose, such as Empty Trash, Dark Mode and Restart.</string>
    <key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
PLIST
codesign --force --options runtime --entitlements scripts/bloodcast.entitlements --sign "${BLOODCAST_SIGN_ID:--}" "$APP"
codesign --verify --strict "$APP"
echo "built $APP $VERSION"
