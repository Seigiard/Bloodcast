export PATH := $(PATH):$(HOME)/Library/Caches/Bloodcast/blood-0.0.23

.PHONY: check test test-ui screenshots test-native test-windows test-refresh benchmark verify

verify: check test test-ui

check:
	env blood pkg fetch
	env blood check
	env blood lint

test: test-windows test-refresh
	env blood test
	python3 -B benchmarks/test_compare.py
	./tests/plugins/run.sh
	@set -e; for suite in tests/*/*_test.rb; do /usr/bin/ruby "$$suite"; done

MAC_TEST_ARGS = -fobjc-arc -framework AppKit -framework IOKit -framework SystemConfiguration -framework ApplicationServices -framework CoreAudio -framework Carbon -framework CoreServices \
	    -framework ImageIO -framework Metal -framework QuartzCore -framework Quartz \
	    -framework QuickLookThumbnailing -framework ServiceManagement \
	    -framework UniformTypeIdentifiers -framework Vision \
	    native/mac/settings_mac.m native/mac/files_mac.m native/mac/intel_mac.m native/mac/emoji.m native/mac/machine.m native/mac/meaning.m native/mac/windows.m native/mac/system.m native/mac/menusearch.m native/mac/selected.m

test-windows:
	@set -e; tmp=$$(mktemp -d); trap 'rm -rf "$$tmp"' EXIT; \
	clang $(MAC_TEST_ARGS) native/windows_tests.m -o "$$tmp/window-tests"; \
	"$$tmp/window-tests"

test-refresh:
	@set -e; tmp=$$(mktemp -d); trap 'rm -rf "$$tmp"' EXIT; \
	clang $(MAC_TEST_ARGS) tests/refresh/approved.m -o "$$tmp/approved"; \
	./tests/refresh/run.sh "$$tmp/approved"

screenshots: test-ui

test-ui:
	./tests/ui/run.sh headless

test-native:
	./tests/ui/run.sh native

benchmark:
	python3 benchmarks/run.py
