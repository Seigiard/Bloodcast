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
clang -fobjc-arc -framework AppKit -framework Carbon -framework QuartzCore \
    -framework ServiceManagement -framework UniformTypeIdentifiers tests/plugins/manager.m -o "$tmp/manager"
"$tmp/plugin" install tests/plugins/sample > "$tmp/details"
digest=$(awk '/^Digest: / {print $2}' "$tmp/details")
test -n "$digest"
check_list disabled
"$tmp/manager" "$tmp" off
if "$tmp/plugin" enable sample wrong 2>/dev/null; then exit 1; fi
"$tmp/plugin" enable sample "$digest"
check_list enabled
"$tmp/manager" "$tmp" manual
events="$tmp/.bloodcast/plugin-data/sample/events"
printf 'fire\nreport\nfire\nbad\n' > "$tmp/expected"
cmp "$tmp/expected" "$events"
"$tmp/plugin" enable sample "$digest" info
check_list 'enabled info'
"$tmp/manager" "$tmp" auto
check_list changed
printf 'info\n' >> "$tmp/expected"
cmp "$tmp/expected" "$events"
"$tmp/plugin" disable sample
"$tmp/manager" "$tmp" off
"$tmp/plugin" install tests/plugins/quotes > "$tmp/details"
digest=$(awk '/^Digest: / {print $2}' "$tmp/details")
"$tmp/plugin" enable quotes "$digest"
"$tmp/manager" "$tmp" off
"$tmp/plugin" enable quotes "$digest" convert
"$tmp/manager" "$tmp" queries
"$tmp/plugin" disable quotes
echo 'Plugin lifecycle passed'
