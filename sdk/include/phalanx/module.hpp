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

/// Whether the framework took a submitted command.
enum class submit_result {
    accepted = PHALANX_SUBMIT_ACCEPTED, ///< Queued for processing.
    refused = PHALANX_SUBMIT_REFUSED,   ///< Not queued.
};

/**
 * @brief What a connected module uses to reach its instance: a thin view over
 * the C module surface.
 *
 * Copying it is cheap. It stays valid while the module is connected.
 */
class module_surface {
  public:
    /// @param surface The C module surface the framework handed over on connect.
    explicit module_surface(const phalanx_module_surface& surface) noexcept : surface_{&surface} {}

    /**
     * @brief Registers an observer for its path and every path below it.
     *
     * Observers run stage by stage: every observer in an earlier stage runs
     * before any in a later one. Within a stage, observers on shorter paths run
     * first. Observers on the same path run in the order their run-before and
     * run-after declarations give, and otherwise in the order they registered.
     * @param observer The observer, declared as plain data. The framework copies it.
     */
    void observe(const phalanx_observer_decl& observer) const {
        surface_->register_observer(surface_->module, &observer);
    }

    /**
     * @brief Submits a command. Never blocks.
     * @param path The command's path, such as "/a".
     * @return Whether the command was accepted.
     */
    submit_result submit(const char* path) const {
        return static_cast<submit_result>(surface_->submit(surface_->module, path));
    }

  private:
    const phalanx_module_surface* surface_;
};

} // namespace phalanx
