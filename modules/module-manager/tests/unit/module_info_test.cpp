#include <phalanx/modules/module_manager.h>

#include <catch2/catch_test_macros.hpp>

#include <string_view>

TEST_CASE("module-manager declares its provider, name and boundary version", "[module-manager]") {
    const auto* info = phalanx_module_info_module_manager();

    REQUIRE(info != nullptr);
    REQUIRE(std::string_view{info->provider} == "Phalanx");
    REQUIRE(std::string_view{info->name} == "module-manager");
    REQUIRE(info->boundary_version == PHALANX_BOUNDARY_VERSION);
}
