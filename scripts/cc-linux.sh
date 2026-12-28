#!/bin/sh
# Compiles and links Bloodcast on Linux: BLOOD_CC=$PWD/scripts/cc-linux.sh blood build
#
# Blood's own window host for Linux becomes an empty one, and the linker sends the calls to it to native/linux.
# Needs Clang 19 or newer, for #embed. CC names another one.
set -e
cc=${CC:-$(command -v clang-21 || command -v clang-20 || command -v clang-19 || echo clang)}
root=$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)
native=$root/native/linux

# Whether nothing has changed since the file $1 was written.
fresh() { [ -z "$(find "$native/protocols" "$native/../../scripts/cc-linux.sh" -newer "$1" 2>&1 | head -n 1)" ]; }

# Turns the descriptions of Wayland's protocols into C, once.
protocols() {
    made=$root/build/protocols
    fresh "$made/done" && return
    # Blood runs many of us at once. The first one makes them while the others wait, and none reads half of them.
    mkdir -p "$root/build"
    exec 9> "$made.lock"
    if command -v flock > /dev/null; then flock 9; fi
    if fresh "$made/done"; then exec 9>&-; return; fi
    own=$made.$$
    mkdir -p "$own"
    system=$(pkg-config --variable=pkgdatadir wayland-protocols)
    for xml in "$system"/stable/xdg-shell/xdg-shell.xml "$system"/stable/viewporter/viewporter.xml "$system"/staging/fractional-scale/fractional-scale-v1.xml \
        "$system"/staging/xdg-activation/xdg-activation-v1.xml "$system"/unstable/xdg-decoration/xdg-decoration-unstable-v1.xml \
        "$system"/staging/ext-data-control/ext-data-control-v1.xml "$system"/staging/ext-background-effect/ext-background-effect-v1.xml \
        "$system"/staging/cursor-shape/cursor-shape-v1.xml "$system"/unstable/text-input/text-input-unstable-v3.xml \
        "$system"/unstable/xdg-output/xdg-output-unstable-v1.xml "$native"/protocols/*.xml; do
        wayland-scanner client-header "$xml" "$own/one.h"
        cat "$own/one.h" >> "$own/wayland-protocols.h"
        wayland-scanner private-code "$xml" "$own/one.c"
        cat "$own/one.c" >> "$own/wayland-protocols.inc"
    done
    rm "$own"/one.*
    touch "$own/done"
    rm -rf "$made"
    mv -T "$own" "$made" 2>/dev/null || rm -rf "$own"
    exec 9>&-
}

case " $* " in
    *'/linux/'*'_linux.c '*) exec "$cc" '-D__has_include(x)=0' -Wno-builtin-macro-redefined "$@" ;;
    *' -c '*'/native/linux/'*)
        protocols
        # shellcheck disable=SC2046
        exec "$cc" $(pkg-config --cflags dbus-1 freetype2 harfbuzz) -I"$root/build/protocols" "$@"
        ;;
    *' -c '* | *' -E '* | *' -S '* | *' --version '* | *' -v '* | *' -print'* | *' -dump'*) exec "$cc" "$@" ;;
esac
# Few programs use these parts of X11's library, so not every system has them. They go into Bloodcast.
for arg; do
    shift
    case "$arg" in
        -lxcb-*) if [ -e "$("$cc" -print-file-name="lib${arg#-l}.a")" ]; then arg="-l:lib${arg#-l}.a"; fi ;;
    esac
    set -- "$@" "$arg"
done
wrap=$(sed -n 's/^[a-z].*[ *]HOST(\([a-z0-9_]*\))(.*/-Wl,--wrap=blood_ui_\1/p' "$native"/*.c)
# shellcheck disable=SC2086
exec "$cc" "$@" $wrap
