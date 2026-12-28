#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

clang -fobjc-arc -M -MT boundary "$@" > "$tmp/deps" || {
    echo 'Cannot read Clang dependencies' >&2
    exit 1
}
blood show --json --callers bloodcast.PluginHost bloodcast.Native ui.WindowHost > "$tmp/callers" || {
    cat "$tmp/callers" >&2
    echo 'Cannot read Blood callers' >&2
    exit 1
}

/usr/bin/ruby -rjson - "$tmp" "$#" <<'RUBY'
dir, sources = ARGV
deps = File.read(File.join(dir, 'deps'))
abort 'Incomplete Clang dependencies' unless sources.to_i > 0 && deps.scan(/^boundary: /).length == sources.to_i
if (framework = deps[%r{/(AppKit|Cocoa|SwiftUI|ApplicationServices|Accessibility|Carbon)\.framework/}, 1])
  abort "Plugin runtime cannot depend on #{framework}"
end

# Blood files share one namespace. Compiler edges also catch a local provide
# that could hide a service from the function's public needs declaration.
windows = %w[actions.blood art.blood main.blood rest.blood selfcheck.blood settings_linux.blood settings_window.blood]
allowed = {
  'bloodcast.PluginHost' => %w[actions.blood main.blood plugin_host.blood],
  'bloodcast.Native' => windows + %w[clips_tests.blood currency.blood emoji.blood filing.blood links.blood meaning.blood notes.blood walk.blood watch.blood machine.blood menusearch.blood processes.blood system.blood timers.blood windows.blood look.blood native.blood raycast_tests.blood undo.blood undo_tests.blood updates.blood],
  'ui.WindowHost' => windows + %w[system.blood]
}
report = JSON.parse(File.read(File.join(dir, 'callers')))
items = report.fetch('items')
targets = items.map { |item| item.fetch('target') }
abort 'Incomplete Blood report' unless report.fetch('ok') == true && targets.sort == allowed.keys.sort
items.each do |item|
  target = item.fetch('target')
  callers = item.fetch('callers')
  abort "Unexpected Blood query for #{target}" unless item.fetch('mode') == 'direct' && item.fetch('edges') == 'all'
  abort "Incomplete callers for #{target}" unless item.fetch('count') == callers.size && !callers.empty?
  callers.each do |caller|
    file = caller.fetch('file')
    next if file.start_with?('.blood/pkgs/') || allowed.fetch(target).include?(file)

    abort "#{file}:#{caller.fetch('line')} cannot depend on #{target}"
  end
end
RUBY
