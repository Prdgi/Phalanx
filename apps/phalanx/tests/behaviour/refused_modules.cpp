// Stands in for the generated list of compiled-in modules, so that the host is
// built with one module it must refuse, chosen by PHALANX_REFUSED_MODULE.
#include "compiled_modules.hpp"

namespace phalanx::host {

namespace {

[[maybe_unused]] constexpr phalanx_module_info unsupported_boundary{PHALANX_BOUNDARY_VERSION + 1,
                                                                    "newer", "1.0.0", "Example"};
[[maybe_unused]] constexpr phalanx_module_info null_name{PHALANX_BOUNDARY_VERSION, nullptr, "1.0.0",
                                                         "Example"};
[[maybe_unused]] constexpr phalanx_module_info no_provider{PHALANX_BOUNDARY_VERSION, "orphan",
                                                           "1.0.0", nullptr};
[[maybe_unused]] constexpr phalanx_module_info colon_in_name{PHALANX_BOUNDARY_VERSION, "bad:name",
                                                             "1.0.0", "Example"};

} // namespace

std::span<const phalanx_module_info* const> compiled_modules() noexcept {
    static const phalanx_module_info* const modules[] = {&PHALANX_REFUSED_MODULE};
    return modules;
}

} // namespace phalanx::host
