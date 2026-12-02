PROJECT := smarthome
CC := gcc
SRC_DIR := src
INC_DIR := include
OBJ_DIR ?= build
TARGET := $(OBJ_DIR)/bin/$(PROJECT)
CPPFLAGS := -D_POSIX_C_SOURCE=200809L -I$(INC_DIR) -MMD -MP
CFLAGS ?= -std=c23 -Wall -Wextra -Wpedantic -g
LDFLAGS ?=
LDLIBS ?=
SRCS := $(wildcard $(SRC_DIR)/*.c)
OBJS := $(patsubst $(SRC_DIR)/%.c,$(OBJ_DIR)/%.o,$(SRCS))
LIB_OBJS := $(filter-out $(OBJ_DIR)/main.o,$(OBJS))
TEST_TARGET := $(OBJ_DIR)/bin/test_smarthome
ALLOCATION_TARGET := $(OBJ_DIR)/bin/test_allocations

.PHONY: all build run test sanitize clean
all: build
build: $(TARGET)

$(TARGET): $(OBJS)
	@mkdir -p $(@D)
	$(CC) $(LDFLAGS) $^ $(LDLIBS) -o $@

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(OBJ_DIR)/test_smarthome.o: tests/test_smarthome.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(TEST_TARGET): $(OBJ_DIR)/test_smarthome.o $(LIB_OBJS)
	@mkdir -p $(@D)
	$(CC) $(LDFLAGS) $^ $(LDLIBS) -o $@

$(OBJ_DIR)/test_allocations.o: tests/test_allocations.c
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(ALLOCATION_TARGET): $(OBJ_DIR)/test_allocations.o $(LIB_OBJS)
	@mkdir -p $(@D)
	$(CC) $(LDFLAGS) -Wl,--wrap=malloc,--wrap=calloc,--wrap=free $^ $(LDLIBS) -o $@

run: build
	./$(TARGET)

test: $(TARGET) $(TEST_TARGET) $(ALLOCATION_TARGET)
	./$(TEST_TARGET)
	./$(ALLOCATION_TARGET)
	python3 tests/test_cli.py ./$(TARGET)

sanitize:
	$(MAKE) OBJ_DIR=build/sanitize CFLAGS='-std=c23 -Wall -Wextra -Wpedantic -g -O1 -fno-omit-frame-pointer -fsanitize=address,undefined' LDFLAGS='-fsanitize=address,undefined' test

clean:
	rm -rf $(OBJ_DIR)

-include $(OBJS:.o=.d) $(OBJ_DIR)/test_smarthome.d $(OBJ_DIR)/test_allocations.d
