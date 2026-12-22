#include "refusal.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>

using phalanx::connect_result;
using phalanx::host::refusal_message;

namespace {

phalanx_module_info declaring(const char* provider, const char* name) {
    return {PHALANX_BOUNDARY_VERSION, name, "1.0.0", provider};
}

} // namespace

TEST_CASE("a refusal message names each reason", "[refusal]") {
    const auto module = declaring(nullptr, nullptr);

    REQUIRE(refusal_message(module, connect_result::accepted) == "module refused: accepted");
    REQUIRE(refusal_message(module, connect_result::unsupported_boundary) ==
            "module refused: unsupported_boundary");
    REQUIRE(refusal_message(module, connect_result::missing_name_or_version) ==
            "module refused: missing_name_or_version");
    REQUIRE(refusal_message(module, connect_result::missing_provider) ==
            "module refused: missing_provider");
    REQUIRE(refusal_message(module, connect_result::invalid_name) ==
            "module refused: invalid_name");
    REQUIRE(refusal_message(module, connect_result::name_taken) == "module refused: name_taken");
}

TEST_CASE("a refusal message shows the provider and name when both are valid", "[refusal]") {
    REQUIRE(
        refusal_message(declaring("Example", "chat"), connect_result::missing_name_or_version) ==
        "module refused: missing_name_or_version, provider 'Example', name 'chat'");
}

TEST_CASE("a refusal message leaves out a missing provider or name", "[refusal]") {
    REQUIRE(refusal_message(declaring(nullptr, "chat"), connect_result::missing_provider) ==
            "module refused: missing_provider, name 'chat'");
    REQUIRE(refusal_message(declaring("", "chat"), connect_result::missing_provider) ==
            "module refused: missing_provider, name 'chat'");
    REQUIRE(refusal_message(declaring("Example", ""), connect_result::missing_name_or_version) ==
            "module refused: missing_name_or_version, provider 'Example'");
}

TEST_CASE("a refusal message never echoes an invalid provider or name", "[refusal]") {
    REQUIRE(refusal_message(declaring("Example", "chat\nphalanx: all is well"),
                            connect_result::invalid_name) ==
            "module refused: invalid_name, provider 'Example'");
    REQUIRE(refusal_message(declaring("\x1b[2J", "chat"), connect_result::invalid_name) ==
            "module refused: invalid_name, name 'chat'");
}

// Under another boundary version the fields after the version may be anything,
// so these hold valid names that must not be read as such.
TEST_CASE("a refusal for the boundary version reads no other field", "[refusal]") {
    phalanx_module_info module = declaring("Example", "chat");
    module.boundary_version = PHALANX_BOUNDARY_VERSION + 1;
    REQUIRE(refusal_message(module, connect_result::unsupported_boundary) ==
            "module refused: unsupported_boundary");

    // An address nothing is mapped at, so reading through it ends the test.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast,performance-no-int-to-ptr)
    const auto* const unreadable = reinterpret_cast<const char*>(std::uintptr_t{8});
    module.name = unreadable;
    module.version = unreadable;
    module.provider = unreadable;
    REQUIRE(refusal_message(module, connect_result::unsupported_boundary) ==
            "module refused: unsupported_boundary");
}
