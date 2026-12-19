#include <phalanx/framework.hpp>
#include <phalanx/names.hpp>

namespace phalanx {

namespace {

bool missing(const char* text) noexcept { return text == nullptr || *text == '\0'; }

} // namespace

std::string_view framework_version() noexcept { return PHALANX_FRAMEWORK_VERSION; }

bool supports_boundary_version(std::int32_t version) noexcept {
    return version == PHALANX_BOUNDARY_VERSION;
}

// The version is checked first: a module built against another version may
// lay out every other field differently.
connect_result check_module(const phalanx_module_info& info) noexcept {
    if (!supports_boundary_version(info.boundary_version)) {
        return connect_result::unsupported_boundary;
    }
    if (missing(info.name) || missing(info.version)) {
        return connect_result::missing_name_or_version;
    }
    if (missing(info.provider)) {
        return connect_result::missing_provider;
    }
    if (!valid_name(info.provider) || !valid_name(info.name)) {
        return connect_result::invalid_name;
    }
    return connect_result::accepted;
}

} // namespace phalanx
