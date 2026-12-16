#include <phalanx/module.hpp>
#include <phalanx/testing/fake_framework.hpp>

#include <catch2/catch_test_macros.hpp>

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
    const phalanx_module_info info{PHALANX_BOUNDARY_VERSION + 1, "example", "1.0.0"};

    REQUIRE_FALSE(framework.connect(info));
}
