#include "../helpers/failing_allocation.hpp"

#include <phalanx/instance.hpp>
#include <phalanx/module.hpp>

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <limits>
#include <new>
#include <optional>
#include <semaphore>
#include <string>
#include <thread>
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
    const phalanx_command_decl command{long_path};
    const std::string bytes(64, 'x');
    const phalanx_payload payload{bytes.data(), bytes.size(), long_path};

    const auto sweep = phalanx_tests::sweep_allocation_failures([&] {
        return c_surface.submit(c_surface.module, &command, &payload) == PHALANX_SUBMIT_ACCEPTED;
    });
    instance.stop();

    // Every allocation the submission makes failed once, in turn, more than
    // the first among them, and each failure was refused without queuing
    // anything; then it was accepted.
    REQUIRE(sweep.refused > 1);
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
    const phalanx_command_decl command{long_path};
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
    const phalanx_command_decl command{long_path};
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
    const phalanx_command_decl command{"/a"};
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
    const phalanx_command_decl command{long_path};

    REQUIRE(c_surface.submit(c_surface.module, &command, nullptr) == PHALANX_SUBMIT_ACCEPTED);
    later.stop();

    REQUIRE(observed.runs == 1);
}

namespace {

// Runs the instance's worker out of memory. The observer on /arm starves the
// command after it, and the observers on /work and / record the order they run
// in, without allocating; the last of them ends the shortage.
struct starved_worker {
    std::size_t succeeding = 0;
    std::size_t failures = 1;
    std::optional<phalanx_tests::failing_allocations> starved;
    bool failed = false;
    std::string ran = std::string(64, '\0');
    std::size_t count = 0;
    std::counting_semaphore<> armed{0};
    std::counting_semaphore<> concluded{0};

    struct observed {
        starved_worker* owner;
        char label;
    };

    static void arm(const phalanx_command_surface* /*command*/, void* self) {
        auto& worker = *static_cast<starved_worker*>(self);
        worker.starved.emplace(worker.succeeding, worker.failures);
        worker.armed.release();
    }

    static void record(const phalanx_command_surface* /*command*/, void* entry) {
        const auto& run = *static_cast<observed*>(entry);
        run.owner->ran.at(run.owner->count++) = run.label;
    }

    static void record_and_feed(const phalanx_command_surface* command, void* entry) {
        record(command, entry);
        auto& worker = *static_cast<observed*>(entry)->owner;
        if (worker.starved) {
            worker.failed = worker.starved->failed();
            worker.starved.reset();
        }
        worker.concluded.release();
    }

    [[nodiscard]] std::string order() const { return ran.substr(0, count); }
};

// How long a test waits for the worker before it gives up.
constexpr std::chrono::seconds patience{10};

// Observers in every stage, at two depths, with declarations that order some and
// conflict among others, so that preparing a command makes every kind of
// allocation the worker can.
struct work_observers {
    starved_worker& worker;
    starved_worker::observed root{&worker, 'r'};
    starved_worker::observed gate{&worker, 'g'};
    starved_worker::observed prepare{&worker, 'p'};
    starved_worker::observed first{&worker, 'x'};
    starved_worker::observed second{&worker, 'y'};
    starved_worker::observed third{&worker, 'z'};
    starved_worker::observed conclude{&worker, 'c'};

    void register_with(const phalanx_module_surface& surface) {
        const auto add = [&surface](const phalanx_observer_decl& declared) {
            REQUIRE(surface.register_observer(surface.module, &declared) ==
                    PHALANX_REGISTER_ACCEPTED);
        };
        const auto run = &starved_worker::record;
        add({"/arm", PHALANX_STAGE_CONCLUDE, &starved_worker::arm, &worker, nullptr, nullptr,
             nullptr});
        add({"/", PHALANX_STAGE_GATE, run, &root, nullptr, nullptr, nullptr});
        add({"/work", PHALANX_STAGE_GATE, run, &gate, nullptr, nullptr, nullptr});
        add({"/work", PHALANX_STAGE_PREPARE, run, &prepare, nullptr, nullptr, nullptr});
        add({"/work", PHALANX_STAGE_HANDLE, run, &first, "x", "y", nullptr});
        add({"/work", PHALANX_STAGE_HANDLE, run, &second, "y", "x", nullptr});
        add({"/work", PHALANX_STAGE_HANDLE, run, &third, "z", "x", nullptr});
        add({"/work", PHALANX_STAGE_CONCLUDE, &starved_worker::record_and_feed, &conclude, nullptr,
             nullptr, nullptr});
    }
};

void submit_to(const phalanx_module_surface& surface, const char* path) {
    const phalanx_command_decl command{path};
    REQUIRE(surface.submit(surface.module, &command, nullptr) == PHALANX_SUBMIT_ACCEPTED);
}

} // namespace

