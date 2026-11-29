CC ?= cc
CXX ?= c++
CPPFLAGS ?=
CFLAGS ?= -O2 -Wall -Wextra -Wpedantic
CXXFLAGS ?= -O2 -Wall -Wextra -Wpedantic
CSTD ?= -std=c11
CXXSTD ?= -std=c++11
LDFLAGS ?=
LDLIBS ?=
BUILD_DIR ?= build-make

ifeq ($(OS),Windows_NT)
SHELL := cmd.exe
EXEEXT := .exe
MKDIR = if not exist "$(BUILD_DIR)" mkdir "$(BUILD_DIR)"
else
EXEEXT :=
MKDIR = mkdir -p "$(BUILD_DIR)"
endif

EXAMPLES := $(BUILD_DIR)/arena_example$(EXEEXT) $(BUILD_DIR)/term_example$(EXEEXT)
TESTS := $(BUILD_DIR)/test_arena$(EXEEXT) $(BUILD_DIR)/test_term$(EXEEXT) $(BUILD_DIR)/test_term_pty$(EXEEXT) $(BUILD_DIR)/test_linkage$(EXEEXT)

.PHONY: all examples tests test test-cpp clean
all: examples tests
examples: $(EXAMPLES)
tests: $(TESTS)

test: tests
	"$(BUILD_DIR)/test_arena$(EXEEXT)"
	"$(BUILD_DIR)/test_term$(EXEEXT)"
	"$(BUILD_DIR)/test_term_pty$(EXEEXT)"
	"$(BUILD_DIR)/test_linkage$(EXEEXT)"

test-cpp: $(BUILD_DIR)/test_cpp$(EXEEXT)
	"$(BUILD_DIR)/test_cpp$(EXEEXT)"

$(BUILD_DIR):
	$(MKDIR)

$(BUILD_DIR)/arena_example$(EXEEXT): examples/arena_example.c headers/arena.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) -Iheaders $(CFLAGS) $(CSTD) $< $(LDFLAGS) -o $@ $(LDLIBS)

$(BUILD_DIR)/term_example$(EXEEXT): examples/term_example.c headers/term.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) -Iheaders $(CFLAGS) $(CSTD) $< $(LDFLAGS) -o $@ $(LDLIBS)

$(BUILD_DIR)/test_arena$(EXEEXT): tests/test_arena.c headers/arena.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) -Iheaders $(CFLAGS) $(CSTD) $< $(LDFLAGS) -o $@ $(LDLIBS)

$(BUILD_DIR)/test_term$(EXEEXT): tests/test_term.c headers/term.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) -Iheaders $(CFLAGS) $(CSTD) $< $(LDFLAGS) -o $@ $(LDLIBS)

$(BUILD_DIR)/test_term_pty$(EXEEXT): tests/term_pty.c headers/term.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) -Iheaders $(CFLAGS) $(CSTD) $< $(LDFLAGS) -o $@ $(LDLIBS)

$(BUILD_DIR)/test_cpp$(EXEEXT): tests/test_cpp.cpp headers/arena.h headers/term.h | $(BUILD_DIR)
	$(CXX) $(CPPFLAGS) -Iheaders $(CXXFLAGS) $(CXXSTD) $< $(LDFLAGS) -o $@ $(LDLIBS)

$(BUILD_DIR)/test_linkage$(EXEEXT): tests/linkage_impl.c tests/linkage_main.c headers/arena.h headers/term.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) -Iheaders $(CFLAGS) $(CSTD) tests/linkage_impl.c tests/linkage_main.c $(LDFLAGS) -o $@ $(LDLIBS)

clean:
ifeq ($(OS),Windows_NT)
	@if exist "$(BUILD_DIR)\arena_example.exe" del /Q "$(BUILD_DIR)\arena_example.exe"
	@if exist "$(BUILD_DIR)\term_example.exe" del /Q "$(BUILD_DIR)\term_example.exe"
	@if exist "$(BUILD_DIR)\test_arena.exe" del /Q "$(BUILD_DIR)\test_arena.exe"
	@if exist "$(BUILD_DIR)\test_term.exe" del /Q "$(BUILD_DIR)\test_term.exe"
	@if exist "$(BUILD_DIR)\test_term_pty.exe" del /Q "$(BUILD_DIR)\test_term_pty.exe"
	@if exist "$(BUILD_DIR)\test_cpp.exe" del /Q "$(BUILD_DIR)\test_cpp.exe"
	@if exist "$(BUILD_DIR)\test_linkage.exe" del /Q "$(BUILD_DIR)\test_linkage.exe"
else
	$(RM) $(EXAMPLES) $(TESTS) $(BUILD_DIR)/test_cpp$(EXEEXT)
endif
