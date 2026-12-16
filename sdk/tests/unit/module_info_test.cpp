#include <phalanx/module.hpp>

#include <catch2/catch_test_macros.hpp>

#include <string_view>

extern "C" int phalanx_sdk_compiles_as_c(void);

TEST_CASE("make_module_info stamps the SDK's boundary version", "[module]") {
    constexpr auto info = phalanx::make_module_info("example", "1.0.0");

    STATIC_REQUIRE(info.boundary_version == PHALANX_BOUNDARY_VERSION);
    REQUIRE(std::string_view{info.name} == "example");
    REQUIRE(std::string_view{info.version} == "1.0.0");
}

TEST_CASE("the boundary header compiles as C", "[boundary]") {
    REQUIRE(phalanx_sdk_compiles_as_c() == PHALANX_BOUNDARY_VERSION);
}
