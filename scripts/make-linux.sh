#!/bin/sh
# Build Bloodcast for the Linux that this runs on, and pack it twice into dist/: as a .deb, and as a .tar.gz whose
# install.sh puts it into ~/.local.
#
# On Ubuntu 24.04 this needs clang-19, wayland-protocols and the packages that libs in package.blood come from.
set -eu
cd "$(dirname "$0")/.."
VERSION=$(sed -n 's/^ *version: "\(.*\)"$/\1/p' package.blood)
[ -n "$VERSION" ] || { echo "make-linux.sh: package.blood has no version" >&2; exit 1; }
MACHINE=$(uname -m)
export BLOOD_CC="$PWD/scripts/cc-linux.sh"
# Relocations that are packed need glibc 2.36.
export BLOOD_NO_RELR=1
blood pkg fetch
blood build --release --opt s
NAME="bloodcast-$VERSION-linux-$MACHINE"
ROOT=dist/linux/usr
# Start from nothing: a file left from an older build would ship too.
rm -rf dist/linux "dist/$NAME"
install -Dsm755 bloodcast "$ROOT/bin/bloodcast"
install -Dm644 assets/linux/bloodcast.desktop "$ROOT/share/applications/bloodcast.desktop"
install -Dm644 assets/icon.png "$ROOT/share/icons/hicolor/512x512/apps/bloodcast.png"
install -Dm644 assets/linux/Inter.ttf "$ROOT/share/bloodcast/Inter.ttf"
install -Dm644 assets/linux/bloodcast-symbolic.svg "$ROOT/share/icons/hicolor/symbolic/apps/bloodcast-symbolic.svg"
install -Dm644 -t "$ROOT/share/doc/bloodcast" LICENSE THIRD_PARTY.md
install -Dm644 -t "$ROOT/share/doc/bloodcast/licenses" licenses/*

cp -R "$ROOT" "dist/$NAME"
cat > "dist/$NAME/install.sh" <<'INSTALL'
#!/bin/sh
# Install Bloodcast for yourself, into ~/.local. With --remove, take it away again. Your settings stay.
set -eu
cd "$(dirname "$0")"
TO="${XDG_DATA_HOME:-$HOME/.local/share}"
BIN="$HOME/.local/bin"
[ ! -x "$BIN/bloodcast" ] || "$BIN/bloodcast" quit || true
if [ "${1:-}" = --remove ]; then
    [ ! -x "$BIN/bloodcast" ] || "$BIN/bloodcast" --give-back || true
    rm -rf "$BIN/bloodcast" "${XDG_CONFIG_HOME:-$HOME/.config}/autostart/bloodcast.desktop" "$TO/applications/bloodcast.desktop" "$TO/icons/hicolor/512x512/apps/bloodcast.png" \
        "$TO/icons/hicolor/symbolic/apps/bloodcast-symbolic.svg" "$TO/doc/bloodcast" "$TO/bloodcast"
    echo "Bloodcast is gone"
    exit
fi
mkdir -p "$BIN" "$TO/applications"
install -m755 bin/bloodcast "$BIN/bloodcast"
cp -R share/icons share/doc share/bloodcast "$TO/"
# The desktop may not look for programs in ~/.local/bin.
sed "s|^Exec=bloodcast|Exec=\"$BIN/bloodcast\"|" share/applications/bloodcast.desktop > "$TO/applications/bloodcast.desktop"
echo "Bloodcast is installed. Open it from your apps, or run $BIN/bloodcast"
INSTALL
chmod 755 "dist/$NAME/install.sh"
tar -C dist --owner=0 --group=0 -czf "dist/$NAME.tar.gz" "$NAME"
rm -rf "dist/$NAME"

case "$MACHINE" in
    x86_64) ARCH=amd64 ;;
    aarch64) ARCH=arm64 ;;
    *) ARCH=$MACHINE ;;
esac
mkdir dist/linux/DEBIAN
cat > dist/linux/DEBIAN/control <<CONTROL
Package: bloodcast
Version: $VERSION
Architecture: $ARCH
Maintainer: ChloeVPin <227690662+ChloeVPin@users.noreply.github.com>
Installed-Size: $(du -sk "$ROOT" | cut -f1)
Section: utils
Priority: optional
Homepage: https://github.com/ChloeVPin/Bloodcast
Depends: libc6 (>= 2.34), libdbus-1-3, libegl1, libfontconfig1, libfreetype6, libgles2, libharfbuzz0b, libwayland-client0 (>= 1.20), libwayland-cursor0, libwayland-egl1, libx11-6, libxcb1, libxcb-icccm4, libxcb-randr0, libxcb-render0, libxcb-xfixes0, libxcb-xinput0, libxcb-xkb1, libxcb-xtest0, libxext6, libxkbcommon0, libxkbcommon-x11-0
Recommends: fonts-noto-color-emoji, libgl1-mesa-dri, libcurl4t64 | libcurl4 | libcurl3t64-gnutls | libcurl3-gnutls, libgdk-pixbuf-2.0-0, librsvg2-2, tesseract-ocr, xdg-desktop-portal
Description: Launcher with search, clipboard history and snippets
 Open apps, find files and screenshots, paste what you copied, move windows,
 calculate and convert, all from the keyboard.
CONTROL
# What it loads has to come from the packages named above, and from no newer glibc.
NEWEST=$(objdump -T "$ROOT/bin/bloodcast" | grep -o 'GLIBC_[0-9.]*' | sort -V | tail -n 1)
if objdump -p "$ROOT/bin/bloodcast" | grep -q GLIBC_ABI; then NEWEST=GLIBC_2.36; fi
[ "$(printf '%s\nGLIBC_2.34\n' "$NEWEST" | sort -V | tail -n 1)" = GLIBC_2.34 ] || { echo "make-linux.sh: this needs $NEWEST" >&2; exit 1; }
for LIB in $(objdump -p "$ROOT/bin/bloodcast" | awk '$1 == "NEEDED" { print $2 }'); do
    PACKAGE=$(dpkg -S "*/$LIB" | sed -n 's/:.*//p' | sort -u | head -n 1)
    grep -Eq "^Depends:.* $PACKAGE(,| |$)" dist/linux/DEBIAN/control || { echo "make-linux.sh: Depends lacks $PACKAGE" >&2; exit 1; }
done
dpkg-deb --root-owner-group --build dist/linux "dist/$NAME.deb"
rm -rf dist/linux
ls -l "dist/$NAME.tar.gz" "dist/$NAME.deb"
