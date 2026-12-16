/**
 * @file module.hpp
 * @brief C++ wrapper over the module parts of the C surface.
 */
#pragma once

#include <phalanx/boundary.h>

namespace phalanx {

/// The boundary version this SDK describes; see #PHALANX_BOUNDARY_VERSION.
inline constexpr int boundary_version = PHALANX_BOUNDARY_VERSION;

/**
 * @brief Builds the declaration a module makes when it connects, stamped with
 * the boundary version this SDK describes.
 *
 * @param name The module's name, unique within an instance.
 * @param version The module's own version.
 * @return The declaration to hand to the framework.
 */
constexpr phalanx_module_info make_module_info(const char* name, const char* version) noexcept {
    return phalanx_module_info{boundary_version, name, version};
}

} // namespace phalanx
