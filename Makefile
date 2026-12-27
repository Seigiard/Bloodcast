export PATH := $(PATH):$(HOME)/Library/Caches/Bloodcast/blood-0.0.23

.PHONY: check test test-ui screenshots test-native verify

verify: check test test-ui

check:
	env blood pkg fetch
	env blood check
	env blood lint

test:
	env blood test
	./tests/plugins/run.sh

screenshots: test-ui

test-ui:
	./tests/ui/run.sh headless

test-native:
	./tests/ui/run.sh native
