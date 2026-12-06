BUILD_DIR ?= build

.PHONY: all run
all: run

run:
	cmake -S . -B "$(BUILD_DIR)"
	cmake --build "$(BUILD_DIR)"
	ctest --test-dir "$(BUILD_DIR)" --output-on-failure
