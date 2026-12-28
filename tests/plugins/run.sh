#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
sh tests/plugins/boundary.sh native/plugin_runtime.m scripts/plugin.m
sh tests/plugins/boundary_controls.sh
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
clang -fobjc-arc -framework Foundation native/plugin_runner_tests.m -o "$tmp/runner"
"$tmp/runner"
export HOME="$tmp"
check_list() {
    "$tmp/plugin" list > "$tmp/list"
    printf 'sample\t%s\n' "$1" > "$tmp/want"
    cmp "$tmp/want" "$tmp/list"
}
clang -fobjc-arc -framework Foundation scripts/plugin.m -o "$tmp/plugin"
clang -fobjc-arc -framework AppKit -framework IOKit -framework SystemConfiguration -framework ApplicationServices -framework CoreAudio -framework Carbon -framework QuartzCore \
    -framework ServiceManagement -framework UniformTypeIdentifiers -framework Quartz -framework CoreServices -framework QuickLookThumbnailing -framework Vision -framework Metal -framework ImageIO \
    tests/plugins/manager.m native/mac/settings_mac.m native/mac/files_mac.m native/mac/intel_mac.m native/mac/emoji.m native/mac/machine.m native/mac/meaning.m native/mac/windows.m native/mac/system.m native/mac/menusearch.m native/mac/selected.m -o "$tmp/manager"
"$tmp/plugin" install tests/plugins/sample > "$tmp/details"
digest=$(awk '/^Digest: / {print $2}' "$tmp/details")
test -n "$digest"
check_list disabled
"$tmp/manager" "$tmp" off
if "$tmp/plugin" enable sample wrong 2>/dev/null; then exit 1; fi
"$tmp/plugin" enable sample "$digest"
check_list enabled
"$tmp/plugin" pause sample
check_list paused
"$tmp/manager" "$tmp" off
"$tmp/plugin" resume sample
check_list enabled
if "$tmp/plugin" pause plugin:sample:missing 2>/dev/null; then exit 1; fi
"$tmp/plugin" pause plugin:sample:fire
"$tmp/plugin" resume plugin:sample:fire
"$tmp/manager" "$tmp" switches
"$tmp/manager" "$tmp" manual
events="$tmp/.bloodcast/plugin-data/sample/events"
printf 'fire\nreport\nfire\nbad\n' > "$tmp/expected"
cmp "$tmp/expected" "$events"
"$tmp/plugin" enable sample "$digest" info
check_list 'enabled info'
"$tmp/manager" "$tmp" auto
check_list changed
if "$tmp/plugin" resume sample 2>/dev/null; then exit 1; fi
check_list changed
printf 'info\n' >> "$tmp/expected"
cmp "$tmp/expected" "$events"
"$tmp/plugin" disable sample
"$tmp/manager" "$tmp" off
"$tmp/plugin" install plugins/aliases > "$tmp/details"
aliases=$(awk '/^Digest: / {print $2}' "$tmp/details")
test -n "$aliases"
if "$tmp/plugin" enable aliases "$aliases" 2>/dev/null; then exit 1; fi
"$tmp/manager" "$tmp" off
"$tmp/plugin" enable aliases "$aliases" alias
"$tmp/plugin" install plugins/shortcuts > "$tmp/details"
shortcuts=$(awk '/^Digest: / {print $2}' "$tmp/details")
test -n "$shortcuts"
"$tmp/plugin" enable shortcuts "$shortcuts" shortcut
printf 'aliases\tenabled alias\nsample\tdisabled\nshortcuts\tenabled shortcut\n' > "$tmp/want"
"$tmp/plugin" list > "$tmp/list"
cmp "$tmp/want" "$tmp/list"
"$tmp/manager" "$tmp" hints
"$tmp/plugin" pause aliases
"$tmp/plugin" pause shortcuts
"$tmp/manager" "$tmp" paused-hints
"$tmp/plugin" resume shortcuts
"$tmp/plugin" disable aliases
"$tmp/manager" "$tmp" hints
"$tmp/plugin" disable shortcuts
"$tmp/manager" "$tmp" off
"$tmp/plugin" install tests/plugins/quotes > "$tmp/details"
digest=$(awk '/^Digest: / {print $2}' "$tmp/details")
"$tmp/plugin" enable quotes "$digest"
"$tmp/manager" "$tmp" off
"$tmp/plugin" enable quotes "$digest" convert
"$tmp/manager" "$tmp" queries
"$tmp/plugin" disable quotes
"$tmp/plugin" install tests/plugins/tiler > "$tmp/details"
digest=$(awk '/^Digest: / {print $2}' "$tmp/details")
test -n "$digest"
if "$tmp/plugin" enable tiler "$digest" 2>/dev/null; then exit 1; fi
"$tmp/manager" "$tmp" off
"$tmp/plugin" enable tiler "$digest" --window
"$tmp/manager" "$tmp" windows
"$tmp/plugin" disable tiler
"$tmp/manager" "$tmp" off
"$tmp/plugin" install plugins/password > "$tmp/details"
digest=$(awk '/^Digest: / {print $2}' "$tmp/details")
test -n "$digest"
if "$tmp/plugin" enable password "$digest" 2>/dev/null; then exit 1; fi
"$tmp/plugin" enable password "$digest" --secret
"$tmp/manager" "$tmp" password
"$tmp/plugin" disable password
mkdir "$tmp/writing"
cp plugins/writing/plugin.json "$tmp/writing/"
cat > "$tmp/writing/main.rb" <<'RUBY'
require 'json'
r = JSON.parse(STDIN.read)
abort unless r.keys.sort == %w[entry id op text v] && r['entry'] == 'english' && r['op'] == 'invoke'
data = ENV.fetch('BLOODCAST_PLUGIN_DATA')
fixture = JSON.parse(File.read(File.join(data, 'fixture.json')))
File.write(File.join(data, 'pid'), Process.pid.to_s)
sleep fixture.fetch('delay', 0)
reply = fixture.fetch('reply') { {kind: 'text', text: r.fetch('text').upcase} }
puts JSON.generate({v: 1, id: r['id']}.merge(reply))
RUBY
"$tmp/plugin" install "$tmp/writing" > "$tmp/details"
digest=$(awk '/^Digest: / {print $2}' "$tmp/details")
test -n "$digest"
if "$tmp/plugin" enable writing "$digest" 2>/dev/null; then exit 1; fi
"$tmp/manager" "$tmp" off
"$tmp/plugin" enable writing "$digest" --text
"$tmp/manager" "$tmp" writing
"$tmp/plugin" enable writing "$digest" --selection
"$tmp/manager" "$tmp" selection
echo 'Plugin lifecycle passed'
