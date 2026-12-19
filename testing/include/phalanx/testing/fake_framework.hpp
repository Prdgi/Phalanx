/**
 * @file fake_framework.hpp
 * @brief A stand-in for a framework instance, for testing a module on its own.
 */
#pragma once

#include <phalanx/boundary.h>

#include <string>
#include <vector>

/// Test support for modules.
namespace phalanx::testing {

/**
 * @brief Stands in for a framework instance so that a module can be tested
 * without the framework library.
 *
 * It applies the checks a real instance applies when a module connects.
 */
class fake_framework {
  public:
    /**
     * @brief Connects a module.
     *
     * @param info The declaration the module makes.
     * @return True if accepted. A module is refused if it was built against
     * another boundary version, declares no provider, name or version, has a
     * provider or name that is not valid (see phalanx::valid_name), or reuses
     * the provider and name of a module already connected.
     */
    bool connect(const phalanx_module_info& info);

    /// @return Each connected module as "provider:name", such as
    /// "Phalanx:module-manager", in the order they connected.
    const std::vector<std::string>& connected_modules() const noexcept { return connected_; }

  private:
    std::vector<std::string> connected_;
};

} // namespace phalanx::testing
