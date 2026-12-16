#include <phalanx/framework.hpp>

#include <catch2/catch_test_macros.hpp>

TEST_CASE("framework_version is not empty", "[version]") {
    REQUIRE_FALSE(phalanx::framework_version().empty());
}

TEST_CASE("only the SDK's boundary version is supported", "[boundary]") {
    REQUIRE(phalanx::supports_boundary_version(PHALANX_BOUNDARY_VERSION));
    REQUIRE_FALSE(phalanx::supports_boundary_version(PHALANX_BOUNDARY_VERSION + 1));
    REQUIRE_FALSE(phalanx::supports_boundary_version(0));
}
