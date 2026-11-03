# makefile for the smarthome project
# configure the project.
PROJECT  := smarthome

SRC_DIR  := src
INC_DIR  := include
OBJ_DIR  := build
BIN_DIR  := $(OBJ_DIR)/bin

TARGET   := $(BIN_DIR)/$(PROJECT)

# Compiler and Flags
CC       := gcc

CFLAGS   := -std=c23 -Wall -Wextra -Wpedantic -g
CPPFLAGS := -I$(INC_DIR) -MMD -MP

LDFLAGS  :=
LDLIBS   :=
# Automatically detect every .c file inside src/
SRCS := $(wildcard $(SRC_DIR)/*.c)

# Convert src/name.c into build/name.o
OBJS := $(patsubst $(SRC_DIR)/%.c,$(OBJ_DIR)/%.o,$(SRCS))

# Corresponding dependency files
DEPS := $(OBJS:.o=.d)

# Build Rules for the Porject
.PHONY: all build run clean purge

all: build

build: $(TARGET)

# Link all object files into a single executable
$(TARGET): $(OBJS)
	@mkdir -p $(@D)
	@echo "Linking executable: $@"
	@$(CC) $(LDFLAGS) $^ $(LDLIBS) -o $@

# Compile each .c file into its corresponding .o file
$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c
	@mkdir -p $(@D)
	@echo "Compiling: $< -> $@"
	@$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

# Execute the binary after building.
run: build
	@echo ""
	@echo "----------------------[$(PROJECT)]----------------------"
	@./$(TARGET)

# Clean the residual packages.
clean:
	@echo "Cleaning build artifacts..."
	@rm -rf $(OBJ_DIR)

purge: clean
	@echo "Cleaning package build residues..."
	@rm -rf pkg srcdir
	@rm -f *.pkg.tar.zst

# Include the header dependencies automatically.
-include $(DEPS)

