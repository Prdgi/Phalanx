/**
 * @file module.hpp
 * @brief C++ wrapper over the module parts of the C surface.
 */
#pragma once

#include <phalanx/boundary.h>

#include <cstddef>
#include <cstdint>
#include <span>

namespace phalanx {

/// The boundary version this SDK describes; see #PHALANX_BOUNDARY_VERSION.
inline constexpr std::int32_t boundary_version = PHALANX_BOUNDARY_VERSION;

/**
 * @brief Builds the declaration a module makes when it connects, stamped with
 * the boundary version this SDK describes.
 *
 * @param provider Who supplies the module, such as "Phalanx". Valid as
 * phalanx::valid_name defines.
 * @param name The module's name. Valid as phalanx::valid_name defines; no two
 * modules of an instance share both provider and name.
 * @param version The module's own version.
 * @return The declaration to hand to the framework.
 */
constexpr phalanx_module_info make_module_info(const char* provider, const char* name,
                                               const char* version) noexcept {
    return phalanx_module_info{boundary_version, name, version, provider};
}

/// Whether the framework took a submitted command.
enum class submit_result {
    accepted = PHALANX_SUBMIT_ACCEPTED, ///< Queued for processing.
    refused = PHALANX_SUBMIT_REFUSED,   ///< Not queued.
};

/// Whether the framework took a registered observer.
enum class register_result {
    accepted = PHALANX_REGISTER_ACCEPTED, ///< Registered.
    refused = PHALANX_REGISTER_REFUSED,   ///< Not registered; the observer never runs.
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
     * Refused if its function is null, its path is not valid (see
     * phalanx_command_decl::path), its stage is not valid (see
     * phalanx_observer_decl::stage), its name is not valid (see
     * phalanx_observer_decl::observer_name), or a run-before or run-after
     * reference is neither a valid name nor provider:module:observer (see
     * phalanx_observer_decl::run_before). Also refused, never thrown, when the
     * framework runs out of memory.
     * @return Whether the observer was registered.
     */
    [[nodiscard]] register_result observe(const phalanx_observer_decl& observer) const {
        return static_cast<register_result>(
            surface_->register_observer(surface_->module, &observer));
    }

    /**
     * @brief Submits a command. Never waits for it to be processed.
     *
     * The framework copies the path, payload, format and entries before
     * returning. It may wait briefly while another module's command is copied. When memory
     * runs out later, an accepted command may be cut short between stages; see
     * phalanx_module_surface::submit.
     * @param path The command's path, such as "/a". Refused if not valid; see
     * phalanx_command_decl::path. Also refused, never thrown, when the
     * framework runs out of memory.
     * @param payload The command's payload; empty by default. Refused if its
     * bytes, the format's length and the entries' names and values together are
     * over the instance's size limit; see phalanx_module_surface::submit. The size is checked
     * before any byte is read.
     * @param format The payload's format, such as "application/json", or null
     * or "" for none. Refused if longer than #PHALANX_FORMAT_LIMIT bytes, and
     * read at most one byte past whichever limit it reaches first.
     * @param entries The metadata entries every observer of the command reads;
     * none by default. Refused if there are more than
     * #PHALANX_ENTRY_COUNT_LIMIT, or if one has a null or invalid name, a name
     * given twice, whatever its case, or null data and a size; see
     * phalanx_metadata_entry.
     * @return Whether the command was accepted.
     */
    [[nodiscard]] submit_result submit(const char* path, std::span<const std::byte> payload = {},
                                       const char* format = nullptr,
                                       std::span<const phalanx_metadata_entry> entries = {}) const {
        const phalanx_command_decl command{path, entries.data(), entries.size()};
        const phalanx_payload carried{payload.data(), payload.size(), format};
        return static_cast<submit_result>(surface_->submit(surface_->module, &command, &carried));
    }

  private:
    const phalanx_module_surface* surface_;
};

} // namespace phalanx
