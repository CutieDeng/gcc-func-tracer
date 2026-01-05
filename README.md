# func-tracer

A GCC plugin that automatically instruments function entry/exit points with trace output.

## Features

- Prints `enter <function>` / `leave <function>` to stderr
- Dynamic indentation based on call depth
- Full function signatures (namespace, class, parameters)
- Exception-safe: `leave` prints even when exceptions are thrown
- Compile-time filtering via replaceable decision library
- Cross-platform: macOS and Linux

## Build

Requires: GCC 14/15, Racket (for Makefile generation)

```bash
# Generate Makefile
racket build-makefile.rkt

# Build
make

# Test
make test
```

## Usage

```bash
# Basic usage
gcc -fplugin=./out/func_tracer.dylib mycode.c -o mycode

# With custom filter
gcc -fplugin=./out/func_tracer.dylib \
    -fplugin-arg-func_tracer-filter=./my_filter.so \
    mycode.c -o mycode
```

## Example Output

```
enter main
  enter foo(int)
    enter bar()
    leave bar()
  leave foo(int)
leave main
```

## Custom Filter

Create a shared library implementing:

```c
// Return 1 to trace, 0 to skip
int trace_should_instrument(const char* func_name,
                            const char* file_name,
                            int line);
```

## License

GPL-compatible (required for GCC plugins)
