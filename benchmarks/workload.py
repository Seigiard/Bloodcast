"""Instrument a disposable Bloodcast archive for a foreground-free Metal benchmark."""

import argparse
from pathlib import Path

FORK = """
    let plugin_bytes = Vec.filled<u8>(65536u64, 0u8)
    load_plugins(mut state, mut plugin_bytes)
    let full = profile == "full"
    let hints = full || profile == "hints"
    if (!hints && profile != "bare") || state.plugin_problems.len() > 0u64
        || state.decorators.binding_alias != hints || state.decorators.binding_shortcut != hints
        || state.decorators.live_status != full || state.has_queries != full
        || (state.plugin_commands.len() > 0u64) != full {
        std.sys.Stdio.eprintln("Invalid benchmark plugin catalogue for $profile")
        return 3u8
    }
"""

UPSTREAM = """
    if profile != "upstream" { return 3u8 }
"""

# Drain AppKit's event queue and autorelease pool while idle. No command dispatch,
# clipboard polling, plugin execution or global hotkey registration in this binary.
PAUSE = """
fn acknowledged() -> bool needs { std.sys.Stdio } {
    let buf = std.bytes.Bytes.new()
    let count: Option<u64> = try std.sys.Stdio.read_in(mut buf)
    count is .Some(1u64)
}

fn bench_wait(mut p: PaletteWindow, mut s: State, ms: u64) needs { ui.WindowHost, Native, std.sys.Clock } {
    let end = std.sys.Clock.now() + ms * 1000000u64
    while true {
        Native.turn()
        let now = std.sys.Clock.now()
        if now >= end { break }
        let left = (end - now) / 1000000u64 + 1u64
        s.dirty = false
        let tick = turn_ms(s, false)
        if !p.listen(mut s, if tick < left { tick } else { left }) { break }
    }
}

"""

WORKLOAD = """
    Native.turn()
    p.show(mut state)
    if !p.submitted { return 4u8 }
    std.sys.Stdio.eprintln("BC_FIRST")
    p.hide(mut state)
    bench_wait(mut p, mut state, 150u64)
    std.sys.Stdio.eprintln("BC_IDLE_START")
    if !acknowledged() { return 7u8 }
    bench_wait(mut p, mut state, 2000u64)
    std.sys.Stdio.eprintln("BC_IDLE_END")
    if !acknowledged() { return 7u8 }

    let queries = ["n", "no", "not", "c", "cal", "s", "sa", "m", "ma", "t"]
    for i in 0u64..100u64 {
        Native.turn()
        p.submitted = false
        let begin = std.sys.Clock.now()
        p.show(mut state)
        let opened = std.sys.Clock.now() - begin
        if !p.submitted { return 4u8 }
        std.sys.Stdio.eprintln("BC_OPEN $opened")
        Native.turn()
        p.submitted = false
        let start = std.sys.Clock.now()
        update(mut state, .SetQuery(queries[i % queries.len()].clone()))
        p.frame(mut state, true)
        let searched = std.sys.Clock.now() - start
        if !p.submitted || state.results.len() == 0u64 { return 5u8 }
        std.sys.Stdio.eprintln("BC_SEARCH $searched")
        p.hide(mut state)
        if !p.listen(mut state, 0u64) { return 6u8 }
    }
    bench_wait(mut p, mut state, 150u64)
    std.sys.Stdio.eprintln("BC_END")
    if !acknowledged() { return 7u8 }
"""


def instrument(root: Path) -> None:
    main = root / "main.blood"
    if (root / ".git").exists() or main.is_symlink():
        raise SystemExit("Use an unpacked git archive, never a checkout")
    source = main.read_text()
    fork = (root / "plugin_host.blood").is_file()

    def once(marker: str) -> int:
        if source.count(marker) != 1:
            raise SystemExit(f"Unsupported main.blood: expected one {marker!r}")
        return source.index(marker)

    # Keep upstream's window initialization and palette implementation. Replace
    # only the startup inputs, input loop and OS visibility/presentation calls.
    before = source[: once("fn run()")]
    signature = source[once("fn run()") : once("    let check = SelfCheck")]
    setup = source[
        once("    show_names(mut state.apps, [], state.home)") : once(
            "    // The settings window, while it is open."
        )
    ]
    entry = source[once("pub fn main()") :]
    hide_start = once("    let target = Native.target()")
    hide_end = once("    Native.rest(1u64)")
    before = before[:hide_start] + before[hide_end:]
    once("    p.sh.set_visible(true)\n")
    before = before.replace("    p.sh.set_visible(true)\n", "")
    once("struct PaletteWindow {")
    before = before.replace(
        "struct PaletteWindow {", "struct PaletteWindow {\n    submitted: bool = false"
    )
    # Offscreen Metal waits for completion. A failed submission returns zero.
    for args in ("k, true", "kind, p.w.wants_frame()"):
        call = f"let _ = p.sh.present(mut p.w, {args})"
        once(call)
        before = before.replace(
            call, f"p.submitted = p.sh.present_offscreen(mut p.w, {args}) > 0u64"
        )

    startup = """    let profile = std.sys.Env.var("BC_PROFILE") ?? ""
    let state = State { now: wall_seconds(), sandbox: true }
    load_fixture(mut state)
"""
    cleanup = (
        "    PluginHost.plugins_stop()\n" if fork else ""
    ) + "    p.sh.close()\n    0u8\n}\n\n"
    main.write_text(
        before
        + PAUSE
        + signature
        + startup
        + (FORK if fork else UPSTREAM)
        + setup
        + WORKLOAD
        + cleanup
        + entry
    )


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", nargs="?", type=Path, default=Path.cwd())
    instrument(parser.parse_args().archive)
