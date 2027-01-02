#include "../helpers/failing_allocation.hpp"
#include "../helpers/worker_allocation.hpp"

#include <phalanx/instance.hpp>
#include <phalanx/module.hpp>

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <string>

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

} // namespace

SCENARIO("a command the framework cannot allocate is refused, and the module carries on") {
    GIVEN("an instance with a C module whose Handle observer is on /") {
        phalanx::instance instance;
        counting_module module;
        const auto& c_surface = connect_c(instance);
        const auto declared = module.observer("/");
        REQUIRE(c_surface.register_observer(c_surface.module, &declared) ==
                PHALANX_REGISTER_ACCEPTED);

        WHEN("the module submits a command while each allocation it needs fails in turn") {
            const phalanx_command_decl command{long_path, nullptr, 0};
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
                const phalanx_command_decl command{long_path, nullptr, 0};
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

SCENARIO("a command the worker has no memory to process is skipped, and later commands run") {
    GIVEN("an instance whose module has observers in every stage on one path") {
        WHEN("the worker's first allocation for a command to that path fails") {
            const auto run = phalanx_tests::run_on_worker({.succeeding = 0, .failing = 1});

            THEN("none of that command's observers run") {
                REQUIRE(run.failed);
                REQUIRE(run.order.empty());
            }
            THEN("the command submitted after it runs") { REQUIRE(run.later_runs == 1); }
        }
    }
}
