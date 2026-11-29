# nlibs

A collection of independent, single-header C libraries in [`headers/`](headers). Copy the header you need into your project and compile its implementation in one source file.

| Header | Purpose |
| --- | --- |
| [arena.h](headers/arena.h) | Arena allocation with fixed, growable, parent-backed, and caller-supplied storage. |
| [term.h](headers/term.h) | Cell-based terminal drawing and keyboard input for Windows consoles and Unix-like terminals. |

The headers require C11, or C++11 when compiled as C++. They have no dependencies on each other or on the build systems in this repository.

## Using a header

Define its implementation macro before including it in **one** translation unit. Include it normally in any other source files. 

Here's a minimal example:

```c
#define ARENA_IMPLEMENTATION
#include "arena.h"
#include <stdio.h>

int main(void) {
    arena_t *arena = arena_create_dynamic(4096);
    if (!arena) return 1;

    char *message = arena_strdup(arena, "Hello from an arena!");
    if (!message) {
        arena_destroy(arena);
        return 1;
    }
    puts(message);
    arena_destroy(arena);
    return 0;
}
```

The [examples](examples) directory has a longer program for each library. The comments in the headers describe the complete APIs and their configuration hooks.

## Build and test

The build files compile the examples and tests; they are optional when using the headers. The automated tests cover arena behavior, terminal drawing and input, and use of both headers across translation units. A POSIX pseudo-terminal test exercises real terminal initialization and restoration without requiring an interactive terminal. It skips when a pseudo-terminal is unavailable and on Windows. With CMake, CTest marks that case as skipped; BBS v0.10 reports it as passed.

### CMake

Requires CMake 3.20 or newer and a C11 compiler:

```sh
cmake -S . -B build-cmake
cmake --build build-cmake --config Debug
ctest --test-dir build-cmake -C Debug --output-on-failure
```

Examples and tests are enabled by default for a top-level build. Set `NLIBS_BUILD_EXAMPLES=OFF` or `NLIBS_BUILD_TESTS=OFF` when configuring to disable either. Both default to off when this repository is included with `add_subdirectory()`; consumers can link `nlibs::arena` and/or `nlibs::term` to obtain the include directory and language requirements.

To also compile and test the implementations as C++11, configure with `-DNLIBS_BUILD_CPP_TESTS=ON` and use the same build and CTest commands. This optional test requires a C++ compiler.

### Make

Requires GNU Make and a GCC- or Clang-compatible C compiler:

```sh
make
make test
make clean
```

Use `make CC=clang` and `make CC=clang test` if `cc` is not available, as on some Windows installations.

### BBS

Install [Better Build System](https://github.com/luppichristian/bbs), CMake, and a supported C compiler:

```sh
bbs build
bbs test -t "*"
bbs run -t arena_example
```

## License

[MIT](LICENSE). Each header also contains its license notice.
