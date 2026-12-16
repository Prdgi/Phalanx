#include <phalanx/instance.hpp>
#include <phalanx/module.hpp>

#include <catch2/catch_test_macros.hpp>

#include <atomic>

namespace {

// A module that counts how often its Handle observer on /a runs. It reaches
// the framework only through the module surface it is given.
struct counting_module {
    std::atomic<int> runs{0};

    static void count(const phalanx_command_surface* /*command*/, void* self) {
        ++static_cast<counting_module*>(self)->runs;
    }

    void start(phalanx::module_surface surface) {
        surface.observe({"/a", PHALANX_STAGE_HANDLE, &count, this});
    }
};

} // namespace

SCENARIO("an observer handles a command sent to its path") {
    GIVEN("an instance with a module whose Handle observer is on /a") {
        phalanx::instance instance;
        counting_module module;
        const auto connection = instance.connect(phalanx::make_module_info("counter", "1.0.0"));
        REQUIRE(connection.result == phalanx::connect_result::accepted);
        const phalanx::module_surface surface{*connection.surface};
        module.start(surface);

        WHEN("a command for /a is submitted") {
            const auto result = surface.submit("/a");
            instance.stop();

            THEN("submitting returns accepted") {
                REQUIRE(result == phalanx::submit_result::accepted);
            }
            THEN("the observer runs once") {
                REQUIRE(module.runs == 1);
            }
        }
    }
}
