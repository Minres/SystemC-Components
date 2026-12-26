# AGENTS.md — C++ Project Conventions

## Project Description

SystemC-Components (SCC) is a lightweight C++ library for SystemC and TLM 2.0 modeling. It provides reusable infrastructure for virtual platforms and hardware simulation, including logging, CCI-based configuration, signal tracing, transaction recording, register models, memories, and address-based transaction routing.

The library includes bus and network protocol models such as APB, AHB, AXI/ACE, CHI, TileLink, SPI, UART, and CXS, plus TLM-to-pin-level adapters for supported protocols.

- `src/common/`: general-purpose C++ utilities.
- `src/sysc/`: SystemC and TLM support, configuration, tracing, and transaction recording.
- `src/interfaces/`: protocol definitions, sockets, and protocol implementations.
- `src/components/`: reusable simulation components, including routers and clock/reset generators.
- `examples/`: integration examples demonstrating library features and protocol adapters.
- `tests/`: regression and unit tests.
- `third_party/`: bundled dependencies and supporting libraries.
- `doc/`: API documentation sources.

## Build System

- Build tool: CMake 3.25+ with Ninja generator. Use CTest from the same CMake installation.
- Use direnv or another environment setup to provide the required compiler, CMake, Ninja, Conan, and clang-tidy versions on PATH. Keep the toolchain and Conan configuration consistent between configure and build steps, especially when using ccache.
- Presets write to `build/<preset>`. Build the preset directory, not the top-level `build` directory.
- Configure, build, and test the default C++17 configuration from the repository root:

```bash
cmake --preset Debug \
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
    -DENABLE_CLANG_TIDY=ON -DENABLE_SANITIZER=ON
cmake --build build/Debug --parallel
ctest --test-dir build/Debug --output-on-failure
```

- For C++14, use the same configure options with `--preset DebugCXX14`, then build and test `build/DebugCXX14`. Use `DebugCXX20` and `build/DebugCXX20` for C++20 compatibility checks.
- To collect independent build failures, append `-- -k 0` to the Ninja build command.
- For an offline build with cached dependencies, add `-DCONAN_INSTALL_ARGS='--build=missing;--no-remote'` when configuring. Do not use this option when dependencies need downloading.
- Clean: `cmake --build build/Debug --target clean`.

## Compilation Database

- Always generate `compile_commands.json` via `-DCMAKE_EXPORT_COMPILE_COMMANDS=ON`
- Symlink to project root: `ln -sfn build/Debug/compile_commands.json .`
- The Clangd MCP server depends on this file
- Each preset has its own database at `build/<preset>/compile_commands.json`. Use the matching database for C++14 diagnostics; keep the root symlink pointing to Debug unless intentionally switching the editor configuration.

## Coding Standards
- C++17 as default; C++14 as minimum built using cmake preset DebugCXX14 and C++20 compatibility built using cmake preset DebugCXX20
- Smart pointers (std::unique_ptr, std::shared_ptr) — no raw owning pointers
- RAII for all resource management
- Use nonstd::span and nonstd::string_view over raw pointers and const char*
- Prefer std::expected or nonstd::optional over error codes
- No `using namespace std;` in headers

## Static Analysis

- Use `-DENABLE_CLANG_TIDY=ON` with cmake in the configure step
- `.clang-tidy` treats all enabled diagnostics as errors. Distinguish compiler errors from lint findings when analyzing build failures.
- CMake disables `modernize-use-nodiscard` for C++14 because `SCC_NODISCARD` intentionally expands to nothing there. Keep the check enabled for C++17 and later; do not add duplicate annotations.
- Preserve bundled `nonstd` implementations. Use narrow, documented suppressions for reviewed findings in those headers rather than disabling checks project-wide.
- Keep bundled CCI include directories marked `SYSTEM` to avoid dependency overload warnings in consumers.
- The explicit `clang-tidy-fix` build target uses the same standard-specific settings as normal builds. Review its diff before accepting automated edits.

## Sanitisers

- Enable ASan + UBSan explicitly with `-DENABLE_SANITIZER=ON`; the Debug presets do not enable them by default. This option adds compile and link flags plus `-fno-omit-frame-pointer`.
- Prefer `ENABLE_SANITIZER` over setting only `CMAKE_CXX_FLAGS`, so the SystemC compatibility workaround is applied.
- Standalone C++14 sanitizer builds using SystemC 2.x automatically disable stack-use-after-return instrumentation because QuickThreads does not preserve ASan fake stacks. ASan and UBSan otherwise remain enabled. This covers build-time test discovery and test execution without an `ASAN_OPTIONS` override.
- Keep this workaround scoped to C++14/SystemC 2.x. C++17 and later retain their normal sanitizer checks.
- Thread-safety builds: disable `ENABLE_SANITIZER` and use `-DCMAKE_CXX_FLAGS="-fsanitize=thread"`. Run these separately from ASan + UBSan builds.
- Always run tests under sanitisers before marking work complete

