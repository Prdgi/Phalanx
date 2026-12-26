#include "refusal.hpp"

#include <phalanx/names.hpp>

#include <string_view>

namespace phalanx::host {

namespace {

// Without a default, so that the compiler warns about an outcome added to
// connect_result but not here.
std::string_view name_of(connect_result result) noexcept {
    switch (result) {
    case connect_result::accepted:
        return "accepted";
    case connect_result::unsupported_boundary:
        return "unsupported_boundary";
    case connect_result::missing_name_or_version:
        return "missing_name_or_version";
    case connect_result::missing_provider:
        return "missing_provider";
    case connect_result::invalid_name:
        return "invalid_name";
    case connect_result::name_taken:
        return "name_taken";
    }
    return "unknown";
}

void append_if_valid(std::string& message, std::string_view field, const char* value) {
    if (valid_name(value)) {
        message.append(", ").append(field).append(" '").append(value).append("'");
    }
}

} // namespace

std::string refusal_message(const phalanx_module_info& module, connect_result reason) {
    std::string message{"module refused: "};
    message.append(name_of(reason));
    // Another boundary version may lay out every other field differently.
    if (reason != connect_result::unsupported_boundary) {
        append_if_valid(message, "provider", module.provider);
        append_if_valid(message, "name", module.name);
    }
    return message;
}

} // namespace phalanx::host
