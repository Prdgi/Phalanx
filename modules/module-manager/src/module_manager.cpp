#include <phalanx/module.hpp>
#include <phalanx/modules/module_manager.h>

namespace {
constexpr phalanx_module_info info =
    phalanx::make_module_info("module-manager", PHALANX_MODULE_VERSION);
} // namespace

extern "C" const phalanx_module_info* phalanx_module_info_module_manager(void) { return &info; }
