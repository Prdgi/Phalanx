#include <phalanx/modules/module_manager.h>
#include <phalanx/testing/fake_framework.hpp>

#include <catch2/catch_test_macros.hpp>

SCENARIO("module-manager connects to an instance") {
    GIVEN("an instance with no modules") {
        phalanx::testing::fake_framework instance;

        WHEN("module-manager connects") {
            const bool accepted = instance.connect(*phalanx_module_info_module_manager());

            THEN("it is accepted under its own provider and name") {
                REQUIRE(accepted);
                REQUIRE(instance.connected_modules() ==
                        std::vector<std::string>{"Phalanx:module-manager"});
            }
        }
    }
}
