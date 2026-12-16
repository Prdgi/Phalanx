#include <phalanx/testing/fake_framework.hpp>

#include <algorithm>

namespace phalanx::testing {

bool fake_framework::connect(const phalanx_module_info& info) {
    if (info.boundary_version != PHALANX_BOUNDARY_VERSION) {
        return false;
    }
    if (info.name == nullptr || *info.name == '\0' || info.version == nullptr ||
        *info.version == '\0') {
        return false;
    }
    if (std::find(connected_.begin(), connected_.end(), info.name) != connected_.end()) {
        return false;
    }
    connected_.emplace_back(info.name);
    return true;
}

} // namespace phalanx::testing
