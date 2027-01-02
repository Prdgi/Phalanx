#include "../helpers/failing_allocation.hpp"
#include "../helpers/worker_allocation.hpp"

#include <phalanx/instance.hpp>
#include <phalanx/module.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <iterator>
#include <new>
#include <string>
#include <vector>

namespace {

struct counter {
    std::atomic<int> runs{0};

    static void count(const phalanx_command_surface* /*command*/, void* self) {
        ++static_cast<counter*>(self)->runs;
    }

    phalanx_observer_decl on(const char* path) {
        return {path, PHALANX_STAGE_HANDLE, &count, this, nullptr, nullptr, nullptr};
    }
};

// A valid path longer than any standard library's short-string buffer, so
// copying it always allocates.
constexpr const char* long_path = "/a/path/long/enough/that/copying/it/always/allocates/memory";

// Connects a module and keeps its C module surface: the allocation tests call
// it directly, so nothing but the framework allocates during the call.
const phalanx_module_surface& connect_c(phalanx::instance& instance) {
    const auto connection =
        instance.connect(phalanx::make_module_info("Example", "c-module", "1.0.0"));
    REQUIRE(connection.surface != nullptr);
    return *connection.surface;
}

} // namespace

TEST_CASE("a submission that fails to allocate is refused, and no exception escapes",
          "[allocation]") {
    phalanx::instance instance;
    counter observed;
    const auto& c_surface = connect_c(instance);
    const auto declared = observed.on("/");
    REQUIRE(c_surface.register_observer(c_surface.module, &declared) == PHALANX_REGISTER_ACCEPTED);
    const std::string bytes(64, 'x');
    // Each name and value is long enough that copying it allocates.
    const std::array entries{
        phalanx_metadata_entry{"caller-name-too-long-for-a-short-string-buffer", bytes.data(),
                               bytes.size()},
        phalanx_metadata_entry{"trace-name-too-long-for-a-short-string-buffer", bytes.data(),
                               bytes.size()}};
    const phalanx_command_decl command{long_path, entries.data(), entries.size()};
    const phalanx_payload payload{bytes.data(), bytes.size(), long_path};

    const auto sweep = phalanx_tests::sweep_allocation_failures([&] {
        return c_surface.submit(c_surface.module, &command, &payload) == PHALANX_SUBMIT_ACCEPTED;
    });
    instance.stop();

    // Every allocation the submission makes failed once, in turn, more than
    // the first among them, and each failure was refused without queuing
    // anything; then it was accepted. The path, payload, format and the two
    // entries' names and values are seven allocations at least.
    REQUIRE(sweep.refused >= 7);
    REQUIRE(sweep.accepted_despite_failure == 0);
    REQUIRE(sweep.accepted_in_the_end);
    REQUIRE(observed.runs == 1);
}

namespace {

// Records the order its observers run in. Names longer than any short-string
// buffer make registering them allocate.
struct recorder {
    std::vector<std::string> order;

    struct observed {
        recorder* owner;
        const char* label;
    };

    static void record(const phalanx_command_surface* /*command*/, void* entry) {
        const auto& ran = *static_cast<observed*>(entry);
        ran.owner->order.emplace_back(ran.label);
    }
};

constexpr const char* first_name = "the-observer-named-first-with-a-long-name";
constexpr const char* second_name = "the-observer-named-second-with-a-long-name";

} // namespace

TEST_CASE("a registration that fails to allocate is refused and never runs", "[allocation]") {
    phalanx::instance instance;
    counter observed;
    const auto& c_surface = connect_c(instance);
    auto declared = observed.on(long_path);
    declared.observer_name = first_name;
    declared.run_before = second_name;
    declared.run_after = second_name;

    const auto sweep = phalanx_tests::sweep_allocation_failures([&] {
        return c_surface.register_observer(c_surface.module, &declared) ==
               PHALANX_REGISTER_ACCEPTED;
    });
    const phalanx_command_decl command{long_path, nullptr, 0};
    REQUIRE(c_surface.submit(c_surface.module, &command, nullptr) == PHALANX_SUBMIT_ACCEPTED);
    instance.stop();

    // Every allocation the registration makes failed once, in turn, more than
    // the first among them, and each failure was refused without registering
    // anything; then it was accepted.
    REQUIRE(sweep.refused > 1);
    REQUIRE(sweep.accepted_despite_failure == 0);
    REQUIRE(sweep.accepted_in_the_end);
    REQUIRE(observed.runs == 1);
}

TEST_CASE("a registration naming another module's observer that fails to allocate is refused",
          "[allocation]") {
    phalanx::instance instance;
    counter observed;
    const auto& c_surface = connect_c(instance);
    auto declared = observed.on(long_path);
    declared.run_before = "Acme:a-module-name-long-enough-to-allocate:log";
    declared.run_after = "Acme:chat:log";

    const auto sweep = phalanx_tests::sweep_allocation_failures([&] {
        return c_surface.register_observer(c_surface.module, &declared) ==
               PHALANX_REGISTER_ACCEPTED;
    });
    const phalanx_command_decl command{long_path, nullptr, 0};
    REQUIRE(c_surface.submit(c_surface.module, &command, nullptr) == PHALANX_SUBMIT_ACCEPTED);
    instance.stop();

    REQUIRE(sweep.refused > 1);
    REQUIRE(sweep.accepted_despite_failure == 0);
    REQUIRE(sweep.accepted_in_the_end);
    REQUIRE(observed.runs == 1);
}

