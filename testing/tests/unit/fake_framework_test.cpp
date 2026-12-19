#include <phalanx/module.hpp>
#include <phalanx/testing/fake_framework.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

TEST_CASE("fake_framework accepts a well-formed module", "[fake]") {
    phalanx::testing::fake_framework framework;

    REQUIRE(framework.connect(phalanx::make_module_info("Example", "example", "1.0.0")));
    REQUIRE(framework.connected_modules() == std::vector<std::string>{"Example:example"});
}

TEST_CASE("fake_framework refuses a second module with the same provider and name", "[fake]") {
    phalanx::testing::fake_framework framework;
    REQUIRE(framework.connect(phalanx::make_module_info("Example", "example", "1.0.0")));

    REQUIRE_FALSE(framework.connect(phalanx::make_module_info("Example", "example", "2.0.0")));
    REQUIRE(framework.connected_modules().size() == 1);
}

TEST_CASE("fake_framework accepts a taken name under another provider", "[fake]") {
    phalanx::testing::fake_framework framework;
    REQUIRE(framework.connect(phalanx::make_module_info("Example", "example", "1.0.0")));

    REQUIRE(framework.connect(phalanx::make_module_info("Acme", "example", "1.0.0")));
    REQUIRE(framework.connected_modules() ==
            std::vector<std::string>{"Example:example", "Acme:example"});
}

TEST_CASE("fake_framework refuses another boundary version", "[fake]") {
    phalanx::testing::fake_framework framework;
    const auto version = GENERATE(PHALANX_BOUNDARY_VERSION - 1, PHALANX_BOUNDARY_VERSION + 1);
    const phalanx_module_info info{version, "example", "1.0.0", "Example"};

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

    REQUIRE_FALSE(framework.connect(phalanx::make_module_info("Example", name, version)));
    REQUIRE(framework.connected_modules().empty());
}

TEST_CASE("fake_framework refuses a module without a provider", "[fake]") {
    const char* const provider = GENERATE(as<const char*>{}, nullptr, "");
    phalanx::testing::fake_framework framework;

    REQUIRE_FALSE(framework.connect(phalanx::make_module_info(provider, "example", "1.0.0")));
    REQUIRE(framework.connected_modules().empty());
}

TEST_CASE("fake_framework refuses a provider or name that is not valid", "[fake]") {
    const char* const bad = GENERATE(as<const char*>{}, ":", "a:b", "a b", "a/b");
    CAPTURE(bad);
    phalanx::testing::fake_framework framework;

    REQUIRE_FALSE(framework.connect(phalanx::make_module_info(bad, "example", "1.0.0")));
    REQUIRE_FALSE(framework.connect(phalanx::make_module_info("Example", bad, "1.0.0")));
    REQUIRE(framework.connected_modules().empty());
}
