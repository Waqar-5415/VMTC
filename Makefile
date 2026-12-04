# VMTC - Virtual Memory Manager with Thrashing Control
# Every src/*.c is compiled automatically, so adding a module needs no edit here.

CC      ?= gcc
SAN     ?=
CFLAGS  ?= -std=gnu11 -O2 -g -Wall -Wextra -Wshadow -Wno-unused-parameter -pthread -Iinclude -MMD -MP
LDFLAGS ?= -pthread -lm

ifneq ($(SAN),)
  CFLAGS  += -fsanitize=$(SAN) -fno-omit-frame-pointer -O1
  LDFLAGS += -fsanitize=$(SAN)
  BUILD   := build-$(subst $(comma),-,$(SAN))
else
  BUILD   := build
endif

SRC      := $(wildcard src/*.c)
OBJ      := $(SRC:src/%.c=$(BUILD)/%.o)
LIB_OBJ  := $(filter-out $(BUILD)/main.o,$(OBJ))
TESTS    := $(wildcard tests/test_*.c)
TEST_BIN := $(TESTS:tests/%.c=$(BUILD)/tests/%)
BIN      := $(BUILD)/vmtc

.PHONY: all clean test smoke tsan asan memcheck
all: bin/vmtc

bin/vmtc: $(BIN)
	@mkdir -p bin
	@cp $(BIN) bin/vmtc
	@echo "  built bin/vmtc"

$(BIN): $(OBJ)
	@$(CC) $(OBJ) -o $@ $(LDFLAGS)

$(BUILD)/%.o: src/%.c
	@mkdir -p $(BUILD)
	@echo "  CC  $<"
	@$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/tests/%: tests/%.c $(LIB_OBJ)
	@mkdir -p $(BUILD)/tests
	@echo "  CC  $<"
	@$(CC) $(CFLAGS) -Itests $< $(LIB_OBJ) -o $@ $(LDFLAGS)

test: $(TEST_BIN)
	@fail=0; for t in $(TEST_BIN); do \
	  printf "\n== %s\n" $$t; $$t || fail=1; done; \
	if [ $$fail -eq 0 ]; then echo; echo "ALL TESTS PASSED"; else echo; echo "SOME TESTS FAILED"; exit 1; fi

smoke: all
	@sh tests/cli_smoke.sh bin/vmtc

tsan:   ; $(MAKE) SAN=thread test
asan:   ; $(MAKE) SAN=address,undefined test

memcheck: all
	valgrind --error-exitcode=1 --leak-check=full -q bin/vmtc --quiet trace --table=off

clean:
	rm -rf build build-* bin

# optional feature makefiles (reports, experiments ...) are picked up automatically
-include mk/*.mk

-include $(OBJ:.o=.d)
