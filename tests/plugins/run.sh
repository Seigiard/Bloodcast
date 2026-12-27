#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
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
"$tmp/plugin" install tests/plugins/sample > "$tmp/details"
digest=$(awk '/^Digest: / {print $2}' "$tmp/details")
test -n "$digest"
check_list disabled
if "$tmp/plugin" enable sample wrong 2>/dev/null; then exit 1; fi
"$tmp/plugin" enable sample "$digest"
check_list enabled
