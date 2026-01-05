# GCC Function Tracer Plugin Makefile

# Compiler setup - prefer GCC 15
CXX := $(shell which g++-15 2>/dev/null || echo g++)
CC := $(shell which gcc-15 2>/dev/null || echo gcc)

# GCC plugin include path
PLUGIN_DIR := $(shell $(CXX) -print-file-name=plugin)
PLUGIN_INCLUDE := $(PLUGIN_DIR)/include

# Platform detection
UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Darwin)
    # macOS
    SO_EXT := dylib
    PLATFORM_LDFLAGS := -undefined dynamic_lookup
    # GMP/MPC/MPFR paths (Homebrew)
    GMP_PREFIX := $(shell brew --prefix gmp 2>/dev/null)
    MPC_PREFIX := $(shell brew --prefix libmpc 2>/dev/null)
    MPFR_PREFIX := $(shell brew --prefix mpfr 2>/dev/null)
    LIB_INCLUDES := -I$(GMP_PREFIX)/include -I$(MPC_PREFIX)/include -I$(MPFR_PREFIX)/include
else
    # Linux
    SO_EXT := so
    PLATFORM_LDFLAGS :=
    LIB_INCLUDES := $(shell pkg-config --cflags gmp 2>/dev/null)
endif

# Compiler flags
CXXFLAGS := -I$(PLUGIN_DIR) -I$(PLUGIN_INCLUDE) $(LIB_INCLUDES) \
            -fPIC -fno-rtti -O2 -Wall -Wextra -std=c++17
CFLAGS := -fPIC -O2 -Wall -Wextra

# Targets
PLUGIN := func_tracer.$(SO_EXT)
FILTER_LIB := default_filter.$(SO_EXT)

.PHONY: all clean test test-filter info

all: $(PLUGIN) $(FILTER_LIB)

# Print configuration info
info:
	@echo "CXX: $(CXX)"
	@echo "CC: $(CC)"
	@echo "Plugin dir: $(PLUGIN_DIR)"
	@echo "Platform: $(UNAME_S)"
	@echo "Shared lib extension: $(SO_EXT)"
	@echo "CXXFLAGS: $(CXXFLAGS)"

# Build the GCC plugin
$(PLUGIN): func_tracer.cc
	$(CXX) $(CXXFLAGS) -shared $(PLATFORM_LDFLAGS) -o $@ $< -ldl

# Build default filter library (可被用户替换)
$(FILTER_LIB): default_filter.c trace_filter.h
	$(CC) $(CFLAGS) -shared $(PLATFORM_LDFLAGS) -o $@ $<

# Test without filter library (use default built-in logic)
test: $(PLUGIN)
	@mkdir -p test
	@echo "=== Testing C code (no filter library) ==="
	$(CC) -fplugin=./$(PLUGIN) -include stdio.h test/test.c -o test/test_c
	./test/test_c 2>&1 || true
	@echo ""
	@echo "=== Testing C++ code ==="
	$(CXX) -fplugin=./$(PLUGIN) test/test.cpp -o test/test_cpp
	./test/test_cpp 2>&1 || true

# Test with custom filter library
test-filter: $(PLUGIN) $(FILTER_LIB)
	@mkdir -p test
	@echo "=== Testing with filter library ==="
	$(CC) -fplugin=./$(PLUGIN) \
		'-fplugin-arg-func_tracer-filter=./$(FILTER_LIB)' \
		-include stdio.h test/test.c -o test/test_c_filtered
	./test/test_c_filtered 2>&1 || true

clean:
	rm -f $(PLUGIN) $(FILTER_LIB)
	rm -f test/*.o test/test_c test/test_cpp test/test_c_filtered