## File Layout
- Headers and sources in the same directory
- directory hierarchy below src/sysc, src/interfaces and src/components follow namespace hierarchy
- Tests: `tests/` (Catch2 Test framework)

## Coding guidelines

### 1. Think Before Coding

**Don't assume. Don't hide confusion. Surface tradeoffs.**

Before implementing:
- State your assumptions explicitly. If uncertain, ask.
- If multiple interpretations exist, present them - don't pick silently.
- If a simpler approach exists, say so. Push back when warranted.
- If something is unclear, stop. Name what's confusing. Ask.

### 2. Simplicity First

**Minimum code that solves the problem. Nothing speculative.**

- No features beyond what was asked.
- No abstractions for single-use code.
- No "flexibility" or "configurability" that wasn't requested.
- No error handling for impossible scenarios.
- If you write 200 lines and it could be 50, rewrite it.

Ask yourself: "Would a senior engineer say this is overcomplicated?" If yes, simplify.

### 3. Surgical Changes

**Touch only what you must. Clean up only your own mess.**

When editing existing code:
- Don't "improve" adjacent code, comments, or formatting.
- Don't refactor things that aren't broken.
- Match existing style, even if you'd do it differently.
- If you notice unrelated dead code, mention it - don't delete it.

When your changes create orphans:
- Remove imports/variables/functions that YOUR changes made unused.
- Don't remove pre-existing dead code unless asked.

The test: Every changed line should trace directly to the user's request.

### 4. Goal-Driven Execution

**Define success criteria. Loop until verified.**

Transform tasks into verifiable goals:
- "Add validation" → "Write tests for invalid inputs, then make them pass"
- "Fix the bug" → "Write a test that reproduces it, then make it pass"
- "Refactor X" → "Ensure tests pass before and after"

For multi-step tasks, state a brief plan:
```
1. [Step] → verify: [check]
2. [Step] → verify: [check]
3. [Step] → verify: [check]
```

Strong success criteria let you loop independently. Weak criteria ("make it work") require constant clarification.

### 5. Harness

For code changes, rebuild the affected preset and run its CMake tests with the matching CTest executable. Always run `ctest --test-dir build/Debug --output-on-failure`. For C++14 changes, also run `ctest --test-dir build/DebugCXX14 --output-on-failure`. "Done" means the required builds and test runs do not report errors.

Several test directories require C++17 or later, so the C++14 suite is smaller. A failed Catch2 discovery step means the registered suite may be incomplete; fix the build before treating a test run as complete.

For documentation-only changes, review commands against the current CMake files and run `git diff --check`. A full rebuild is not required.

### 6. Loops & Autonomy

Sections 4 and 5 define the loop and how to verify it. These rules govern running it without me approving every turn.

- "Done" is defined in section 5. If a task has no programmatic check, say so before starting rather than looping with no stop condition.
- Prefer the built-in autonomy commands over asking me to type "continue":
  - `/goal <verifiable end state>` for "keep working until it's correct" (test-fix-retest cycles, lint-clean, migrations with a clear stop condition).
  - `/loop <interval, or until: condition>` for polling or repeating a check (watch CI, re-run a suite).
  - `/batch <one mechanical change>` for a repetitive edit spread across many files. Requires git; it spawns parallel worktree agents and opens a PR per agent, so it also multiplies token usage.
- The `/goal` completion check is read from your output by a separate evaluator model, not from the filesystem. State conditions you can demonstrate in the transcript (show the passing test run), not silent file assertions.
- Always work on a git branch so changes can be reverted. Never start an autonomous loop without an iteration cap.
- Loops are for code with programmatic verification. Do not loop on judgment-heavy work, design decisions, or long compute jobs (training runs, quantization sweeps). Those are a script or my call, not a loop.
- If you are still stuck when the cap is reached, stop. Document what is blocking progress, what you tried, and suggested next steps. Do not thrash.

### Text

Rules for human-readable text you produce (PR descriptions, comments, docstrings, commit messages, docs):

- No em-dashes or other long dashes. Use commas, periods, or parentheses instead.
- Cut filler and hedging: "um", "basically", "essentially", "it's worth noting", "of course".
- Vary sentence length. Do not pad a short, correct statement into a long fuzzy one, and do not chain choppy fragments either.
- Avoid the usual LLM tells: no "it's not just X, it's Y", no "delve", no overwrought openers.
- Reread what you wrote before you finish. Delete anything that does not earn its place.
