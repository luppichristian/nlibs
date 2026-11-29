# Repository guidance

- `headers/arena.h` and `headers/term.h` are standalone C headers. Keep each usable without the build systems or the other header.
- Define the relevant implementation macro in exactly one translation unit. Keep declarations usable from C and C++.
- Tests should run without an interactive terminal; note when a check requires a console.
- Run `make test`, or use the CMake/CTest commands in the README. `make test-cpp` exercises the optional C++ implementation build.
- BBS v0.10 requires `bbs build` before `bbs test -t "*"` for this multi-test project.
