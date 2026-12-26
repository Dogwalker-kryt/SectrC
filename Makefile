# Compiler
CC := gcc

# Directories
SRC_DIR := src

BUILD_DIR := build
DEBUG_BUILD_DIR := build_debug

# Output binary name
TARGET := ox
TARGET_SECTRC := sectrc

# Flags
CFLAGS := -Wall -Wextra -O3 -D_DEFAULT_SOURCE -D_POSIX_C_SOURCE=200112L -pthread
LDFLAGS := -flto -s -O3 -lcrypto -ludev -lblkid -pthread -latomic

# make NATIVE=1 builds for exactly this CPU (AVX2 etc.). The result may crash on
# other CPUs, so releases and the .deb are built without it.
NATIVE ?= 0
ifeq ($(NATIVE),1)
CFLAGS += -march=native
endif
NATIVE_STAMP := $(BUILD_DIR)/.native

# Debug flags
DEBUG_CFLAGS := -Wall -Wextra -D_DEFAULT_SOURCE -D_POSIX_C_SOURCE=200112L -g -O0 -fno-omit-frame-pointer -pthread -mavx2
DEBUG_LDFLAGS := -lcrypto -ludev -lblkid -pthread

# Version: taken from the latest git tag (e.g. v0.3.1, or v0.3.1-4-gabc1234
# for commits after it). Never edit this by hand: tags are created by CI.
# Override with: make VERSION=v1.2.3
VERSION ?= $(shell git describe --tags --always --dirty 2>/dev/null || echo development)
VERSION_STAMP := $(BUILD_DIR)/.version

# Source and object files
SRCS := $(shell find $(SRC_DIR) -type f -name '*.c')

OBJS := $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/%.o,$(SRCS))

# Default rule
all: $(TARGET)

# Link final binary
$(TARGET): $(OBJS)
	$(CC) $(OBJS) -o $(TARGET) $(LDFLAGS)

# Optional alternate binary name
$(TARGET_SECTRC): $(OBJS)
	$(CC) $(OBJS) -o $(TARGET_SECTRC) $(LDFLAGS)

# Compile each source file into a matching object path
$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

# Only main.c needs the version. The stamp file is rewritten only when the
# version string changes, so main.o is rebuilt only then.
$(VERSION_STAMP): FORCE
	@mkdir -p $(@D)
	@echo '$(VERSION)' | cmp -s - $@ || echo '$(VERSION)' > $@

$(BUILD_DIR)/main.o $(DEBUG_BUILD_DIR)/main.o: $(VERSION_STAMP)
$(BUILD_DIR)/main.o: CFLAGS += -DSECTRC_VERSION='"$(VERSION)"'
$(DEBUG_BUILD_DIR)/main.o: DEBUG_CFLAGS += -DSECTRC_VERSION='"$(VERSION)"'

# Rebuild everything when NATIVE changes, so the two kinds of objects never mix.
$(NATIVE_STAMP): FORCE
	@mkdir -p $(@D)
	@echo '$(NATIVE)' | cmp -s - $@ || echo '$(NATIVE)' > $@

$(OBJS): $(NATIVE_STAMP)

version:
	@echo $(VERSION)

FORCE:

# Debian package: sectrc_<version>_<arch>.deb
deb: $(TARGET_SECTRC)
	./scripts/build-deb.sh '$(VERSION)'

.PHONY: all debug clean run run_debug version deb test test-bugs FORCE

# Debug build
$(DEBUG_BUILD_DIR)/%.o: $(SRC_DIR)/%.c
	@mkdir -p $(@D)
	$(CC) $(DEBUG_CFLAGS) -c $< -o $@

debug: $(patsubst $(SRC_DIR)/%.c,$(DEBUG_BUILD_DIR)/%.o,$(SRCS))
	$(CC) $^ -o $(TARGET)_debug $(DEBUG_LDFLAGS)

# Tests: all modules are built with ASan + UBSan into build_test/libsectrc.a.
# Every tests/test_*.c becomes its own program. The --wrap flags let the tests
# swap in fake drives, so no real disk is ever opened, mounted or written.
TEST_DIR := tests
TEST_BUILD_DIR := build_test
TEST_CFLAGS := -Wall -Wextra -g -O1 -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -D_DEFAULT_SOURCE -D_POSIX_C_SOURCE=200112L -pthread -MMD -MP -DLOG_DIR='"$(CURDIR)/$(TEST_BUILD_DIR)/log"'
TEST_LDFLAGS := -fsanitize=address,undefined -lcrypto -ludev -lblkid -pthread
TEST_WRAPS := -Wl,--wrap=get_physical_disk_info,--wrap=open,--wrap=ioctl,--wrap=fstat,--wrap=mount,--wrap=umount
TEST_LIB := $(TEST_BUILD_DIR)/libsectrc.a
TEST_LIB_OBJS := $(patsubst $(SRC_DIR)/%.c,$(TEST_BUILD_DIR)/%.o,$(filter-out $(SRC_DIR)/main.c,$(SRCS)))
TEST_BINS := $(patsubst $(TEST_DIR)/%.c,$(TEST_BUILD_DIR)/%,$(wildcard $(TEST_DIR)/test_*.c))

$(TEST_BUILD_DIR)/%.o: $(SRC_DIR)/%.c
	@mkdir -p $(@D)
	$(CC) $(TEST_CFLAGS) -c $< -o $@

$(TEST_LIB): $(TEST_LIB_OBJS)
	ar rcs $@ $^

$(TEST_BINS) $(TEST_BUILD_DIR)/known_bugs: $(TEST_BUILD_DIR)/%: $(TEST_DIR)/%.c $(TEST_LIB)
	$(CC) $(TEST_CFLAGS) $< $(TEST_LIB) -o $@ $(TEST_LDFLAGS) $(TEST_WRAPS)

$(TEST_BUILD_DIR)/$(TARGET): $(TEST_BUILD_DIR)/main.o $(TEST_LIB)
	$(CC) $^ -o $@ $(TEST_LDFLAGS)

test: $(TEST_BINS) $(TEST_BUILD_DIR)/$(TARGET)
	@echo "Running tests"
	@failed=0; for t in $(TEST_BINS); do ./$$t || failed=1; done; \
	./$(TEST_DIR)/cli_test.sh ./$(TEST_BUILD_DIR)/$(TARGET) || failed=1; \
	if [ $$failed = 0 ]; then echo "All tests passed"; else echo "Some tests FAILED"; fi; \
	exit $$failed

test-bugs: $(TEST_BUILD_DIR)/known_bugs
	@./$(TEST_BUILD_DIR)/known_bugs

-include $(shell find $(TEST_BUILD_DIR) -name '*.d' 2>/dev/null)

# Clean build artifacts
clean:
	rm -rf $(BUILD_DIR) $(DEBUG_BUILD_DIR) $(TEST_BUILD_DIR) $(TARGET) $(TARGET_SECTRC) $(TARGET)_debug

# Run the program
run: all
	./$(TARGET)

run_debug: debug
	./$(TARGET)_debug

