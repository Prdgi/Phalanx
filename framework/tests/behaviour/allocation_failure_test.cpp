#include "../helpers/failing_allocation.hpp"

#include <phalanx/instance.hpp>
#include <phalanx/module.hpp>

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <limits>
#include <optional>
#include <semaphore>
#include <string>
#include <vector>

namespace {

// A module that counts how often its Handle observer runs.
struct counting_module {
    std::atomic<int> runs{0};

    static void count(const phalanx_command_surface* /*command*/, void* self) {
        ++static_cast<counting_module*>(self)->runs;
    }

    phalanx_observer_decl observer(const char* path) {
        return {path, PHALANX_STAGE_HANDLE, &count, this, nullptr, nullptr, nullptr};
    }
};

// A valid path longer than any standard library's short-string buffer, so
// copying it always allocates.
constexpr const char* long_path = "/a/path/long/enough/that/copying/it/always/allocates/memory";

// Connects a module and keeps its C module surface, so that while allocations
// fail, nothing but the framework allocates.
const phalanx_module_surface& connect_c(phalanx::instance& instance) {
    const auto connection =
        instance.connect(phalanx::make_module_info("Example", "c-module", "1.0.0"));
    REQUIRE(connection.result == phalanx::connect_result::accepted);
    return *connection.surface;
}

// A module that runs its worker out of memory: its observer on /arm fails the
// allocations that prepare the command after it, and its observers on /work
// record the order commands reach them.
struct starving_module {
    std::size_t failures = 0;
    std::optional<phalanx_tests::failing_allocations> starved;
    std::vector<std::string> ran;
    std::counting_semaphore<> armed{0};
    std::counting_semaphore<> recorded{0};

    static void arm(const phalanx_command_surface* /*command*/, void* self) {
        auto& module = *static_cast<starving_module*>(self);
        module.starved.emplace(0, module.failures);
        module.armed.release();
    }

    static void record(const phalanx_command_surface* command, void* self) {
        auto& module = *static_cast<starving_module*>(self);
        module.starved.reset();
        module.ran.emplace_back(static_cast<const char*>(command->payload->data),
                                command->payload->size);
        module.recorded.release();
    }

    void register_with(const phalanx_module_surface& surface) {
        const phalanx_observer_decl arming{
            "/arm", PHALANX_STAGE_CONCLUDE, &arm, this, nullptr, nullptr, nullptr};
        const phalanx_observer_decl recording{
            "/work", PHALANX_STAGE_HANDLE, &record, this, nullptr, nullptr, nullptr};
        REQUIRE(surface.register_observer(surface.module, &arming) == PHALANX_REGISTER_ACCEPTED);
        REQUIRE(surface.register_observer(surface.module, &recording) == PHALANX_REGISTER_ACCEPTED);
    }
};

void submit(const phalanx_module_surface& surface, const char* path, const std::string& text) {
    const phalanx_command_decl command{path};
    const phalanx_payload payload{text.data(), text.size(), nullptr};
    REQUIRE(surface.submit(surface.module, &command, &payload) == PHALANX_SUBMIT_ACCEPTED);
}

} // namespace

SCENARIO("a command the framework cannot prepare for lack of memory runs once it can") {
    GIVEN("a worker whose next allocation will fail") {
        starving_module module;
        module.failures = 1;
        phalanx::instance instance;
        const auto& c_surface = connect_c(instance);
        module.register_with(c_surface);

        WHEN("two commands reach it") {
            submit(c_surface, "/arm", "");
            submit(c_surface, "/work", "first");
            submit(c_surface, "/work", "second");
            // Stopping first would give up on a command instead of retrying it.
            REQUIRE(module.recorded.try_acquire_for(std::chrono::seconds{10}));
            REQUIRE(module.recorded.try_acquire_for(std::chrono::seconds{10}));
            instance.stop();

            THEN("both run, in the order submitted") {
                REQUIRE(module.ran == std::vector<std::string>{"first", "second"});
            }
        }
    }
}

SCENARIO("a host can stop an instance that has run out of memory for good") {
    GIVEN("a worker whose allocations will all fail") {
        starving_module module;
        module.failures = std::numeric_limits<std::size_t>::max();
        phalanx::instance instance;
        const auto& c_surface = connect_c(instance);
        module.register_with(c_surface);
        submit(c_surface, "/arm", "");
        REQUIRE(module.armed.try_acquire_for(std::chrono::seconds{10}));

        WHEN("a command reaches it and the host stops the instance") {
            submit(c_surface, "/work", "first");
            instance.stop();

            THEN("the stop returns, and the command's observers never ran") {
                REQUIRE(module.ran.empty());
            }
        }
    }
}

SCENARIO("a command the framework cannot allocate is refused, and the module carries on") {
    GIVEN("an instance with a C module whose Handle observer is on /") {
        phalanx::instance instance;
        counting_module module;
        const auto& c_surface = connect_c(instance);
        const auto declared = module.observer("/");
        REQUIRE(c_surface.register_observer(c_surface.module, &declared) ==
                PHALANX_REGISTER_ACCEPTED);

        WHEN("the module submits a command while each allocation it needs fails in turn") {
            const phalanx_command_decl command{long_path};
            const auto sweep = phalanx_tests::sweep_allocation_failures([&] {
                return c_surface.submit(c_surface.module, &command, nullptr) ==
                       PHALANX_SUBMIT_ACCEPTED;
            });
            instance.stop();

            THEN("every attempt that runs out of memory is refused") {
                REQUIRE(sweep.refused > 0);
                REQUIRE(sweep.accepted_despite_failure == 0);
            }
            THEN("the attempt with memory to spare is accepted, and only it runs") {
                REQUIRE(sweep.accepted_in_the_end);
                REQUIRE(module.runs == 1);
            }
        }
    }
}

SCENARIO("an observer the framework cannot allocate is refused and never runs") {
    GIVEN("an instance with a C module") {
        phalanx::instance instance;
        counting_module module;
        const auto& c_surface = connect_c(instance);

        WHEN("the module registers an observer while each allocation it needs fails in turn") {
            const auto declared = module.observer(long_path);
            const auto sweep = phalanx_tests::sweep_allocation_failures([&] {
                return c_surface.register_observer(c_surface.module, &declared) ==
                       PHALANX_REGISTER_ACCEPTED;
            });

            THEN("every attempt that runs out of memory is refused") {
                REQUIRE(sweep.refused > 0);
                REQUIRE(sweep.accepted_despite_failure == 0);
            }

            AND_WHEN("a command for its path is submitted") {
                const phalanx_command_decl command{long_path};
                REQUIRE(c_surface.submit(c_surface.module, &command, nullptr) ==
                        PHALANX_SUBMIT_ACCEPTED);
                instance.stop();

                THEN("only the attempt with memory to spare registered, so it runs once") {
                    REQUIRE(sweep.accepted_in_the_end);
                    REQUIRE(module.runs == 1);
                }
            }
        }
    }
}
