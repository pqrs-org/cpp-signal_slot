BUILD_DIR ?= build

.PHONY: all run
all:
	cmake -S . -B "$(BUILD_DIR)"
	cmake --build "$(BUILD_DIR)"

run: all
	"$(BUILD_DIR)/example"
