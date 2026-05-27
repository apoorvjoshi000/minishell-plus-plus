CXX      ?= c++
CXXSTD   ?= -std=c++17
WARN     := -Wall -Wextra -Wshadow
OPT      ?= -O2
CXXFLAGS := $(CXXSTD) $(WARN) $(OPT) -Iinclude
LDFLAGS  :=

SRC_DIR  := src
INC_DIR  := include
BIN_DIR  := bin
BUILD    := build
TEST_DIR := tests

# Shell sources (everything except main.cpp links into the test binary too).
LIB_SRCS := $(filter-out $(SRC_DIR)/main.cpp,$(wildcard $(SRC_DIR)/*.cpp))
LIB_OBJS := $(patsubst $(SRC_DIR)/%.cpp,$(BUILD)/%.o,$(LIB_SRCS))
MAIN_OBJ := $(BUILD)/main.o

SHELL_BIN := $(BIN_DIR)/minishell
TEST_BIN  := $(BIN_DIR)/unit_tests

.PHONY: all build test test-jobctl test-all run check clean

all: build

build: $(SHELL_BIN)

$(SHELL_BIN): $(LIB_OBJS) $(MAIN_OBJ)
	@mkdir -p $(BIN_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LDFLAGS)

$(BUILD)/%.o: $(SRC_DIR)/%.cpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(TEST_BIN): $(LIB_OBJS) $(BUILD)/unit_tests.o
	@mkdir -p $(BIN_DIR)
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LDFLAGS)

$(BUILD)/unit_tests.o: $(TEST_DIR)/unit_tests.cpp
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

# Unit tests plus the bash-comparison behavior harness (both deterministic).
test: $(TEST_BIN) $(SHELL_BIN)
	@./$(TEST_BIN)
	@./$(TEST_DIR)/behavior_vs_bash.sh ./$(SHELL_BIN)

# Interactive job control over a real pty (Ctrl-Z / bg / fg / Ctrl-C).
test-jobctl: $(SHELL_BIN)
	@python3 $(TEST_DIR)/job_control_pty.py ./$(SHELL_BIN)

# Everything, including the pty-driven job-control test.
test-all: test test-jobctl

# Unit tests only (no shell binary needed); used by CI matrix steps.
check: $(TEST_BIN)
	@./$(TEST_BIN)

run: $(SHELL_BIN)
	@./$(SHELL_BIN)

clean:
	@rm -rf $(BIN_DIR) $(BUILD)

-include $(LIB_OBJS:.o=.d) $(MAIN_OBJ:.o=.d) $(BUILD)/unit_tests.d
