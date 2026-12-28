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
VERSION=$(sed -n 's/^ *version: "\(.*\)"$/\1/p' package.blood)
[ -n "$VERSION" ] || { echo "make-app.sh: package.blood has no version" >&2; exit 1; }
# The packages named in package.lock, checked against its hashes. Quick when they are there already.
blood pkg fetch
# The oldest macOS that Bloodcast runs on, for the executable and for Info.plist below.
export MACOSX_DEPLOYMENT_TARGET=15.0
blood build --release --opt s
# The same for Intel. Blood 0.0.23 can only link that as one piece.
blood build --release --opt s --target x86_64-apple-macosx15.0 --lto=full -o bloodcast-intel
APP=dist/Bloodcast.app
# Start from nothing: a file left from an older build would be signed and shipped too.
rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
lipo -create bloodcast bloodcast-intel -output "$APP/Contents/MacOS/bloodcast"
cp assets/Bloodcast.icns "$APP/Contents/Resources/Bloodcast.icns"
cp LICENSE THIRD_PARTY.md "$APP/Contents/Resources/"
cp -R licenses "$APP/Contents/Resources/"
# The layered icon that macOS shows. The .icns is for tools that only read that.
cp assets/Assets.car "$APP/Contents/Resources/Assets.car"
cat > "$APP/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleExecutable</key><string>bloodcast</string>
    <key>CFBundleIconFile</key><string>Bloodcast</string>
    <key>CFBundleIconName</key><string>AppIcon</string>
    <key>CFBundleIdentifier</key><string>io.github.chloevpin.bloodcast</string>
    <key>CFBundleName</key><string>Bloodcast</string>
    <key>CFBundlePackageType</key><string>APPL</string>
    <key>CFBundleShortVersionString</key><string>$VERSION</string>
    <key>CFBundleURLTypes</key><array><dict><key>CFBundleURLName</key><string>io.github.chloevpin.bloodcast</string><key>CFBundleURLSchemes</key><array><string>bloodcast</string></array></dict></array>
    <key>CFBundleVersion</key><string>$VERSION</string>
    <key>LSMinimumSystemVersion</key><string>$MACOSX_DEPLOYMENT_TARGET</string>
    <key>LSUIElement</key><true/>
    <key>NSAppleEventsUsageDescription</key><string>Bloodcast uses this for the system actions you choose, such as Empty Trash, Dark Mode and Restart.</string>
    <key>NSDesktopFolderUsageDescription</key><string>Bloodcast shows your files and screenshots, and reads the text in screenshots on this Mac.</string>
    <key>NSDocumentsFolderUsageDescription</key><string>Bloodcast shows your files and screenshots, and reads the text in screenshots on this Mac.</string>
    <key>NSDownloadsFolderUsageDescription</key><string>Bloodcast shows your files and screenshots, and reads the text in screenshots on this Mac.</string>
    <key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
PLIST
codesign --force --options runtime --entitlements scripts/bloodcast.entitlements --sign "${BLOODCAST_SIGN_ID:--}" "$APP"
codesign --verify --strict "$APP"
echo "built $APP $VERSION"
