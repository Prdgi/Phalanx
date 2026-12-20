/**
 * @file instance.hpp
 * @brief A running copy of the framework, as a host creates and stops it.
 */
#pragma once

#include <phalanx/boundary.h>
#include <phalanx/framework.hpp>

#include <cstddef>
#include <memory>

namespace phalanx {

/// The outcome of connecting a module to an instance.
struct connection {
    /// Whether the module was accepted, and if not, why.
    connect_result result;
    /// The module's own module surface; null unless accepted. Valid for the instance's lifetime.
    const phalanx_module_surface* surface;
};

/// The largest payload an instance accepts unless its host sets another limit.
inline constexpr std::size_t default_max_payload_size = 20 * 1024 * 1024;

/// What a host chooses about an instance when it creates it.
struct instance_options {
    /// The largest payload, in bytes, that the instance accepts at submission.
    std::size_t max_payload_size = default_max_payload_size;
};

/**
 * @brief A running copy of the framework, with its own queue, worker and
 * module set.
 *
 * Its worker starts when the instance is created. Destroying the instance
 * stops it. The instance refuses a command whose payload is larger than
 * instance_options::max_payload_size, which is fixed when the instance is
 * created.
 */
class instance {
  public:
    /// Creates an instance with the default options.
    instance();
    /// @param options What the host chooses about the instance.
    explicit instance(const instance_options& options);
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
