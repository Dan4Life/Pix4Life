CC ?= gcc
VALGRIND ?= valgrind

BIN := pix4life
BUILD := build
PREFIX ?= /usr/local

CPPFLAGS += -Isrc/include -Isrc
CFLAGS += -std=c11 -O2 -Wall -Wextra -pedantic
LDFLAGS ?=
LDLIBS ?= -lm

SRC := $(shell find src -type f -name '*.c' -not -path 'src/third_party/*' | LC_ALL=C sort)

OBJ := $(patsubst src/%.c,$(BUILD)/%.o,$(SRC))
DEPS := $(OBJ:.o=.d)

APP_SRC := src/main.c
APP_OBJ := $(patsubst src/%.c,$(BUILD)/%.o,$(APP_SRC))

LIB_SRC := $(filter-out $(APP_SRC),$(SRC))
LIB_OBJ := $(patsubst src/%.c,$(BUILD)/%.o,$(LIB_SRC))

TEST_SRC := tests/test_pix4life.c
TEST_OBJ := $(BUILD)/tests/test_pix4life.o
TEST_BIN := $(BUILD)/test_pix4life

.PHONY: all clean test check memcheck asan install uninstall check_stb

all: $(BIN)

check_stb:
	@test -f src/third_party/stb/stb_image.h -a -f src/third_party/stb/stb_image_write.h || { \
		echo "Missing stb headers. Run: ./third_party_installation.sh"; \
		exit 1; \
	}

$(BIN): $(LIB_OBJ) $(APP_OBJ) | check_stb
	$(CC) $(LDFLAGS) -o $@ $(LIB_OBJ) $(APP_OBJ) $(LDLIBS)

$(BUILD)/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(TEST_OBJ): $(TEST_SRC)
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(TEST_BIN): $(LIB_OBJ) $(TEST_OBJ) | check_stb
	$(CC) $(LDFLAGS) -o $@ $(LIB_OBJ) $(TEST_OBJ) $(LDLIBS)

test: $(TEST_BIN)
	./$(TEST_BIN)

memcheck: $(TEST_BIN)
	@command -v $(VALGRIND) >/dev/null 2>&1 || { echo "valgrind not found"; exit 127; }
	$(VALGRIND) \
		--leak-check=full \
		--show-leak-kinds=all \
		--errors-for-leak-kinds=definite,indirect,possible \
		--error-exitcode=42 \
		./$(TEST_BIN)

check: test memcheck

# AddressSanitizer + UBSan
asan: CFLAGS += -O0 -g -fsanitize=address,undefined -fno-omit-frame-pointer
asan: LDFLAGS += -fsanitize=address,undefined
asan: clean all test

install: all
	@mkdir -p $(DESTDIR)$(PREFIX)/bin
	install -m 0755 $(BIN) $(DESTDIR)$(PREFIX)/bin/$(BIN)

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/$(BIN)

clean:
	rm -rf $(BUILD) $(BIN)

-include $(DEPS) $(TEST_OBJ:.o=.d)