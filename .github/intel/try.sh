#!/bin/bash
# Opens Bloodcast over a full-screen app, with 0.1.1 and with the build at hand.
mkdir -p out old; echo "$(sw_vers -productVersion) on $(uname -m)"
clang -w -fobjc-arc -framework AppKit full.m -o full
curl -sfL -o old.zip "https://github.com/ChloeVPin/Bloodcast/releases/download/v0.1.1/Bloodcast-0.1.1.zip" && unzip -q old.zip -d old
[ "$(uname -m)" = arm64 ] && list="old/Bloodcast.app Bloodcast.app" || list="Bloodcast.app"
for app in $list; do
  echo "== $app"; rm -rf ~/.bloodcast; open "$app"; sleep 5; ./full see "opened"
  ./full key 53 0; sleep 1; rm -f full.state full.seen; ./full & fs=$!; for i in $(seq 60); do grep -q "in full" full.state 2>/dev/null && break; [ $i = 25 ] && screencapture -x "out/$(echo $app | tr "/ " "__")-waiting.png"; sleep 1; done; echo "waited $i s"; sleep 3; ./full see "full-screen app there"
  try() { ./full key 49 0x80000; sleep 2; ./full see "$1"; screencapture -x "out/$(echo $app | tr '/ ' '__')-$2.png"; ./full key 53 0; sleep 1; ./full see "   after Esc"; }
  try "Option-Space over it" 1
  try "again" 2
  # Settings, then back to the full-screen app
  ./full key 49 0x80000; sleep 1; ./full key 43 0x100000; sleep 3; ./full see "Settings"; kill -USR1 $fs; sleep 6; ./full see "back at it, Settings open"
  try "Option-Space with Settings open" 3
  kill $fs; pkill -x bloodcast; sleep 3
done
