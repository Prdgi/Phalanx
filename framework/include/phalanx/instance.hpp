/**
 * @file instance.hpp
 * @brief A running copy of the framework, as a host creates and stops it.
 */
#pragma once

#include <phalanx/boundary.h>
#include <phalanx/framework.hpp>

#include <memory>

namespace phalanx {

/// The outcome of connecting a module to an instance.
struct connection {
    /// Whether the module was accepted, and if not, why.
    connect_result result;
    /// The module's own module surface; null unless accepted. Valid for the instance's lifetime.
    const phalanx_module_surface* surface;
};

/**
 * @brief A running copy of the framework, with its own queue, worker and
 * module set.
 *
 * Its worker starts when the instance is created. Destroying the instance
 * stops it.
 */
class instance {
  public:
    instance();
    ~instance();
    instance(const instance&) = delete;
    instance& operator=(const instance&) = delete;
    instance(instance&&) = delete;
    instance& operator=(instance&&) = delete;

    /**
     * @brief Connects a module.
     *
     * Applies phalanx::check_module, and also refuses a module whose provider
     * and name a connected module already has, with connect_result::name_taken.
     * The same name under another provider is accepted. Safe to call from
     * several threads at once.
     *
     * @param info The declaration the module makes.
     * @return Whether the module was accepted and, if so, its module surface.
     */
    connection connect(const phalanx_module_info& info);

    /**
     * @brief Stops accepting commands, finishes those already submitted, then
     * stops the worker. Calling it again does nothing.
     */
    void stop();

  private:
    class state;
    std::unique_ptr<state> state_;
};

} // namespace phalanx
