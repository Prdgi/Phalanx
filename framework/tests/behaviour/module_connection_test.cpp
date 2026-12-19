#include <phalanx/framework.hpp>
#include <phalanx/instance.hpp>
#include <phalanx/module.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

SCENARIO("a module declares the boundary version it was built against") {
    GIVEN("a module built against the boundary version the framework supports") {
        const auto info = phalanx::make_module_info("Example", "example", "1.0.0");

        WHEN("it connects") {
            const auto result = phalanx::check_module(info);

            THEN("the framework accepts it") {
                REQUIRE(result == phalanx::connect_result::accepted);
            }
        }
    }

    GIVEN("a module built against a boundary version the framework does not support") {
        const phalanx_module_info info{PHALANX_BOUNDARY_VERSION + 1, "example", "1.0.0", "Example"};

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
    // version 2 declared a module with no provider. Neither matches this
    // surface.
    const auto earlier = GENERATE(1, 2);
    GIVEN("a module that declares an earlier boundary version") {
        CAPTURE(earlier);
        const phalanx_module_info info{earlier, "example", "1.0.0", "Example"};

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
        const auto info = phalanx::make_module_info("Example", "", "1.0.0");

        WHEN("it connects") {
            THEN("the framework refuses it") {
                REQUIRE(phalanx::check_module(info) ==
                        phalanx::connect_result::missing_name_or_version);
            }
        }
    }
}

SCENARIO("a module declares who provides it") {
    GIVEN("a module that declares no provider") {
        const auto info = phalanx::make_module_info("", "example", "1.0.0");

        WHEN("it connects to an instance") {
            phalanx::instance instance;
            const auto connection = instance.connect(info);

            THEN("the framework refuses it and hands it no module surface") {
                REQUIRE(connection.result == phalanx::connect_result::missing_provider);
                REQUIRE(connection.surface == nullptr);
            }
        }
    }
}

SCENARIO("a provider or module name containing ':' is refused") {
    GIVEN("a module whose provider or name contains ':'") {
        const auto info = GENERATE(phalanx::make_module_info("Acme:Labs", "example", "1.0.0"),
                                   phalanx::make_module_info("Example", "chat:say", "1.0.0"));

        WHEN("it connects to an instance") {
            phalanx::instance instance;
            const auto connection = instance.connect(info);

            THEN("the framework refuses it and hands it no module surface") {
                REQUIRE(connection.result == phalanx::connect_result::invalid_name);
                REQUIRE(connection.surface == nullptr);
            }
        }
    }
}
