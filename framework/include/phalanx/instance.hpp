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

/// The payload limit an instance has unless its host sets another: 20 MiB,
/// that is 20,971,520 bytes.
inline constexpr std::size_t default_payload_limit = std::size_t{20} * 1024 * 1024;

/// What a host sets when it creates an instance, fixed for the instance's life.
struct instance_options {
    /**
     * @brief The most bytes a submitted payload may hold, counting its data and
     * its format tag, without the tag's terminating '\0'.
     *
     * A command whose payload is larger is refused when it is submitted. A
     * payload of exactly this size is accepted, unless its format tag is over
     * its own bound, #PHALANX_FORMAT_LIMIT, which no instance changes.
     */
    std::size_t payload_limit = default_payload_limit;
};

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
 * stops it. When there is no memory to work out which observers run in a stage
 * of a command, the worker skips the rest of that command and goes on with the
 * next; see phalanx_module_surface::submit.
 */
class instance {
  public:
    /// @param options The settings the instance keeps for its life; the
    /// defaults when omitted.
    explicit instance(const instance_options& options = {});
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
     * @brief Stops accepting commands, finishes those already submitted, except
     * any it has to skip for lack of memory, then stops the worker. Calling it
     * again does nothing.
     */
    void stop();

  private:
    class state;
    std::unique_ptr<state> state_;
};

} // namespace phalanx
