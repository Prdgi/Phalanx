// Stands in for the generated list of compiled-in modules, so the host's own
// main meets a module that declares no name.
#include "compiled_modules.hpp"

#include <array>

namespace phalanx::host {

std::span<const phalanx_module_info* const> compiled_modules() noexcept {
    static constexpr phalanx_module_info nameless{PHALANX_BOUNDARY_VERSION, nullptr, "1.0.0",
                                                  "Example"};
    static constexpr std::array modules{&nameless};
    return modules;
}

} // namespace phalanx::host
