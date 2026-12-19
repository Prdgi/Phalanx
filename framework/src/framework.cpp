#include <phalanx/framework.hpp>

namespace phalanx {

std::string_view framework_version() noexcept { return PHALANX_FRAMEWORK_VERSION; }

bool supports_boundary_version(std::int32_t version) noexcept {
    return version == PHALANX_BOUNDARY_VERSION;
}

connect_result check_module(const phalanx_module_info& info) noexcept {
    if (!supports_boundary_version(info.boundary_version)) {
        return connect_result::unsupported_boundary;
    }
    if (info.name == nullptr || *info.name == '\0' || info.version == nullptr ||
        *info.version == '\0') {
        return connect_result::missing_name_or_version;
    }
    return connect_result::accepted;
}

} // namespace phalanx