TEST_CASE("observers registered after a failed registration keep their declared order",
          "[allocation]") {
    phalanx::instance instance;
    recorder recorded;
    recorder::observed first{&recorded, "first"};
    recorder::observed second{&recorded, "second"};
    const auto& c_surface = connect_c(instance);
    const phalanx_observer_decl declared_first{
        "/a", PHALANX_STAGE_HANDLE, &recorder::record, &first, first_name, nullptr, nullptr};
    const phalanx_observer_decl declared_second{
        "/a", PHALANX_STAGE_HANDLE, &recorder::record, &second, second_name, first_name, nullptr};
    REQUIRE(c_surface.register_observer(c_surface.module, &declared_first) ==
            PHALANX_REGISTER_ACCEPTED);

    const auto sweep = phalanx_tests::sweep_allocation_failures([&] {
        return c_surface.register_observer(c_surface.module, &declared_second) ==
               PHALANX_REGISTER_ACCEPTED;
    });
    const phalanx_command_decl command{"/a", nullptr, 0};
    REQUIRE(c_surface.submit(c_surface.module, &command, nullptr) == PHALANX_SUBMIT_ACCEPTED);
    instance.stop();

    REQUIRE(sweep.refused > 0);
    REQUIRE(sweep.accepted_in_the_end);
    REQUIRE(recorded.order == std::vector<std::string>{"second", "first"});
}

TEST_CASE("a connect that fails to allocate leaves its provider and name free", "[allocation]") {
    phalanx::instance instance;
    const auto info =
        phalanx::make_module_info("Example", "a-module-name-long-enough-to-allocate", "1.0.0");

    const auto sweep = phalanx_tests::sweep_allocation_failures([&] {
        try {
            return instance.connect(info).result == phalanx::connect_result::accepted;
        } catch (const std::bad_alloc&) {
            return false;
        }
    });

    // Every allocation connecting makes failed once, in turn, and none left the
    // provider and name taken: the attempt with no failure was still accepted.
    REQUIRE(sweep.refused > 1);
    REQUIRE(sweep.accepted_despite_failure == 0);
    REQUIRE(sweep.accepted_in_the_end);
    REQUIRE(instance.connect(info).result == phalanx::connect_result::name_taken);
}

TEST_CASE("a fresh instance works after an earlier one refused a failed allocation",
          "[allocation]") {
    counter observed;
    {
        phalanx::instance earlier;
        const auto& c_surface = connect_c(earlier);
        const auto declared = observed.on(long_path);
        const auto sweep = phalanx_tests::sweep_allocation_failures([&] {
            return c_surface.register_observer(c_surface.module, &declared) ==
                   PHALANX_REGISTER_ACCEPTED;
        });
        REQUIRE(sweep.refused > 0);
        earlier.stop();
    }
    phalanx::instance later;
    const auto& c_surface = connect_c(later);
    const auto declared = observed.on(long_path);
    REQUIRE(c_surface.register_observer(c_surface.module, &declared) == PHALANX_REGISTER_ACCEPTED);
    const phalanx_command_decl command{long_path, nullptr, 0};

    REQUIRE(c_surface.submit(c_surface.module, &command, nullptr) == PHALANX_SUBMIT_ACCEPTED);
    later.stop();

    REQUIRE(observed.runs == 1);
}

// Each run has an instance of its own, so this also starts, stops and restarts
// one after every failure.
TEST_CASE("a command whose processing fails to allocate is cut short between stages",
          "[allocation]") {
    // What has run when each stage in turn cannot start.
    constexpr std::array cut_short{"", "g", "gp", "gpabxyz"};
    std::array<int, cut_short.size()> times{};

    for (std::size_t succeeding = 0;; ++succeeding) {
        const auto run = phalanx_tests::run_on_worker({.succeeding = succeeding, .failing = 1});
        CAPTURE(succeeding, run.order);
        REQUIRE(run.later_runs == 1);
        if (!run.failed) {
            REQUIRE(run.order == phalanx_tests::full_run);
            break;
        }
        // A command may also run in full: sorting its observers asks for spare
        // memory, and does without when there is none.
        const auto cut = static_cast<std::size_t>(
            std::ranges::distance(cut_short.begin(), std::ranges::find(cut_short, run.order)));
        if (cut == cut_short.size()) {
            REQUIRE(run.order == phalanx_tests::full_run);
        } else {
            ++times.at(cut);
        }
    }

    REQUIRE(std::ranges::all_of(times, [](int count) { return count > 0; }));
    // Ordering the Handle observers takes several allocations, each of which
    // failed once.
    REQUIRE(times[2] > 1);
}

TEST_CASE("each command there is no memory for is skipped, and the next one runs in full",
          "[allocation]") {
    // Many may still be waiting when the instance stops: it gets past them too.
    const auto run = phalanx_tests::run_on_worker({.succeeding = 0, .failing = 50, .targets = 51});

    REQUIRE(run.failed);
    REQUIRE(run.order == phalanx_tests::full_run);
    REQUIRE(run.later_runs == 1);
}
