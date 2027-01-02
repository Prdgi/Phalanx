#include "worker_allocation.hpp"

#include "failing_allocation.hpp"

#include <phalanx/instance.hpp>
#include <phalanx/module.hpp>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <optional>

namespace phalanx_tests {

namespace {

// The observers' shared state. Only the worker touches it while the instance
// runs, and nothing here allocates, so that while allocations fail, nothing
// but the framework makes them.
struct probe {
    worker_failures failures;
    std::optional<failing_allocations> failing = std::nullopt;
    std::array<char, 64> order{};
    std::size_t ran = 0;
    int later_runs = 0;
    bool failed = false;

    // Runs last for its command, so the next allocation the worker makes is
    // for the first target command.
    static void start_failing(const phalanx_command_surface* /*command*/, void* self) {
        auto& state = *static_cast<probe*>(self);
        state.failing.emplace(state.failures.succeeding, state.failures.failing);
    }

    // Called by observers, so the failures end on the thread they began on, as
    // failing_allocations asks.
    void stop_failing() {
        failed = failed || (failing && failing->failed());
        failing.reset();
    }

    static void run_later(const phalanx_command_surface* /*command*/, void* self) {
        auto& state = *static_cast<probe*>(self);
        state.stop_failing();
        ++state.later_runs;
    }
};

struct target_observer {
    probe* state;
    char label;

    static void run(const phalanx_command_surface* /*command*/, void* self) {
        const auto& observer = *static_cast<target_observer*>(self);
        auto& shared = *observer.state;
        shared.order.at(shared.ran++) = observer.label;
        // A target that ran in full needs no more memory: a failure still to
        // come would hit the command after it.
        if (observer.label == 'c') {
            shared.stop_failing();
        }
    }
};

void observe(const phalanx_module_surface& surface, const phalanx_observer_decl& declared) {
    REQUIRE(surface.register_observer(surface.module, &declared) == PHALANX_REGISTER_ACCEPTED);
}

// One observer per letter of full_run, in the order they register.
std::array<target_observer, 8> target_observers(probe& state) {
    return {{{&state, 'g'},
             {&state, 'p'},
             {&state, 'b'},
             {&state, 'a'},
             {&state, 'x'},
             {&state, 'y'},
             {&state, 'z'},
             {&state, 'c'}}};
}

void observe_target(const phalanx_module_surface& surface,
                    std::array<target_observer, 8>& targets) {
    const auto on_target = [&](std::size_t index, phalanx_stage stage, const char* name = nullptr,
                               const char* before = nullptr, const char* after = nullptr) {
        observe(surface,
                {"/target", stage, &target_observer::run, &targets.at(index), name, before, after});
    };
    on_target(0, PHALANX_STAGE_GATE);
    on_target(1, PHALANX_STAGE_PREPARE);
    on_target(2, PHALANX_STAGE_HANDLE, "b", nullptr, "a");
    on_target(3, PHALANX_STAGE_HANDLE, "a");
    on_target(4, PHALANX_STAGE_HANDLE, "x", "y");
    on_target(5, PHALANX_STAGE_HANDLE, "y", "x");
    on_target(6, PHALANX_STAGE_HANDLE, "z", nullptr, "y");
    on_target(7, PHALANX_STAGE_CONCLUDE);
}

void submit(const phalanx_module_surface& surface, const char* path) {
    const phalanx_command_decl command{path, nullptr, 0};
    REQUIRE(surface.submit(surface.module, &command, nullptr) == PHALANX_SUBMIT_ACCEPTED);
}

} // namespace

worker_run run_on_worker(const worker_failures& failures) {
    // Declared before the instance, so that they outlive its worker.
    probe state{.failures = failures};
    auto targets = target_observers(state);
    phalanx::instance instance;
    const auto connection =
        instance.connect(phalanx::make_module_info("Example", "c-module", "1.0.0"));
    REQUIRE(connection.surface != nullptr);
    const auto& surface = *connection.surface;
    observe(surface, {"/start", PHALANX_STAGE_CONCLUDE, &probe::start_failing, &state, nullptr,
                      nullptr, nullptr});
    observe_target(surface, targets);
    observe(surface,
            {"/later", PHALANX_STAGE_HANDLE, &probe::run_later, &state, nullptr, nullptr, nullptr});

    submit(surface, "/start");
    for (std::size_t target = 0; target < failures.targets; ++target) {
        submit(surface, "/target");
    }
    submit(surface, "/later");
    instance.stop();

    REQUIRE_FALSE(state.failing.has_value());
    return {std::string{state.order.data(), state.ran}, state.later_runs, state.failed};
}

} // namespace phalanx_tests
