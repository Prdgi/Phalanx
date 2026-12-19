#include <phalanx/framework.hpp>
#include <phalanx/module.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

TEST_CASE("framework_version is not empty", "[version]") {
    REQUIRE_FALSE(phalanx::framework_version().empty());
}

TEST_CASE("only the SDK's boundary version is supported", "[boundary]") {
    REQUIRE(phalanx::supports_boundary_version(PHALANX_BOUNDARY_VERSION));
    REQUIRE_FALSE(phalanx::supports_boundary_version(PHALANX_BOUNDARY_VERSION + 1));
    REQUIRE_FALSE(phalanx::supports_boundary_version(PHALANX_BOUNDARY_VERSION - 1));
    REQUIRE_FALSE(phalanx::supports_boundary_version(0));
}

TEST_CASE("check_module accepts a module with a name and a version", "[connect]") {
    const auto info = phalanx::make_module_info("example", "1.0.0");

    REQUIRE(phalanx::check_module(info) == phalanx::connect_result::accepted);
}

TEST_CASE("check_module refuses an unsupported boundary version", "[connect]") {
    const phalanx_module_info info{PHALANX_BOUNDARY_VERSION + 1, "example", "1.0.0"};

    REQUIRE(phalanx::check_module(info) == phalanx::connect_result::unsupported_boundary);
}

TEST_CASE("check_module refuses a module without a name or a version", "[connect]") {
    struct declaration {
        const char* name;
        const char* version;
    };
    const auto [name, version] = GENERATE(values<declaration>({
        {nullptr, "1.0.0"},
        {"", "1.0.0"},
        {"example", nullptr},
        {"example", ""},
    }));

    REQUIRE(phalanx::check_module(phalanx::make_module_info(name, version)) ==
            phalanx::connect_result::missing_name_or_version);
}
