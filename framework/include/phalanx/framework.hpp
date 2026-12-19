/**
 * @file framework.hpp
 * @brief The framework API a host uses.
 */
#pragma once

#include <phalanx/boundary.h>

#include <cstdint>
#include <string_view>

namespace phalanx {

/// The outcome of connecting a module. phalanx::check_module returns every
/// value but name_taken, which only instance::connect can find.
enum class connect_result {
    accepted,                ///< The module may connect.
    unsupported_boundary,    ///< Built against a boundary version this framework does not support.
    missing_name_or_version, ///< Declared no name or no version.
    missing_provider,        ///< Declared no provider.
    invalid_name,            ///< Its provider or name is not valid; see phalanx::valid_name.
    name_taken,              ///< A module with the same provider and name is already connected.
};

/// @return The framework's own version, such as "0.1.0".
std::string_view framework_version() noexcept;

/**
 * @param version A boundary version a module declares.
 * @return Whether this framework accepts modules built against @p version.
 */
bool supports_boundary_version(std::int32_t version) noexcept;

/**
 * @brief Checks a module's declaration before it connects.
 *
 * @param info The declaration the module makes.
 * @return Whether the module may connect, and if not, why.
 */
connect_result check_module(const phalanx_module_info& info) noexcept;

} // namespace phalanx
