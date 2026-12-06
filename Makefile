BUILD_DIR ?= build

CLANG_FORMAT_FILES = \
	'*.h' \
	'*.hpp' \
	'*.hpp.in' \
	'*.iig' \
	'*.mm' \
	'*.cpp' \
	':(exclude)vendor/**'

.PHONY: all test format clang-format
all: test

test:
	$(MAKE) -C tests BUILD_DIR="$(BUILD_DIR)"

format: clang-format

clang-format:
	git ls-files -z -- $(CLANG_FORMAT_FILES) | xargs -0 clang-format -i
