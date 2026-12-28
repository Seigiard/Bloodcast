#!/bin/sh
# Compiles and links Bloodcast on Linux: BLOOD_CC=$PWD/scripts/cc-linux.sh blood build
#
# Blood's own window host for Linux becomes an empty one, and the linker sends the calls to it to native/linux.
# Needs Clang 19 or newer, for #embed. CC names another one.
set -e
cc=${CC:-$(command -v clang-21 || command -v clang-20 || command -v clang-19 || echo clang)}
root=$(cd "$(dirname "$(readlink -f "$0")")/.." && pwd)
native=$root/native/linux

# Turns the descriptions of Wayland's protocols into C, once.
protocols() {
    made=$root/build/protocols
    [ -z "$(find "$native/protocols" "$0" -newer "$made/done" 2>&1 | head -n 1)" ] && return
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
    # Several of us may be at it at once.
    rm -rf "$made"
    mv -T "$own" "$made" 2>/dev/null || rm -rf "$own"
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
wrap=$(sed -n 's/^[a-z].*[ *]HOST(\([a-z0-9_]*\))(.*/-Wl,--wrap=blood_ui_\1/p' "$native"/*.c)
# shellcheck disable=SC2086
exec "$cc" "$@" $wrap
