# module-manager

The core module that loads and manages other modules, so that the framework itself stays platform and filesystem agnostic.

It currently only declares itself; loading comes later.

Build and test it on its own:

```powershell
cmake -S modules/module-manager -B build/module-manager
cmake --build build/module-manager --config Debug
ctest --test-dir build/module-manager -C Debug
```
