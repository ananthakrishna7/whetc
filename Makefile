# whetc build. Plain make + cc; vendored libraries live in third_party/.
#   make                 build build/whetc
#   make test            build and run tests/test_*.c (30 s timeout each); JUnit XML
#                        goes to $(BUILD)/test-results/<name>.xml
#   make sanitize        same, under ASan + UBSan
#   make check           validate problems (arrives in Task 15)
#   make install         install to $(PREFIX) (honours DESTDIR)
#   make doctor          report tool versions (FULL=1 also requires dev tools)
#   make SYSTEM_SQLITE=1 link the system SQLite instead of the vendored copy

CC      ?= cc
PREFIX  ?= /usr/local
DESTDIR ?=
VERSION := 0.1.0-dev

BUILD   ?= build
CSTD    := -std=c11 -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -D_DARWIN_C_SOURCE
WARN    := -Wall -Wextra -Werror
OPT     ?= -O2 -g
CFLAGS  += $(CSTD) $(WARN) $(OPT) $(EXTRA_CFLAGS) -DWHETC_VERSION='"$(VERSION)"' -Isrc -iquote third_party
# Vendored code: no warnings-as-errors, no extra checks.
VCFLAGS := -std=c11 -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -D_DARWIN_C_SOURCE -O2 -w -DSQLITE_THREADSAFE=1
LDLIBS  += -lm

SRCS      := $(wildcard src/*.c)
LIB_SRCS  := $(filter-out src/main.c,$(SRCS))
LIB_OBJS  := $(patsubst src/%.c,$(BUILD)/obj/%.o,$(LIB_SRCS))
MAIN_OBJ  := $(BUILD)/obj/main.o
JUNIT_NORMALIZE := python3 scripts/junit-normalize.py
TESTS     := $(wildcard tests/test_*.c)
TEST_BINS := $(patsubst tests/%.c,$(BUILD)/tests/%,$(TESTS))

THIRD_C := third_party/tomlc17.c
ifeq ($(SYSTEM_SQLITE),1)
LDLIBS  += -lsqlite3
CFLAGS  += -DWHETC_SYSTEM_SQLITE
else
CFLAGS  += -Ithird_party
THIRD_C += third_party/sqlite3.c
LDLIBS  += -lpthread -ldl
endif
THIRD_OBJS := $(patsubst third_party/%.c,build/third_party/%.o,$(THIRD_C))
THIRD_LIB  := build/third_party/libthird.a

.PHONY: all test sanitize check install doctor docs-check clean
.SECONDARY:

all: build/whetc

# Only the default BUILD dir hosts the shipped binary.
build/whetc: $(MAIN_OBJ) $(LIB_OBJS) $(THIRD_LIB)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(BUILD)/obj/%.o: src/%.c $(wildcard src/*.h)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

# Vendored code is built once, unsanitized, shared by all configurations.
build/third_party/%.o: third_party/%.c
	@mkdir -p $(dir $@)
	$(CC) $(VCFLAGS) -c -o $@ $<

$(THIRD_LIB): $(THIRD_OBJS)
	@mkdir -p $(dir $@)
	rm -f $@
	ar rcs $@ $^

$(BUILD)/tests/%: tests/%.c third_party/utest.h tests/utest_int.h $(LIB_OBJS) $(THIRD_LIB) $(wildcard src/*.h)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $< $(LIB_OBJS) $(THIRD_LIB) $(LDLIBS)

test: $(TEST_BINS)
	@mkdir -p $(BUILD)/test-results; \
	fail=0; for t in $(TEST_BINS); do \
	  echo "== $$t"; \
	  x=$(BUILD)/test-results/$$(basename $$t).xml; \
	  perl scripts/timeout.pl 30 $$t --output=$$x || { echo "FAILED: $$t"; fail=1; }; \
	  $(JUNIT_NORMALIZE) $$x || { echo "FAILED: normalising $$x"; fail=1; }; \
	done; \
	if [ $$fail -ne 0 ]; then echo "make test: FAILURES"; exit 1; fi; \
	echo "make test: all test binaries passed"

sanitize:
	$(MAKE) test BUILD=build/san OPT="-O1 -g" \
	  EXTRA_CFLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined" \
	  LDFLAGS="-fsanitize=address,undefined"

check: all
	@echo "skipped: whetc check arrives in Task 15"

install: all
	install -d $(DESTDIR)$(PREFIX)/bin $(DESTDIR)$(PREFIX)/share/man/man1
	install -m 755 build/whetc $(DESTDIR)$(PREFIX)/bin/whetc
	install -m 644 man/whetc.1 $(DESTDIR)$(PREFIX)/share/man/man1/whetc.1

doctor:
	@FULL=$(FULL) sh scripts/doctor.sh

docs-check:
	@sh scripts/docs-check.sh

clean:
	rm -rf build
