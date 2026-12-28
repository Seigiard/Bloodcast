#!/bin/sh
set -eu
runner=$1
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
export HOME="$tmp/User's space"
relative='Sample scripts/status.sh'
script="$HOME/.bloodcast/scripts/$relative"
mkdir -p "$(dirname "$script")"
printf '%s\n' '#!/bin/sh' 'echo ready' > "$script"

denied() {
    result=0
    "$runner" "$1" > "$tmp/output" || result=$?
    test "$result" = 1 && test ! -s "$tmp/output" || {
        echo "Expected no approved script for $1" >&2
        exit 1
    }
}

approved() {
    "$runner" "$script" > "$tmp/output"
    cmp "$script" "$tmp/output"
}

scripts/approve-refresh "$relative" > "$tmp/preview"
digest=$(awk '/^SHA256: / {print $2}' "$tmp/preview")
test "${#digest}" = 64
denied "$script"
scripts/approve-refresh "$relative" --enable "$digest"
approved
cp "$script" "$tmp/original.sh"
cp "$script" "$script.copy.sh"
denied "$script.copy.sh"
printf '# edited\n' >> "$script"
denied "$script"
if scripts/approve-refresh "$relative" --enable "$digest" 2>/dev/null; then exit 1; fi
mv "$script" "$tmp/edited.sh"
ln -s "$tmp/original.sh" "$script"
denied "$script"
if scripts/approve-refresh "$relative" --enable "$digest" 2>/dev/null; then exit 1; fi
unlink "$script"
mv "$tmp/original.sh" "$script"
approved
scripts/approve-refresh "$relative" --disable
denied "$script"
echo 'Automatic refresh approval checks passed'
