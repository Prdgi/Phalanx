#include <phalanx/names.hpp>
#include <phalanx/testing/fake_framework.hpp>

#include <algorithm>
#include <string>
#include <utility>

namespace phalanx::testing {

namespace {

bool missing(const char* text) noexcept { return text == nullptr || *text == '\0'; }

} // namespace

bool fake_framework::connect(const phalanx_module_info& info) {
    if (info.boundary_version != PHALANX_BOUNDARY_VERSION) {
        return false;
    }
    // valid_name also refuses a missing provider or name.
    if (missing(info.version) || !valid_name(info.provider) || !valid_name(info.name)) {
        return false;
    }
    // valid_name never allows ':', so "provider:name" names one module.
    std::string identity = std::string{info.provider} + ':' + info.name;
    if (std::find(connected_.begin(), connected_.end(), identity) != connected_.end()) {
        return false;
    }
    connected_.push_back(std::move(identity));
    return true;
}

} // namespace phalanx::testing
