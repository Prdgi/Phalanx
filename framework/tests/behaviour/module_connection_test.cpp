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
    // version 2 declared a module with no provider; version 3 gave observers no
    // metadata; version 4 had no entries a submitter sets. None matches this
    // surface.
    const auto earlier = GENERATE(1, 2, 3, 4);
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

namespace {

// Counts how often an observer runs.
void count(const phalanx_command_surface* /*command*/, void* runs) { ++*static_cast<int*>(runs); }

} // namespace

SCENARIO("a second module with a taken provider and name is refused") {
    GIVEN("an instance with a module Example:chat connected") {
        phalanx::instance instance;
        const auto first = instance.connect(phalanx::make_module_info("Example", "chat", "1.0.0"));
        REQUIRE(first.result == phalanx::connect_result::accepted);

        WHEN("a second module with the same provider and name connects") {
            const auto second =
                instance.connect(phalanx::make_module_info("Example", "chat", "2.0.0"));

            THEN("the framework refuses it and hands it no module surface") {
                REQUIRE(second.result == phalanx::connect_result::name_taken);
                REQUIRE(second.surface == nullptr);
            }
            THEN("the first module still registers, submits and is reached") {
                int runs = 0;
                const phalanx::module_surface surface{*first.surface};
                REQUIRE(surface.observe({"/a", PHALANX_STAGE_HANDLE, &count, &runs, nullptr,
                                         nullptr, nullptr}) == phalanx::register_result::accepted);
                REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
                instance.stop();
                REQUIRE(runs == 1);
            }
        }

        WHEN("a module with the same name but another provider connects") {
            const auto other = instance.connect(phalanx::make_module_info("Acme", "chat", "1.0.0"));

            THEN("the framework accepts it") {
                REQUIRE(other.result == phalanx::connect_result::accepted);
                REQUIRE(other.surface != nullptr);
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
