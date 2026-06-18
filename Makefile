CC      := gcc
CFLAGS  := -Wall -Wextra -Wpedantic -std=c11 -D_POSIX_C_SOURCE=200809L
DBGFLAGS:= -g3 -O0 -fsanitize=address,undefined
RELFLAGS:= -O2 -DNDEBUG

SRC_DIR := src
OBJ_DIR := obj
BIN     := myshell

SRCS := $(wildcard $(SRC_DIR)/*.c)
OBJS := $(patsubst $(SRC_DIR)/%.c, $(OBJ_DIR)/%.o, $(SRCS))

# ── Default: debug build ────────────────────────────────────
.PHONY: all debug release clean

all: debug

debug: CFLAGS += $(DBGFLAGS)
debug: $(BIN)

release: CFLAGS += $(RELFLAGS)
release: $(BIN)

$(BIN): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(OBJ_DIR):
	mkdir -p $@

clean:
	rm -rf $(OBJ_DIR) $(BIN)

# ── Run with valgrind ───────────────────────────────────────
valgrind: debug
	valgrind --leak-check=full --track-origins=yes ./$(BIN)
