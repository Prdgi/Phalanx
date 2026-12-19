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
    const auto info = phalanx::make_module_info("Example", "example", "1.0.0");

    REQUIRE(phalanx::check_module(info) == phalanx::connect_result::accepted);
}

TEST_CASE("check_module refuses an unsupported boundary version", "[connect]") {
    const phalanx_module_info info{PHALANX_BOUNDARY_VERSION + 1, "example", "1.0.0", "Example"};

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

    REQUIRE(phalanx::check_module(phalanx::make_module_info("Example", name, version)) ==
            phalanx::connect_result::missing_name_or_version);
}

TEST_CASE("check_module refuses a module without a provider", "[connect]") {
    const char* const provider = GENERATE(as<const char*>{}, nullptr, "");

    REQUIRE(phalanx::check_module(phalanx::make_module_info(provider, "example", "1.0.0")) ==
            phalanx::connect_result::missing_provider);
}

TEST_CASE("check_module refuses a provider or name that is not valid", "[connect]") {
    const char* const bad = GENERATE(as<const char*>{}, ":", "a:b", "a b", "a/b", "caf\xc3\xa9");
    CAPTURE(bad);

    REQUIRE(phalanx::check_module(phalanx::make_module_info(bad, "example", "1.0.0")) ==
            phalanx::connect_result::invalid_name);
    REQUIRE(phalanx::check_module(phalanx::make_module_info("Example", bad, "1.0.0")) ==
            phalanx::connect_result::invalid_name);
}

TEST_CASE("check_module accepts every unreserved character in a provider or name", "[connect]") {
    const auto info = phalanx::make_module_info("Phalanx-0.9_a~z", "module-manager.v2", "1.0.0");

    REQUIRE(phalanx::check_module(info) == phalanx::connect_result::accepted);
}
