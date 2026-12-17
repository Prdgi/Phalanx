#include <phalanx/instance.hpp>
#include <phalanx/module.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <array>
#include <atomic>
#include <deque>
#include <string>
#include <vector>

namespace {

struct counter {
    std::atomic<int> runs{0};
    std::atomic<bool> got_command{false};

    static void count(const phalanx_command_surface* command, void* self) {
        auto& counted = *static_cast<counter*>(self);
        counted.got_command = command != nullptr;
        ++counted.runs;
    }

    phalanx_observer_decl on(const char* path) {
        return {path, PHALANX_STAGE_HANDLE, &count, this, nullptr, nullptr, nullptr};
    }
};

// Records a label for each observer as it runs; each observer is named by its
// label. Entries live in a deque so the address handed over as user data never
// moves.
struct recorder {
    struct observed {
        recorder* owner;
        std::string path;
        std::string label;
    };

    std::deque<observed> observers;
    std::vector<std::string> order;

    static void record(const phalanx_command_surface* /*command*/, void* entry) {
        const auto& ran = *static_cast<observed*>(entry);
        ran.owner->order.push_back(ran.label);
    }

    phalanx_observer_decl on(const char* path, phalanx_stage stage, const char* label,
                             const char* run_before = nullptr, const char* run_after = nullptr) {
        auto& entry = observers.emplace_back(observed{this, path, label});
        const char* const name = entry.label.c_str();
        return {entry.path.c_str(), stage, &record, &entry, name, run_before, run_after};
    }

    // A Handle observer, labelled with its path.
    phalanx_observer_decl on(const char* path) { return on(path, PHALANX_STAGE_HANDLE, path); }
};

struct staged {
    phalanx_stage stage;
    const char* label;
};

phalanx::module_surface connect(phalanx::instance& instance) {
    const auto connection = instance.connect(phalanx::make_module_info("example", "1.0.0"));
    REQUIRE(connection.result == phalanx::connect_result::accepted);
    REQUIRE(connection.surface != nullptr);
    return phalanx::module_surface{*connection.surface};
}

} // namespace

TEST_CASE("connect refuses a module that fails the connect checks", "[instance]") {
    phalanx::instance instance;
    const phalanx_module_info info{PHALANX_BOUNDARY_VERSION + 1, "example", "1.0.0"};

    const auto connection = instance.connect(info);

    REQUIRE(connection.result == phalanx::connect_result::unsupported_boundary);
    REQUIRE(connection.surface == nullptr);
}

TEST_CASE("a submitted command runs the observer on its path once", "[instance]") {
    phalanx::instance instance;
    counter observed;
    const auto surface = connect(instance);
    surface.observe(observed.on("/a"));

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(observed.runs == 1);
    REQUIRE(observed.got_command);
}

TEST_CASE("an observer on another path does not run", "[instance]") {
    phalanx::instance instance;
    counter observed;
    const auto surface = connect(instance);
    surface.observe(observed.on("/b"));

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(observed.runs == 0);
}

TEST_CASE("stop finishes every command already accepted", "[instance]") {
    phalanx::instance instance;
    counter observed;
    const auto surface = connect(instance);
    surface.observe(observed.on("/a"));

    for (int i = 0; i < 100; ++i) {
        REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    }
    instance.stop();

    REQUIRE(observed.runs == 100);
}

TEST_CASE("a stopped instance refuses commands", "[instance]") {
    phalanx::instance instance;
    const auto surface = connect(instance);
    instance.stop();

    REQUIRE(surface.submit("/a") == phalanx::submit_result::refused);
}

TEST_CASE("stopping twice does nothing more", "[instance]") {
    phalanx::instance instance;
    instance.stop();

    REQUIRE_NOTHROW(instance.stop());
}

