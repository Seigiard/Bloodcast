#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
case "${1:-}" in
    headless|native) mode=$1 ;;
    *) echo "Usage: $0 headless|native" >&2; exit 2 ;;
esac
mkdir -p dist
frames=$(mktemp -d "$PWD/dist/$mode.XXXXXX")
echo "UI output: $frames"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
# Build the working sources, including uncommitted changes, without replacing the running app.
cp -R ./*.blood package.lock native scripts assets licenses LICENSE THIRD_PARTY.md "$tmp/"
(cd "$tmp" && BLOODCAST_SIGN_ID=- scripts/make-app.sh)
app="$tmp/dist/Bloodcast.app/Contents/MacOS/bloodcast"
mkdir "$tmp/home"
if [ "$mode" = native ]; then
    HOME="$tmp/home" CFFIXED_USER_HOME="$tmp/home" BLOODCAST_HEADLESS=0 BLOODCAST_VERIFY_DIR="$frames" "$app"
else
    clang -fobjc-arc -framework AppKit tests/ui/verify.m -o "$tmp/verify"
    HOME="$tmp/home" CFFIXED_USER_HOME="$tmp/home" BLOODCAST_HEADLESS=1 BLOODCAST_VERIFY_DIR="$frames" "$tmp/verify" "$app" "$frames"
fi
