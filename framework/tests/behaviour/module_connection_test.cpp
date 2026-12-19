#include <phalanx/framework.hpp>
#include <phalanx/instance.hpp>
#include <phalanx/module.hpp>

#include <catch2/catch_test_macros.hpp>

SCENARIO("a module declares the boundary version it was built against") {
    GIVEN("a module built against the boundary version the framework supports") {
        const auto info = phalanx::make_module_info("example", "1.0.0");

        WHEN("it connects") {
            const auto result = phalanx::check_module(info);

            THEN("the framework accepts it") {
                REQUIRE(result == phalanx::connect_result::accepted);
            }
        }
    }

    GIVEN("a module built against a boundary version the framework does not support") {
        const phalanx_module_info info{PHALANX_BOUNDARY_VERSION + 1, "example", "1.0.0"};

        WHEN("it connects") {
            const auto result = phalanx::check_module(info);

            THEN("the framework refuses it") {
                REQUIRE(result == phalanx::connect_result::unsupported_boundary);
            }
        }
    }
}

SCENARIO("a module built before the C surface last changed is refused") {
    // Boundary version 1 spanned several layouts, such as observer
    // declarations of four and of seven fields and two submit signatures;
    // none of them matches this surface.
    GIVEN("a module that declares boundary version 1") {
        const phalanx_module_info info{1, "example", "1.0.0"};

        WHEN("it connects to an instance") {
            phalanx::instance instance;
            const auto connection = instance.connect(info);

            THEN("the framework refuses it and hands it no module surface") {
                REQUIRE(phalanx::check_module(info) ==
                        phalanx::connect_result::unsupported_boundary);
                REQUIRE(connection.result == phalanx::connect_result::unsupported_boundary);
                REQUIRE(connection.surface == nullptr);
            }
        }
    }
}

SCENARIO("a module has a name and a version") {
    GIVEN("a module that declares no name") {
        const auto info = phalanx::make_module_info("", "1.0.0");

        WHEN("it connects") {
            THEN("the framework refuses it") {
                REQUIRE(phalanx::check_module(info) ==
                        phalanx::connect_result::missing_name_or_version);
            }
        }
    }
}
