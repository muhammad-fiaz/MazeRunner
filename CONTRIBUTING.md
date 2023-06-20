# Contributing to MazeRunner

Thanks for your interest in MazeRunner.

## Setup

1. Install a C++23 compiler (GCC 13+, Clang 19+, MSVC 2022 17.6+, or recent Apple Clang) and CMake 3.25+.
2. Clone the repository:
   ```sh
   git clone https://github.com/muhammad-fiaz/MazeRunner.git
   cd MazeRunner
   ```
3. Configure and build:
   ```sh
   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
   cmake --build build --config Release
   ```

## Code style

- Standard C++23 only; no third-party runtime dependencies.
- Keep game logic separate from terminal/platform I/O.
- Prefer RAII, `std::expected`, `enum class`, and clear ownership. No raw owning pointers and no global mutable state.
- Match the existing naming and file layout (`src/core`, `maze`, `game`, `ai`, `ui`, `platform`, `storage`).
- Add SPDX license headers to new source files.
- Keep OS-specific code inside `src/platform`.

## Testing

Run tests before opening a pull request:

```sh
ctest --test-dir build -C Release --output-on-failure
```

Add or update tests for gameplay rules, maze generation, AI behaviour, scoring, and save/load changes. Generated maps must remain winnable.

## Commits

- Keep commits focused and descriptive.
- Use the imperative mood (for example: `Add phantom wall-cross warning`).
- Do not commit build output or local save data.

## Pull requests

- Describe the problem and the approach.
- Include the commands you used to build and test.
- Note any platform limitations honestly; only claim a compiler/OS as tested if you built and ran it there.
- Keep changes small and reviewable when possible.
