#include <phalanx/names.hpp>
#include <phalanx/testing/fake_framework.hpp>

#include <algorithm>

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
    if (std::find(connected_.begin(), connected_.end(), info.name) != connected_.end()) {
        return false;
    }
    connected_.emplace_back(info.name);
    return true;
}

} // namespace phalanx::testing
