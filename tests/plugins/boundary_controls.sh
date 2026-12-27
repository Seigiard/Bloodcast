#!/bin/sh
set -eu
check="$(cd "$(dirname "$0")" && pwd)/boundary.sh"
fixture=$(mktemp -d)
trap 'rm -rf "$fixture"' EXIT
cd "$fixture"

# // #given
cat > package.blood <<'BLOOD'
Package {
    name: "bloodcast"
    version: "0.1.1"
    entry: "bloodcast.main"
    ffi: .Some { value: Ffi { symbols: ["bloodcast_*"] } }
}
BLOOD
cat > ui.blood <<'BLOOD'
namespace ui
extern service WindowHost { fn show() = "bloodcast_show" }
BLOOD
cat > main.blood <<'BLOOD'
namespace bloodcast
extern service PluginHost { fn stop() = "bloodcast_stop" }
extern service Native { fn turn() = "bloodcast_turn" }

pub fn main() {
    provide { Native, PluginHost, ui.WindowHost } {
        Native.turn()
        ui.WindowHost.show()
        PluginHost.stop()
    }
}
BLOOD
cat > actions.blood <<'BLOOD'
namespace bloodcast
fn stop_plugin() { provide { PluginHost } { PluginHost.stop() } }
BLOOD
echo '#include "helper.h"' > sample.m
echo '#include <Foundation/Foundation.h>' > helper.h

expect_rejection() {
    # // #when
    if sh "$check" sample.m > diagnostics 2>&1; then
        echo "Expected boundary check to reject $1" >&2
        exit 1
    fi
    # // #then
    grep -Fxq "$1" diagnostics || { cat diagnostics >&2; exit 1; }
}

sh "$check" sample.m
mv actions.blood view.blood
expect_rejection 'view.blood:2 cannot depend on bloodcast.PluginHost'
mv view.blood actions.blood
echo '#include <AppKit/AppKit.h>' > helper.h
expect_rejection 'Plugin runtime cannot depend on AppKit'
echo '#error broken header' > helper.h
expect_rejection 'Cannot read Clang dependencies'
echo '#include <Foundation/Foundation.h>' > helper.h
rm ui.blood
expect_rejection 'Cannot read Blood callers'
