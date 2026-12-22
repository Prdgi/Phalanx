#pragma once

#include <phalanx/framework.hpp>

#include <string>

namespace phalanx::host {

// What the host prints when it refuses a module: the connect_result by name,
// then the provider and name the module declared, each only if it is valid. So
// no missing field is read, and no text that could garble the output is echoed.
std::string refusal_message(const phalanx_module_info& module, connect_result reason);

} // namespace phalanx::host
