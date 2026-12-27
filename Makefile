export PATH := $(PATH):$(HOME)/Library/Caches/Bloodcast/blood-0.0.23

.PHONY: check test test-ui screenshots test-native benchmark verify

verify: check test test-ui

check:
	env blood pkg fetch
	env blood check
	env blood lint

test:
	env blood test
	python3 -B benchmarks/test_compare.py
	./tests/plugins/run.sh
	@set -e; for suite in tests/*/*_test.rb; do /usr/bin/ruby "$$suite"; done
	@set -e; tmp=$$(mktemp -d); trap 'rm -rf "$$tmp"' EXIT; \
	clang -fobjc-arc -framework AppKit -framework Carbon -framework QuartzCore \
	    -framework ServiceManagement -framework UniformTypeIdentifiers \
	    native/windows_tests.m -o "$$tmp/window-tests"; \
	"$$tmp/window-tests"

screenshots: test-ui

test-ui:
	./tests/ui/run.sh headless

test-native:
	./tests/ui/run.sh native

benchmark:
	python3 benchmarks/run.py
