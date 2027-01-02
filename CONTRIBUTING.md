# Contributing to Phalanx

Every change is checked against these rules. The [definition of done](#definition-of-done) at the end is the one checklist for every change; issues and pull requests link to it instead of copying it. Where these rules say nothing, the [C++ Core Guidelines](https://isocpp.github.io/CppCoreGuidelines/CppCoreGuidelines) decide.

## Test-driven development

- Write the behaviour test first and watch it fail before writing the code that makes it pass.
- Work in vertical slices: one test, then just enough code to pass it, then the next test.
- Test through public interfaces. A test that breaks on a refactor that changes no behaviour is testing the implementation.
- Behaviour tests (`tests/behaviour/`, `SCENARIO`) describe what a module or the framework does, in glossary terms. Unit tests (`tests/unit/`, `TEST_CASE`) pin down each public function. Code that both kinds share, such as a C module only C can write, goes in `tests/helpers/`.
- A compile-fail probe (`tests/compile/`, labelled `unit`) pins down what must not compile, such as ignoring a `[[nodiscard]]` answer: its CTest test builds the probe and passes only when the compiler's own warning for it appears.
- The pull request lists the tests written first.

## Unit coverage

Unit tests alone must reach **100% of lines and functions** of the SDK, framework, test support (`testing/`) and every module. Behaviour tests do not count toward this. Branch coverage is reported, and reviewers look at it, but it is not gated. Test code, generated code and the host's `main` (`apps/`) are not measured.

The `unit coverage` CI job enforces this. To run it yourself you need GCC and gcovr on Linux or WSL:

```sh
cmake --preset coverage
cmake --build --preset coverage
ctest --preset coverage
gcovr --config gcovr.cfg
```

The preset updates its counters atomically (`-fprofile-update=atomic`), because the framework's worker thread and some tests run instrumented code on several threads at once.

### Excluding code from coverage

Exclude code only when no unit test can reach it, for example a branch that needs real hardware. Mark it in the code with a gcovr marker **followed by a colon and the reason**:

```cpp
handle_device_loss(); // GCOVR_EXCL_LINE: needs a device that disconnects mid-command

// GCOVR_EXCL_START: Windows-only fallback, never built on CI
...
// GCOVR_EXCL_STOP
```

A `_STOP` marker needs no reason, because its `_START` gives one. `scripts/check_coverage_exclusions.py` fails CI on any other marker without a reason. Do not exclude code through gcovr command-line options.

## SOLID

When writing C++, strictly adhere to SOLID principles using modern C++ (C++17/20/23) idioms:

- **Single Responsibility (SRP):** Keep classes small and focused on one cohesive concern. Separate core business/domain logic from I/O, serialization, logging, and memory management. Prefer free functions in namespaces for stateless operations.
- **Open/Closed (OCP):** Favor compile-time polymorphism (templates, C++20 concepts, `std::variant` + `std::visit`) over deep runtime inheritance hierarchies. Only use `virtual` interfaces when runtime dynamism is strictly required.
- **Liskov Substitution (LSP):** Keep inheritance trees shallow. Always mark overriding methods with `override` and declare base destructors `virtual` (or `protected` non-virtual). Never throw unexpected exceptions or silently ignore preconditions in derived classes.
- **Interface Segregation (ISP):** Design narrow, focused abstract interfaces (pure virtual classes with 1–3 methods) or C++20 `concept` constraints. Avoid monolithic "Manager" or "Context" interfaces.
- **Dependency Inversion (DIP):** High-level modules must depend on abstractions (concepts or pure virtual interfaces), not concrete implementations. Inject dependencies via constructors using `std::unique_ptr`, `std::shared_ptr`, or non-owning references (`T&` / `std::span`). Avoid singletons and global state.

## Functions

- Each function does one job.
- Aim for 25 lines or fewer.
- Nest at most 3 levels deep.

## Naming

- `snake_case` for types, functions, variables and files.
- Private data members end in `_`, as in `connected_`.
- Macros start with `PHALANX_`.
- The C surface (`boundary.h`) uses the `phalanx_` prefix.
- Name each file after its main content, as in `fake_framework.hpp` holding `fake_framework`.
- Use only the terms in [CONTEXT.md](CONTEXT.md). Never use the synonyms it lists under _Avoid_.

## Comments

- Explain why, not what. The code already says what.
- No commented-out code. Delete it; git keeps it.
- No `TODO` without a link to an issue, as in `// TODO(https://github.com/Prdgi/Phalanx/issues/12): ...`.
- Document every public declaration with Doxygen (`///` or `/** */`). The `docs` CI job builds them.

## C++ rules

- No raw `new` or `delete`. Use RAII: every resource has one owner, and that owner frees it.
- `const` by default. Make something mutable only when it needs to change.
- Mark a function `noexcept` when it cannot throw.
- No global mutable state.
- Throw exceptions only where the design calls for them, such as an observer reporting failure.
- Only plain types cross the C surface: no C++ classes, references, exceptions or templates.
- The C++ Core Guidelines decide anything these rules leave open.

## Before opening a pull request

- No compiler warnings: MSVC locally, GCC in CI (`PHALANX_WARNINGS_AS_ERRORS=ON`).
- `clang-format` passes: CI runs `clang-format --dry-run --Werror` on every C and C++ file.
- Every CI job passes, including `unit coverage` and `docs`.

## Definition of done

A change is done when every item below holds. This is the only copy: change it here, and every issue and pull request that links to it follows. Tools that copy it into a pull request take the text between the `dod` markers.

<!-- dod:start -->
- [ ] Behaviour test written first, seen failing, now passing
- [ ] Unit tests alone give 100% line and function coverage; branches reviewed
- [ ] Every coverage exclusion carries an in-code reason
- [ ] No compiler warnings; format check passes
- [ ] New public declarations documented (docs job passes)
- [ ] Names use glossary terms, never the "Avoid" synonyms
- [ ] Follows this guide: function size, naming, comments, C++ rules
- [ ] Pull request lists the tests written first
<!-- dod:end -->
