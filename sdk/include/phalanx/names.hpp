/**
 * @file names.hpp
 * @brief The rule every provider, module, observer and metadata entry name
 * follows.
 *
 * The framework and phalanx::testing::fake_framework both check names with
 * these functions, so a module the fake accepts is never refused by a real
 * instance for its names, or the other way round.
 */
#pragma once

#include <algorithm>
#include <string_view>

namespace phalanx {

/**
 * @brief The bytes a name or a path level may hold: the unreserved characters
 * of a URI. Shared by names and paths, so the two rules never drift apart.
 *
 * @param byte A byte of a name or of a path level.
 * @return Whether it is one of the unreserved characters A-Z, a-z, 0-9, '-',
 * '.', '_' and '~'.
 */
constexpr bool unreserved(char byte) noexcept {
    return (byte >= 'a' && byte <= 'z') || (byte >= 'A' && byte <= 'Z') ||
           (byte >= '0' && byte <= '9') || byte == '-' || byte == '.' || byte == '_' || byte == '~';
}

/**
 * @brief Whether a provider, module, observer or metadata entry name is valid:
 * one or more unreserved characters (see phalanx::unreserved), so never ':' or '/'.
 *
 * @param name The name to check; null is not valid.
 * @return Whether the framework accepts @p name.
 */
constexpr bool valid_name(const char* name) noexcept {
    if (name == nullptr || *name == '\0') {
        return false;
    }
    for (; *name != '\0'; ++name) {
        if (!unreserved(*name)) {
            return false;
        }
    }
    return true;
}

/// What the SDK and the framework share, and modules do not use.
namespace detail {

/// @param letter A byte of a valid name.
/// @return The byte in lowercase. Only A to Z change, since valid names hold no
/// other letters.
constexpr char lowercase(char letter) noexcept {
    return letter >= 'A' && letter <= 'Z' ? static_cast<char>(letter - 'A' + 'a') : letter;
}

} // namespace detail

/**
 * @brief Whether two metadata entry names are the same name, which they are
 * when they differ only in the case of A to Z. Provider, module and observer
 * names are compared byte for byte until
 * https://github.com/Prdgi/Phalanx/issues/98.
 *
 * @param first A name.
 * @param second Another name.
 * @return Whether one command could not carry both.
 */
constexpr bool same_name(std::string_view first, std::string_view second) noexcept {
    return std::ranges::equal(first, second, {}, detail::lowercase, detail::lowercase);
}

} // namespace phalanx
