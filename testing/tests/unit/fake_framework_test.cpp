#include <phalanx/module.hpp>
#include <phalanx/testing/fake_framework.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

TEST_CASE("fake_framework accepts a well-formed module", "[fake]") {
    phalanx::testing::fake_framework framework;

    REQUIRE(framework.connect(phalanx::make_module_info("example", "1.0.0")));
    REQUIRE(framework.connected_modules() == std::vector<std::string>{"example"});
}

TEST_CASE("fake_framework refuses a second module with the same name", "[fake]") {
    phalanx::testing::fake_framework framework;
    REQUIRE(framework.connect(phalanx::make_module_info("example", "1.0.0")));

    REQUIRE_FALSE(framework.connect(phalanx::make_module_info("example", "2.0.0")));
    REQUIRE(framework.connected_modules().size() == 1);
}

TEST_CASE("fake_framework refuses another boundary version", "[fake]") {
    phalanx::testing::fake_framework framework;
    const auto version = GENERATE(PHALANX_BOUNDARY_VERSION - 1, PHALANX_BOUNDARY_VERSION + 1);
    const phalanx_module_info info{version, "example", "1.0.0"};

    REQUIRE_FALSE(framework.connect(info));
}

TEST_CASE("fake_framework refuses a module without a name or a version", "[fake]") {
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
    phalanx::testing::fake_framework framework;

    REQUIRE_FALSE(framework.connect(phalanx::make_module_info(name, version)));
    REQUIRE(framework.connected_modules().empty());
}
