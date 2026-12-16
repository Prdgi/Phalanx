# Writing a module

A module reaches the framework only through the SDK: the stable C surface in `phalanx/boundary.h` and its C++ wrapper. It never links against the framework library. That keeps a module buildable and testable on its own.

## Layout

Copy `modules/module-manager` as a starting point:

```
modules/<name>/
  CMakeLists.txt        builds on its own, or inside the framework build
  README.md             the module's own documentation page
  include/phalanx/modules/<name>.h
  src/
  tests/unit/           TEST_CASE tests
  tests/behaviour/      SCENARIO tests, written in glossary terms
```

## Declaring the module

Every module exports one C function named `phalanx_module_info_<id>`, where `<id>` is the module's folder name with each `-` replaced by `_`. It returns the declaration the module makes when it connects:

```cpp
extern "C" const phalanx_module_info* phalanx_module_info_my_module(void) {
    static constexpr auto info = phalanx::make_module_info("my-module", "0.1.0");
    return &info;
}
```

## Building

Inside the framework build, add the folder name to `PHALANX_MODULES`:

```powershell
cmake --preset msvc -DPHALANX_MODULES="module-manager;my-module"
```

On its own, the module's `CMakeLists.txt` first looks for an installed `phalanx` package, and downloads the framework if there is none:

```powershell
cmake -S modules/my-module -B build/my-module
cmake --build build/my-module --config Debug
ctest --test-dir build/my-module -C Debug
```

## Testing

Link `phalanx::testing` and connect the module to a `phalanx::testing::fake_framework`, which applies the same checks a real instance does. Register suites with `phalanx_add_test_suite(<name> KIND unit|behaviour SOURCES ... LINK ...)`, so that `ctest -L unit` and `ctest -L behaviour` select them.
