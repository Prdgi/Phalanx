#pragma once

#include <phalanx/boundary.h>

#include <span>

namespace phalanx::host {

// The modules compiled into this build, in the order PHALANX_MODULES lists them.
std::span<const phalanx_module_info* const> compiled_modules() noexcept;

} // namespace phalanx::host
