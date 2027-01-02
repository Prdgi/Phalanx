/**
 * @file command.hpp
 * @brief C++ wrapper over the command surface an observer reads a command
 * through.
 */
#pragma once

#include <phalanx/boundary.h>
#include <phalanx/names.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace phalanx {

/**
 * @brief What an observer reads its command through: a read-only view over
 * the C command surface.
 *
 * Valid only during the observer's call, like the surface it views. Copy the
 * data out to keep it longer.
 */
class command_surface {
  public:
    /// @param surface The C command surface the framework passed to the observer.
    explicit command_surface(const phalanx_command_surface& surface) noexcept
        : surface_{&surface} {}

    /// @return The payload's bytes, exactly as they were submitted.
    [[nodiscard]] std::span<const std::byte> payload() const noexcept {
        return {static_cast<const std::byte*>(surface_->payload->data), surface_->payload->size};
    }

    /// @return The payload's format, or "" when the submitter set none.
    [[nodiscard]] std::string_view format() const noexcept { return surface_->payload->format; }

    /// @return The command's id, which no other command its instance accepts
    /// has. Never 0; see phalanx_metadata::id.
    [[nodiscard]] std::uint64_t id() const noexcept { return surface_->metadata->id; }

    /// @return The module that submitted the command, as its provider and name
    /// in lowercase, such as "phalanx:module-manager"; see
    /// phalanx_metadata::submitter for what it does not prove.
    [[nodiscard]] std::string_view submitter() const noexcept {
        return surface_->metadata->submitter;
    }

    /**
     * @brief Looks up a metadata entry the submitter set.
     *
     * Never finds the id or the submitter, which the framework stamps; see
     * id() and submitter().
     * @param name The entry's name, such as "caller", in any case.
     * @return The entry's bytes, exactly as they were submitted, or nothing when
     * the submitter set no entry of that name. An entry is its submitter's own
     * claim; see phalanx_metadata::entries.
     */
    [[nodiscard]] std::optional<std::span<const std::byte>>
    metadata_entry(std::string_view name) const noexcept {
        const auto& metadata = *surface_->metadata;
        for (const auto& entry : std::span{metadata.entries, metadata.entry_count}) {
            if (same_name(entry.name, name)) {
                return std::span{static_cast<const std::byte*>(entry.data), entry.size};
            }
        }
        return std::nullopt;
    }

  private:
    const phalanx_command_surface* surface_;
};

} // namespace phalanx