TEST_CASE("each allocation the worker makes for a command can fail without losing it",
          "[allocation]") {
    std::size_t starved_attempts = 0;
    for (std::size_t succeeding = 0;; ++succeeding) {
        starved_worker worker;
        worker.succeeding = succeeding;
        work_observers observers{worker};
        {
            phalanx::instance instance;
            const auto& c_surface = connect_c(instance);
            observers.register_with(c_surface);
            submit_to(c_surface, "/arm");
            submit_to(c_surface, "/work");
            submit_to(c_surface, "/work");
            // Stopping first would give up on a command instead of retrying it.
            REQUIRE(worker.concluded.try_acquire_for(patience));
            REQUIRE(worker.concluded.try_acquire_for(patience));
        }
        INFO("allocations that succeeded before one failed: " << succeeding);
        // The leading r is the observer on / running for /arm.
        REQUIRE(worker.order() == "rrgpzxycrgpzxyc");
        if (!worker.failed) {
            break;
        }
        ++starved_attempts;
    }

    REQUIRE(starved_attempts > 4);
}

namespace {

// When the shortage started, and when the command it starved first ran.
struct stopwatch {
    std::optional<phalanx_tests::failing_allocations> starved;
    std::chrono::steady_clock::time_point armed;
    std::chrono::steady_clock::time_point ran;
    std::binary_semaphore done{0};

    static void arm(const phalanx_command_surface* /*command*/, void* self) {
        auto& watch = *static_cast<stopwatch*>(self);
        watch.armed = std::chrono::steady_clock::now();
        watch.starved.emplace(0, 3);
    }

    static void run(const phalanx_command_surface* /*command*/, void* self) {
        auto& watch = *static_cast<stopwatch*>(self);
        watch.ran = std::chrono::steady_clock::now();
        watch.starved.reset();
        watch.done.release();
    }
};

} // namespace

TEST_CASE("the worker waits between its attempts to prepare a command", "[allocation]") {
    stopwatch watch;
    phalanx::instance instance;
    const auto& c_surface = connect_c(instance);
    const phalanx_observer_decl arming{
        "/arm", PHALANX_STAGE_CONCLUDE, &stopwatch::arm, &watch, nullptr, nullptr, nullptr};
    const phalanx_observer_decl running{
        "/work", PHALANX_STAGE_HANDLE, &stopwatch::run, &watch, nullptr, nullptr, nullptr};
    REQUIRE(c_surface.register_observer(c_surface.module, &arming) == PHALANX_REGISTER_ACCEPTED);
    REQUIRE(c_surface.register_observer(c_surface.module, &running) == PHALANX_REGISTER_ACCEPTED);

    submit_to(c_surface, "/arm");
    submit_to(c_surface, "/work");
    REQUIRE(watch.done.try_acquire_for(patience));
    instance.stop();

    // Three attempts fail, each followed by a wait of 100 ms; the bound leaves
    // room for a coarse clock.
    REQUIRE(watch.ran - watch.armed >= std::chrono::milliseconds{250});
}