TEST_CASE("an observer on the root path runs for every command", "[instance]") {
    phalanx::instance instance;
    counter observed;
    const auto surface = connect(instance);
    surface.observe(observed.on("/"));

    REQUIRE(surface.submit("/") == phalanx::submit_result::accepted);
    REQUIRE(surface.submit("/chat") == phalanx::submit_result::accepted);
    REQUIRE(surface.submit("/chat/say") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(observed.runs == 3);
}

TEST_CASE("an observer runs for a command sent below its path", "[instance]") {
    phalanx::instance instance;
    counter observed;
    const auto surface = connect(instance);
    surface.observe(observed.on("/chat"));

    REQUIRE(surface.submit("/chat/say") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(observed.runs == 1);
}

TEST_CASE("an observer does not run for a command sent above its path", "[instance]") {
    phalanx::instance instance;
    counter observed;
    const auto surface = connect(instance);
    surface.observe(observed.on("/chat/say"));

    REQUIRE(surface.submit("/chat") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(observed.runs == 0);
}

TEST_CASE("an observer does not run for a path that only starts with the same text", "[instance]") {
    struct paths {
        const char* observed;
        const char* submitted;
    };
    const auto [observed_path, submitted] = GENERATE(values<paths>({
        {"/chat", "/chatroom"},
        {"/chat", "/chat-x"},
        {"/chat/say", "/chat/sayonara"},
    }));
    phalanx::instance instance;
    counter observed;
    const auto surface = connect(instance);
    surface.observe(observed.on(observed_path));

    REQUIRE(surface.submit(submitted) == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(observed.runs == 0);
}

TEST_CASE("observers on a path and a path below it each run once", "[instance]") {
    phalanx::instance instance;
    counter parent;
    counter child;
    const auto surface = connect(instance);
    surface.observe(parent.on("/chat"));
    surface.observe(child.on("/chat/say"));

    REQUIRE(surface.submit("/chat/say") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(parent.runs == 1);
    REQUIRE(child.runs == 1);
}

TEST_CASE("observers on shorter paths run first, whatever order they registered in", "[instance]") {
    using paths = std::array<const char*, 3>;
    const auto registered =
        GENERATE(paths{"/", "/chat", "/chat/say"}, paths{"/", "/chat/say", "/chat"},
                 paths{"/chat", "/", "/chat/say"}, paths{"/chat", "/chat/say", "/"},
                 paths{"/chat/say", "/", "/chat"}, paths{"/chat/say", "/chat", "/"});
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    for (const auto* path : registered) {
        surface.observe(recording.on(path));
    }

    REQUIRE(surface.submit("/chat/say") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(recording.order == std::vector<std::string>{"/", "/chat", "/chat/say"});
}

TEST_CASE("observers run in stage order, whatever order they registered in", "[instance]") {
    constexpr staged gate{PHALANX_STAGE_GATE, "Gate"};
    constexpr staged prepare{PHALANX_STAGE_PREPARE, "Prepare"};
    constexpr staged handle{PHALANX_STAGE_HANDLE, "Handle"};
    constexpr staged conclude{PHALANX_STAGE_CONCLUDE, "Conclude"};
    using stages = std::array<staged, 4>;
    const auto registered = GENERATE_COPY(
        stages{conclude, handle, prepare, gate}, stages{handle, conclude, gate, prepare},
        stages{prepare, gate, conclude, handle}, stages{gate, conclude, prepare, handle});
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    for (const auto& [stage, label] : registered) {
        surface.observe(recording.on("/a", stage, label));
    }

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(recording.order == std::vector<std::string>{"Gate", "Prepare", "Handle", "Conclude"});
}

TEST_CASE("an earlier stage runs first even on a deeper path", "[instance]") {
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    surface.observe(recording.on("/chat", PHALANX_STAGE_HANDLE, "Handle /chat"));
    surface.observe(recording.on("/", PHALANX_STAGE_HANDLE, "Handle /"));
    surface.observe(recording.on("/chat/say", PHALANX_STAGE_GATE, "Gate /chat/say"));

    REQUIRE(surface.submit("/chat/say") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(recording.order ==
            std::vector<std::string>{"Gate /chat/say", "Handle /", "Handle /chat"});
}

TEST_CASE("within each stage, shorter paths still run first", "[instance]") {
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    surface.observe(recording.on("/chat/say", PHALANX_STAGE_CONCLUDE, "Conclude /chat/say"));
    surface.observe(recording.on("/chat/say", PHALANX_STAGE_GATE, "Gate /chat/say"));
    surface.observe(recording.on("/", PHALANX_STAGE_CONCLUDE, "Conclude /"));
    surface.observe(recording.on("/chat", PHALANX_STAGE_GATE, "Gate /chat"));

    REQUIRE(surface.submit("/chat/say") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(recording.order == std::vector<std::string>{"Gate /chat", "Gate /chat/say",
                                                        "Conclude /", "Conclude /chat/say"});
}

TEST_CASE("stages with no matching observer are passed over", "[instance]") {
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    surface.observe(recording.on("/a", PHALANX_STAGE_CONCLUDE, "Conclude /a"));
    surface.observe(recording.on("/other", PHALANX_STAGE_GATE, "Gate /other"));
    surface.observe(recording.on("/a", PHALANX_STAGE_PREPARE, "Prepare /a"));

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(recording.order == std::vector<std::string>{"Prepare /a", "Conclude /a"});
}

TEST_CASE("an observer declared to run before another on its path runs first", "[instance]") {
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    surface.observe(recording.on("/a", PHALANX_STAGE_HANDLE, "B"));
    surface.observe(recording.on("/a", PHALANX_STAGE_HANDLE, "C"));
    surface.observe(recording.on("/a", PHALANX_STAGE_HANDLE, "A", "B"));

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    // C is free to run first and was registered before A, so it still leads.
    REQUIRE(recording.order == std::vector<std::string>{"C", "A", "B"});
}

TEST_CASE("an observer declared to run after another on its path runs later", "[instance]") {
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    surface.observe(recording.on("/a", PHALANX_STAGE_HANDLE, "A", nullptr, "C"));
    surface.observe(recording.on("/a", PHALANX_STAGE_HANDLE, "B"));
    surface.observe(recording.on("/a", PHALANX_STAGE_HANDLE, "C"));

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(recording.order == std::vector<std::string>{"B", "C", "A"});
}

TEST_CASE("conflicting declarations never drop or repeat an observer", "[instance]") {
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    surface.observe(recording.on("/a", PHALANX_STAGE_HANDLE, "A", "B"));
    surface.observe(recording.on("/a", PHALANX_STAGE_HANDLE, "B", "A"));
    surface.observe(recording.on("/a", PHALANX_STAGE_HANDLE, "C", nullptr, "A"));
    surface.observe(recording.on("/a", PHALANX_STAGE_HANDLE, "D"));

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    // D is free, so it runs first. A and B conflict, so A, registered first,
    // runs next. C still runs after A, as it declared.
    REQUIRE(recording.order == std::vector<std::string>{"D", "A", "B", "C"});
}
