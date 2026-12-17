#include <phalanx/instance.hpp>
#include <phalanx/module.hpp>

#include <catch2/catch_test_macros.hpp>

#include <atomic>

namespace {

// A module that counts how often its Handle observer on one path runs. It
// reaches the framework only through the module surface it is given.
struct counting_module {
    std::atomic<int> runs{0};

    static void count(const phalanx_command_surface* /*command*/, void* self) {
        ++static_cast<counting_module*>(self)->runs;
    }

    void start(phalanx::module_surface surface, const char* path) {
        surface.observe({path, PHALANX_STAGE_HANDLE, &count, this});
    }
};

phalanx::module_surface connect(phalanx::instance& instance) {
    const auto connection = instance.connect(phalanx::make_module_info("counter", "1.0.0"));
    REQUIRE(connection.result == phalanx::connect_result::accepted);
    return phalanx::module_surface{*connection.surface};
}

} // namespace

SCENARIO("an observer handles a command sent to its path") {
    GIVEN("an instance with a module whose Handle observer is on /a") {
        phalanx::instance instance;
        counting_module module;
        const auto surface = connect(instance);
        module.start(surface, "/a");

        WHEN("a command for /a is submitted") {
            const auto result = surface.submit("/a");
            instance.stop();

            THEN("submitting returns accepted") {
                REQUIRE(result == phalanx::submit_result::accepted);
            }
            THEN("the observer runs once") { REQUIRE(module.runs == 1); }
        }
    }
}

SCENARIO("an observer handles a command sent below its path") {
    GIVEN("an instance with a module whose Handle observer is on /chat") {
        phalanx::instance instance;
        counting_module module;
        const auto surface = connect(instance);
        module.start(surface, "/chat");

        WHEN("a command for /chat/say is submitted") {
            REQUIRE(surface.submit("/chat/say") == phalanx::submit_result::accepted);
            instance.stop();

            THEN("the observer runs once") { REQUIRE(module.runs == 1); }
        }
    }
}

SCENARIO("an observer does not handle a command sent above its path") {
    GIVEN("an instance with a module whose Handle observer is on /chat/say") {
        phalanx::instance instance;
        counting_module module;
        const auto surface = connect(instance);
        module.start(surface, "/chat/say");

        WHEN("a command for /chat is submitted") {
            REQUIRE(surface.submit("/chat") == phalanx::submit_result::accepted);
            instance.stop();

            THEN("the observer does not run") { REQUIRE(module.runs == 0); }
        }
    }
}

SCENARIO("a command with no matching observer is not an error") {
    GIVEN("an instance with a module whose Handle observer is on /a") {
        phalanx::instance instance;
        counting_module module;
        const auto surface = connect(instance);
        module.start(surface, "/a");

        WHEN("a command for /b is submitted, then a command for /a") {
            const auto unmatched = surface.submit("/b");
            REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
            instance.stop();

            THEN("the command for /b is accepted") {
                REQUIRE(unmatched == phalanx::submit_result::accepted);
            }
            // The command for /b ran nothing, and the instance carried on to
            // the command for /a.
            THEN("the observer runs only for the command for /a") { REQUIRE(module.runs == 1); }
        }
    }
}