TEST_CASE("stop returns while memory never comes back, giving up on each waiting command",
          "[allocation]") {
    constexpr int waiting = 50;
    starved_worker worker;
    worker.failures = std::numeric_limits<std::size_t>::max();
    work_observers observers{worker};
    phalanx::instance instance;
    const auto& c_surface = connect_c(instance);
    observers.register_with(c_surface);
    submit_to(c_surface, "/arm");
    REQUIRE(worker.armed.try_acquire_for(patience));
    for (int command = 0; command < waiting; ++command) {
        submit_to(c_surface, "/work"); // Accepted while the worker is short of memory.
    }

    const auto asked = std::chrono::steady_clock::now();
    instance.stop();

    // Waiting 100 ms for each command would take five seconds.
    REQUIRE(std::chrono::steady_clock::now() - asked < std::chrono::seconds{2});
    REQUIRE(worker.order() == "r");
}

namespace {

// Fails the first attempt to prepare the command after /arm, once the instance
// is stopping, so that attempt is also the last.
struct stopping_worker {
    const phalanx_module_surface* surface = nullptr;
    starved_worker worker;
    std::binary_semaphore queued{0};

    // A module learns that the instance is stopping only from a refused
    // submission. Nothing observes /probe.
    static void arm(const phalanx_command_surface* /*command*/, void* self) {
        auto& stopping = *static_cast<stopping_worker*>(self);
        if (!stopping.queued.try_acquire_for(patience)) {
            return;
        }
        const phalanx_command_decl probe{"/probe"};
        while (stopping.surface->submit(stopping.surface->module, &probe, nullptr) ==
               PHALANX_SUBMIT_ACCEPTED) {
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        stopping.worker.starved.emplace(0, 1);
    }
};

} // namespace

TEST_CASE("a command given up on runs no later stage, even once memory is back", "[allocation]") {
    stopping_worker stopping;
    starved_worker::observed gate{&stopping.worker, 'g'};
    starved_worker::observed handle{&stopping.worker, 'h'};
    phalanx::instance instance;
    const auto& c_surface = connect_c(instance);
    stopping.surface = &c_surface;
    const phalanx_observer_decl arming{
        "/arm", PHALANX_STAGE_CONCLUDE, &stopping_worker::arm, &stopping, nullptr, nullptr,
        nullptr};
    const phalanx_observer_decl gating{
        "/work", PHALANX_STAGE_GATE, &starved_worker::record, &gate, nullptr, nullptr, nullptr};
    const phalanx_observer_decl handling{
        "/work", PHALANX_STAGE_HANDLE, &starved_worker::record, &handle, nullptr, nullptr, nullptr};
    REQUIRE(c_surface.register_observer(c_surface.module, &arming) == PHALANX_REGISTER_ACCEPTED);
    REQUIRE(c_surface.register_observer(c_surface.module, &gating) == PHALANX_REGISTER_ACCEPTED);
    REQUIRE(c_surface.register_observer(c_surface.module, &handling) == PHALANX_REGISTER_ACCEPTED);

    submit_to(c_surface, "/arm");
    submit_to(c_surface, "/work");
    submit_to(c_surface, "/work");
    stopping.queued.release();
    instance.stop();

    // Only the second command ran: the first failed at Gate, so its Handle
    // observer never ran unchecked.
    REQUIRE(stopping.worker.order() == "gh");
}

TEST_CASE("modules can submit without delay while the worker waits for memory", "[allocation]") {
    constexpr int submissions = 20;
    starved_worker worker;
    worker.failures = std::numeric_limits<std::size_t>::max();
    work_observers observers{worker};
    phalanx::instance instance;
    const auto& c_surface = connect_c(instance);
    observers.register_with(c_surface);
    submit_to(c_surface, "/arm");
    submit_to(c_surface, "/work");
    REQUIRE(worker.armed.try_acquire_for(patience));

    std::chrono::steady_clock::duration submitting{0};
    for (int submission = 0; submission < submissions; ++submission) {
        // Lets the worker return to its wait between submissions.
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
        const auto asked = std::chrono::steady_clock::now();
        submit_to(c_surface, "/work");
        submitting += std::chrono::steady_clock::now() - asked;
    }

    // If the wait held the lock, nearly every submission would sit out most of
    // its 100 ms, about two seconds in all.
    REQUIRE(submitting < std::chrono::milliseconds{500});
}
