#include <phalanx/command.hpp>
#include <phalanx/instance.hpp>
#include <phalanx/module.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <latch>
#include <limits>
#include <memory>
#include <semaphore>
#include <set>
#include <span>
#include <string>
#include <thread>
#include <vector>

extern "C" phalanx_register_result
phalanx_test_observe_in_stage(const phalanx_module_surface* surface, const char* path, int stage,
                              phalanx_observer_fn run, void* user_data);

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
// label, unless it is only labelled. Entries live in a deque so the address handed over as user
// data never moves.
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

    // An observer with no name, for a label that is not a valid name, such as
    // one with a space or a '/'.
    phalanx_observer_decl labelled(const char* path, phalanx_stage stage, const char* label) {
        auto declared = on(path, stage, label);
        declared.observer_name = nullptr;
        return declared;
    }

    // A Handle observer with no name, labelled with its path.
    phalanx_observer_decl on(const char* path) {
        return labelled(path, PHALANX_STAGE_HANDLE, path);
    }

    // A Handle observer on /a with no name.
    phalanx_observer_decl unnamed(const char* label) {
        auto declared = on("/a", PHALANX_STAGE_HANDLE, label);
        declared.observer_name = nullptr;
        return declared;
    }
};

// Keeps a copy of the payload, format and metadata each observer reads, in the
// order they ran, since the view an observer gets lasts only for its call.
struct reader {
    struct entry {
        std::string name{};
        std::vector<std::byte> data{};
        bool data_non_null = false;
    };
    struct read {
        std::vector<std::byte> payload{};
        std::string format{};
        bool payload_non_null = false;
        std::uint64_t id = 0;
        std::string submitter{};
        std::vector<entry> entries{};
    };

    std::vector<read> reads;

    static std::vector<entry> entries_of(const phalanx_metadata& metadata) {
        std::vector<entry> kept;
        for (const auto& [name, data, size] : std::span{metadata.entries, metadata.entry_count}) {
            const auto bytes = std::span{static_cast<const std::byte*>(data), size};
            kept.push_back({name, {bytes.begin(), bytes.end()}, data != nullptr});
        }
        return kept;
    }

    static void keep(const phalanx_command_surface* command, void* self) {
        const phalanx::command_surface surface{*command};
        const auto bytes = surface.payload();
        static_cast<reader*>(self)->reads.push_back({{bytes.begin(), bytes.end()},
                                                     std::string{surface.format()},
                                                     command->payload->data != nullptr,
                                                     command->metadata->id,
                                                     std::string{command->metadata->submitter},
                                                     entries_of(*command->metadata)});
    }

    phalanx_observer_decl on(const char* path, phalanx_stage stage = PHALANX_STAGE_HANDLE) {
        return {path, stage, &keep, this, nullptr, nullptr, nullptr};
    }
};

std::vector<std::byte> bytes_of(std::string_view text) {
    std::vector<std::byte> bytes;
    for (const char letter : text) {
        bytes.push_back(static_cast<std::byte>(letter));
    }
    return bytes;
}

// Connects a module and keeps its C module surface, for tests that call the C
// surface directly.
const phalanx_module_surface& connect_c(phalanx::instance& instance) {
    const auto connection =
        instance.connect(phalanx::make_module_info("Example", "c-module", "1.0.0"));
    REQUIRE(connection.surface != nullptr);
    return *connection.surface;
}

struct staged {
    phalanx_stage stage;
    const char* label;
};

// Paths the framework refuses: no leading '/', an empty level, a trailing '/',
// or a byte outside the unreserved characters A-Z a-z 0-9 - . _ ~.
constexpr std::array malformed_paths{
    "",     "chat",  "chat/say", "/chat/",       "//",   "/chat//say", "//chat",
    "/a b", "/a\tb", "/a\x7f",   "/caf\xc3\xa9", "/a:b", "/a?b",       "/a%20",
};

phalanx::module_surface connect(phalanx::instance& instance, const char* name = "example") {
    const auto connection = instance.connect(phalanx::make_module_info("Example", name, "1.0.0"));
    REQUIRE(connection.result == phalanx::connect_result::accepted);
    REQUIRE(connection.surface != nullptr);
    return phalanx::module_surface{*connection.surface};
}

// Registers an observer the test relies on, and stops the test at once if the
// framework refuses it, since a refused observer never runs.
void require_registered(phalanx::module_surface surface, const phalanx_observer_decl& observer) {
    CAPTURE(observer.path);
    REQUIRE(surface.observe(observer) == phalanx::register_result::accepted);
}

} // namespace

TEST_CASE("connect refuses a module that fails the connect checks", "[instance]") {
    phalanx::instance instance;
    const phalanx_module_info info{PHALANX_BOUNDARY_VERSION + 1, "example", "1.0.0", "Example"};

    const auto connection = instance.connect(info);

    REQUIRE(connection.result == phalanx::connect_result::unsupported_boundary);
    REQUIRE(connection.surface == nullptr);
}

TEST_CASE("connect refuses a module whose provider and name are taken", "[instance]") {
    phalanx::instance instance;
    REQUIRE(instance.connect(phalanx::make_module_info("Example", "chat", "1.0.0")).result ==
            phalanx::connect_result::accepted);

    const auto again = instance.connect(phalanx::make_module_info("Example", "chat", "2.0.0"));

    REQUIRE(again.result == phalanx::connect_result::name_taken);
    REQUIRE(again.surface == nullptr);
}

TEST_CASE("connect accepts a taken name under another provider", "[instance]") {
    phalanx::instance instance;
    REQUIRE(instance.connect(phalanx::make_module_info("Example", "chat", "1.0.0")).result ==
            phalanx::connect_result::accepted);

    const auto other = instance.connect(phalanx::make_module_info("Acme", "chat", "1.0.0"));

    REQUIRE(other.result == phalanx::connect_result::accepted);
    REQUIRE(other.surface != nullptr);
}

TEST_CASE("a provider and name are taken only within their instance", "[instance]") {
    const auto info = phalanx::make_module_info("Example", "chat", "1.0.0");
    {
        phalanx::instance earlier;
        REQUIRE(earlier.connect(info).result == phalanx::connect_result::accepted);
        phalanx::instance beside;
        REQUIRE(beside.connect(info).result == phalanx::connect_result::accepted);
    }
    phalanx::instance later;

    REQUIRE(later.connect(info).result == phalanx::connect_result::accepted);
}

TEST_CASE("of two modules connecting with one provider and name at once, one is accepted",
          "[instance]") {
    phalanx::instance instance;
    const auto info = phalanx::make_module_info("Example", "chat", "1.0.0");
    constexpr int attempts = 8;
    std::latch start{attempts};
    std::array<phalanx::connect_result, attempts> results{};
    {
        std::vector<std::jthread> threads;
        for (int index = 0; index < attempts; ++index) {
            threads.emplace_back([&, index] {
                start.arrive_and_wait();
                results[static_cast<std::size_t>(index)] = instance.connect(info).result;
            });
        }
    }

    REQUIRE(std::ranges::count(results, phalanx::connect_result::accepted) == 1);
    REQUIRE(std::ranges::count(results, phalanx::connect_result::name_taken) == attempts - 1);
}

TEST_CASE("a submitted command runs the observer on its path once", "[instance]") {
    phalanx::instance instance;
    counter observed;
    const auto surface = connect(instance);
    require_registered(surface, observed.on("/a"));

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(observed.runs == 1);
    REQUIRE(observed.got_command);
}

TEST_CASE("an observer on another path does not run", "[instance]") {
    phalanx::instance instance;
    counter observed;
    const auto surface = connect(instance);
    require_registered(surface, observed.on("/b"));

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(observed.runs == 0);
}

TEST_CASE("stop finishes every command already accepted", "[instance]") {
    phalanx::instance instance;
    counter observed;
    const auto surface = connect(instance);
    require_registered(surface, observed.on("/a"));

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
    require_registered(surface, observed.on("/"));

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
    require_registered(surface, observed.on("/chat"));

    REQUIRE(surface.submit("/chat/say") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(observed.runs == 1);
}

TEST_CASE("an observer does not run for a command sent above its path", "[instance]") {
    phalanx::instance instance;
    counter observed;
    const auto surface = connect(instance);
    require_registered(surface, observed.on("/chat/say"));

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
    require_registered(surface, observed.on(observed_path));

    REQUIRE(surface.submit(submitted) == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(observed.runs == 0);
}

TEST_CASE("observers on a path and a path below it each run once", "[instance]") {
    phalanx::instance instance;
    counter parent;
    counter child;
    const auto surface = connect(instance);
    require_registered(surface, parent.on("/chat"));
    require_registered(surface, child.on("/chat/say"));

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
        require_registered(surface, recording.on(path));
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
        require_registered(surface, recording.on("/a", stage, label));
    }

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(recording.order == std::vector<std::string>{"Gate", "Prepare", "Handle", "Conclude"});
}

TEST_CASE("an earlier stage runs first even on a deeper path", "[instance]") {
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    require_registered(surface, recording.labelled("/chat", PHALANX_STAGE_HANDLE, "Handle /chat"));
    require_registered(surface, recording.labelled("/", PHALANX_STAGE_HANDLE, "Handle /"));
    require_registered(surface,
                       recording.labelled("/chat/say", PHALANX_STAGE_GATE, "Gate /chat/say"));

    REQUIRE(surface.submit("/chat/say") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(recording.order ==
            std::vector<std::string>{"Gate /chat/say", "Handle /", "Handle /chat"});
}

TEST_CASE("within each stage, shorter paths still run first", "[instance]") {
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    require_registered(
        surface, recording.labelled("/chat/say", PHALANX_STAGE_CONCLUDE, "Conclude /chat/say"));
    require_registered(surface,
                       recording.labelled("/chat/say", PHALANX_STAGE_GATE, "Gate /chat/say"));
    require_registered(surface, recording.labelled("/", PHALANX_STAGE_CONCLUDE, "Conclude /"));
    require_registered(surface, recording.labelled("/chat", PHALANX_STAGE_GATE, "Gate /chat"));

    REQUIRE(surface.submit("/chat/say") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(recording.order == std::vector<std::string>{"Gate /chat", "Gate /chat/say",
                                                        "Conclude /", "Conclude /chat/say"});
}

TEST_CASE("stages with no matching observer are passed over", "[instance]") {
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    require_registered(surface, recording.labelled("/a", PHALANX_STAGE_CONCLUDE, "Conclude /a"));
    require_registered(surface, recording.labelled("/other", PHALANX_STAGE_GATE, "Gate /other"));
    require_registered(surface, recording.labelled("/a", PHALANX_STAGE_PREPARE, "Prepare /a"));

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(recording.order == std::vector<std::string>{"Prepare /a", "Conclude /a"});
}

TEST_CASE("an observer declared to run before another on its path runs first", "[instance]") {
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "B"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "C"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "A", "B"));

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    // C is free to run first and was registered before A, so it still leads.
    REQUIRE(recording.order == std::vector<std::string>{"C", "A", "B"});
}

TEST_CASE("an observer declared to run after another on its path runs later", "[instance]") {
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "A", nullptr, "C"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "B"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "C"));

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(recording.order == std::vector<std::string>{"B", "C", "A"});
}

TEST_CASE("conflicting declarations never drop or repeat an observer", "[instance]") {
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "A", "B"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "B", "A"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "C", nullptr, "A"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "D"));

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    // D is free, so it runs first. A and B conflict, so A, registered first,
    // runs next. C still runs after A, as it declared.
    REQUIRE(recording.order == std::vector<std::string>{"D", "A", "B", "C"});
}

TEST_CASE("an observer waiting on a conflict still runs after it", "[instance]") {
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "C", nullptr, "A"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "A", "B"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "B", "A"));

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    // C was registered first but waits on A, so A, first in the conflict,
    // leads. That frees B and C, and C was registered earlier.
    REQUIRE(recording.order == std::vector<std::string>{"A", "C", "B"});
}

TEST_CASE("a conflict waiting on another conflict runs after it", "[instance]") {
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "P", "Q", "Y"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "Q", "P"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "X", "Y"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "Y", "X"));

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    // P and Q conflict, and so do X and Y, but P also runs after Y, so the
    // conflict between X and Y is settled first.
    REQUIRE(recording.order == std::vector<std::string>{"X", "Y", "P", "Q"});
}

TEST_CASE("a conflict that waits on another, through others, runs after it", "[instance]") {
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "A", "B"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "B", "A"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "W", "A", "X"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "X", nullptr, "W"));

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    // B waits on W only through A, but that still puts the conflict between W
    // and X first.
    REQUIRE(recording.order == std::vector<std::string>{"W", "X", "A", "B"});
}

TEST_CASE("declarations chain, whatever order the observers registered in", "[instance]") {
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "C"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "B", "C"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "A", "B"));

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(recording.order == std::vector<std::string>{"A", "B", "C"});
}

TEST_CASE("an observer may declare both what it runs before and after", "[instance]") {
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "B"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "C", "B", "A"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "A"));

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(recording.order == std::vector<std::string>{"A", "C", "B"});
}

TEST_CASE("a declaration naming no observer has no effect", "[instance]") {
    const auto* const missing = GENERATE("missing", "");
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    require_registered(surface, recording.unnamed("first"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "A", missing, missing));
    require_registered(surface, recording.unnamed("last"));

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(recording.order == std::vector<std::string>{"first", "A", "last"});
}

TEST_CASE("an observer named \"\" has no name", "[instance]") {
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "Z", nullptr, ""));
    auto empty = recording.on("/a", PHALANX_STAGE_HANDLE, "Y");
    empty.observer_name = "";
    require_registered(surface, empty);
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "X", ""));

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(recording.order == std::vector<std::string>{"Z", "Y", "X"});
}

TEST_CASE("an observer whose name is not valid is refused and never runs", "[instance]") {
    const char* const name =
        GENERATE(as<const char*>{}, ":", "a:b", "Example:example:B", "a b", "a/b", "caf\xc3\xa9");
    CAPTURE(name);
    counter observed;
    phalanx::instance instance;
    const auto surface = connect(instance);
    auto declared = observed.on("/a");
    declared.observer_name = name;

    REQUIRE(surface.observe(declared) == phalanx::register_result::refused);
    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();
    REQUIRE(observed.runs == 0);
}

TEST_CASE("a reference that is neither a name nor provider:module:observer is refused",
          "[instance]") {
    const char* const reference = GENERATE(as<const char*>{}, ":", "a:b", ":b", "a:", "::", "a::b",
                                           ":a:b", "a:b:", "a:b:c:d", "a b", "P:m:o b", "P:m/x:o");
    const bool before = GENERATE(true, false);
    CAPTURE(reference, before);
    counter observed;
    phalanx::instance instance;
    const auto surface = connect(instance);
    auto declared = observed.on("/a");
    (before ? declared.run_before : declared.run_after) = reference;

    REQUIRE(surface.observe(declared) == phalanx::register_result::refused);
    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();
    REQUIRE(observed.runs == 0);
}

TEST_CASE("a bare name or provider:module:observer is a valid reference", "[instance]") {
    const char* const reference =
        GENERATE(as<const char*>{}, "check", "Example:example:check", "Acme:chat:log-1.x~");
    CAPTURE(reference);
    phalanx::instance instance;
    const auto surface = connect(instance);
    counter observed;
    auto declared = observed.on("/a");
    declared.run_before = reference;
    declared.run_after = reference;

    REQUIRE(surface.observe(declared) == phalanx::register_result::accepted);
}

TEST_CASE("a declaration never applies to its own observer", "[instance]") {
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "A", "A"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "B"));

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(recording.order == std::vector<std::string>{"A", "B"});
}

TEST_CASE("a declaration applies to every observer of the module with that name", "[instance]") {
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    require_registered(surface,
                       recording.on("/a", PHALANX_STAGE_HANDLE, "after-both", nullptr, "check"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "check"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "check"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "before-both", "check"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "last"));

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(recording.order ==
            std::vector<std::string>{"before-both", "check", "check", "after-both", "last"});
}

TEST_CASE("an observer sharing a name follows the others with that name", "[instance]") {
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    require_registered(surface,
                       recording.on("/a", PHALANX_STAGE_HANDLE, "check", nullptr, "check"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "check"));
    recording.observers.back().label = "second check";

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(recording.order == std::vector<std::string>{"second check", "check"});
}

TEST_CASE("a declaration never reorders observers on different paths", "[instance]") {
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    require_registered(surface, recording.on("/chat/say", PHALANX_STAGE_HANDLE, "A", "B"));
    require_registered(surface, recording.on("/chat", PHALANX_STAGE_HANDLE, "B"));

    REQUIRE(surface.submit("/chat/say") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(recording.order == std::vector<std::string>{"B", "A"});
}

TEST_CASE("a declaration never reorders observers in different stages", "[instance]") {
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "A", "G"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "B"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_GATE, "G"));

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(recording.order == std::vector<std::string>{"G", "A", "B"});
}

TEST_CASE("a name refers only to observers of the declaring module", "[instance]") {
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto other = connect(instance, "other");
    const auto declaring = connect(instance, "declaring");
    require_registered(other, recording.on("/a", PHALANX_STAGE_HANDLE, "B"));
    require_registered(declaring, recording.on("/a", PHALANX_STAGE_HANDLE, "A", "B"));

    REQUIRE(declaring.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(recording.order == std::vector<std::string>{"B", "A"});
}

TEST_CASE("a fully qualified name reaches another module's observer", "[instance]") {
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto other = connect(instance, "other");
    const auto declaring = connect(instance, "declaring");
    require_registered(other, recording.on("/a", PHALANX_STAGE_HANDLE, "B"));
    require_registered(declaring, recording.on("/a", PHALANX_STAGE_HANDLE, "A", "Example:other:B"));

    REQUIRE(declaring.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(recording.order == std::vector<std::string>{"A", "B"});
}

TEST_CASE("a fully qualified name of the declaring module is its bare name", "[instance]") {
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    require_registered(surface,
                       recording.on("/a", PHALANX_STAGE_HANDLE, "A", nullptr, "Example:example:B"));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "B"));

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(recording.order == std::vector<std::string>{"B", "A"});
}

TEST_CASE("a fully qualified name reaches a module that connects later", "[instance]") {
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto declaring = connect(instance, "declaring");
    require_registered(declaring,
                       recording.on("/a", PHALANX_STAGE_HANDLE, "A", nullptr, "Example:late:B"));
    const auto late = connect(instance, "late");
    require_registered(late, recording.on("/a", PHALANX_STAGE_HANDLE, "B"));

    REQUIRE(declaring.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(recording.order == std::vector<std::string>{"B", "A"});
}

TEST_CASE("names are copied when an observer registers", "[instance]") {
    constexpr auto long_name = "a-name-too-long-for-any-small-string-buffer-so-it-is-on-the-heap";
    recorder recording; // Before the instance, so it outlives the worker.
    phalanx::instance instance;
    const auto surface = connect(instance);
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "B", nullptr, long_name));
    require_registered(surface, recording.on("/a", PHALANX_STAGE_HANDLE, "D"));
    {
        std::string name{long_name};
        std::string before{"D"};
        auto named = recording.on("/a", PHALANX_STAGE_HANDLE, "A");
        named.observer_name = name.c_str();
        require_registered(surface, named);
        auto declaring = recording.on("/a", PHALANX_STAGE_HANDLE, "E");
        declaring.run_before = before.c_str();
        require_registered(surface, declaring);
        name.assign(name.size(), 'x');
        before.assign(before.size(), 'x');
    }

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(recording.order == std::vector<std::string>{"A", "B", "E", "D"});
}

TEST_CASE("an observer reads the payload and format its command was submitted with", "[instance]") {
    phalanx::instance instance;
    reader observed;
    const auto surface = connect(instance);
    require_registered(surface, observed.on("/a"));
    const auto submitted = bytes_of("{\"say\":\"hi\"}");

    REQUIRE(surface.submit("/a", submitted, "application/json") ==
            phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(observed.reads.size() == 1);
    REQUIRE(observed.reads[0].payload == submitted);
    REQUIRE(observed.reads[0].format == "application/json");
}

TEST_CASE("every observer of a command, in every stage, reads the same payload", "[instance]") {
    phalanx::instance instance;
    reader observed;
    const auto surface = connect(instance);
    require_registered(surface, observed.on("/a", PHALANX_STAGE_GATE));
    require_registered(surface, observed.on("/", PHALANX_STAGE_HANDLE));
    require_registered(surface, observed.on("/a", PHALANX_STAGE_CONCLUDE));
    const auto submitted = bytes_of("payload");

    REQUIRE(surface.submit("/a", submitted, "text/plain") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(observed.reads.size() == 3);
    for (const auto& read : observed.reads) {
        REQUIRE(read.payload == submitted);
        REQUIRE(read.format == "text/plain");
    }
}

TEST_CASE("each command's observers read that command's own payload", "[instance]") {
    phalanx::instance instance;
    reader observed;
    const auto surface = connect(instance);
    require_registered(surface, observed.on("/"));

    REQUIRE(surface.submit("/a", bytes_of("first"), "text/plain") ==
            phalanx::submit_result::accepted);
    REQUIRE(surface.submit("/b", bytes_of("second"), "application/json") ==
            phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(observed.reads.size() == 2);
    REQUIRE(observed.reads[0].payload == bytes_of("first"));
    REQUIRE(observed.reads[0].format == "text/plain");
    REQUIRE(observed.reads[1].payload == bytes_of("second"));
    REQUIRE(observed.reads[1].format == "application/json");
}

TEST_CASE("one module's commands have different ids, none of them 0", "[instance]") {
    phalanx::instance instance;
    reader observed;
    const auto surface = connect(instance);
    require_registered(surface, observed.on("/a"));

    for (int sent = 0; sent < 3; ++sent) {
        REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    }
    instance.stop();

    REQUIRE(observed.reads.size() == 3);
    std::set<std::uint64_t> ids;
    for (const auto& read : observed.reads) {
        REQUIRE(read.id != 0);
        REQUIRE(read.submitter == "example:example");
        ids.insert(read.id);
    }
    REQUIRE(ids.size() == 3);
}

TEST_CASE("commands submitted from several threads at once each have their own id and submitter",
          "[instance]") {
    constexpr int per_module = 200;
    const std::array<const char*, 4> names{"one", "two", "three", "four"};
    constexpr std::string_view prefix{"example:"};
    phalanx::instance instance;
    reader observed;
    require_registered(connect(instance), observed.on("/a"));
    std::atomic<int> accepted{0};
    std::latch start{static_cast<std::ptrdiff_t>(names.size())};

    std::vector<std::jthread> threads;
    for (const char* const name : names) {
        threads.emplace_back([&accepted, &start, name, surface = connect(instance, name)] {
            const auto sender = bytes_of(name);
            start.arrive_and_wait();
            for (int sent = 0; sent < per_module; ++sent) {
                accepted +=
                    surface.submit("/a", sender) == phalanx::submit_result::accepted ? 1 : 0;
            }
        });
    }
    threads.clear(); // Joins them.
    instance.stop();

    REQUIRE(accepted == per_module * 4);
    std::set<std::uint64_t> ids;
    std::multiset<std::string> submitters;
    for (const auto& read : observed.reads) {
        ids.insert(read.id);
        submitters.insert(read.submitter);
        // Each command carries its sender's name, so a swapped submitter shows.
        REQUIRE(std::ranges::equal(bytes_of(read.submitter.substr(prefix.size())), read.payload));
    }
    REQUIRE(ids.size() == per_module * 4);
    for (const char* const submitter :
         {"example:one", "example:two", "example:three", "example:four"}) {
        CAPTURE(submitter);
        REQUIRE(submitters.count(submitter) == per_module);
    }
}

TEST_CASE("every observer of a command, in every stage, reads the same id and submitter",
          "[instance]") {
    phalanx::instance instance;
    reader observed;
    const auto surface = connect(instance, "submitter");
    const auto other = connect(instance, "observer");
    require_registered(other, observed.on("/a", PHALANX_STAGE_GATE));
    require_registered(other, observed.on("/a", PHALANX_STAGE_PREPARE));
    require_registered(other, observed.on("/", PHALANX_STAGE_HANDLE));
    require_registered(other, observed.on("/a", PHALANX_STAGE_CONCLUDE));

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(observed.reads.size() == 4);
    for (const auto& read : observed.reads) {
        REQUIRE(read.id == observed.reads[0].id);
        REQUIRE(read.submitter == "example:submitter");
    }
}

TEST_CASE("submitters with one name are told apart by their provider", "[instance]") {
    phalanx::instance instance;
    reader observed;
    require_registered(connect(instance, "observer"), observed.on("/a"));
    const auto first = instance.connect(phalanx::make_module_info("acme", "chat", "1.0.0"));
    const auto second = instance.connect(phalanx::make_module_info("other", "chat", "1.0.0"));
    REQUIRE(first.surface != nullptr);
    REQUIRE(second.surface != nullptr);

    REQUIRE(phalanx::module_surface{*first.surface}.submit("/a") ==
            phalanx::submit_result::accepted);
    REQUIRE(phalanx::module_surface{*second.surface}.submit("/a") ==
            phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(observed.reads.size() == 2);
    REQUIRE(observed.reads[0].submitter == "acme:chat");
    REQUIRE(observed.reads[1].submitter == "other:chat");
}

TEST_CASE("a submitter reads in lowercase, its other characters unchanged", "[instance]") {
    phalanx::instance instance;
    reader observed;
    const auto connection =
        instance.connect(phalanx::make_module_info("AZaz-09", "Module.Manager_~", "1.0.0"));
    REQUIRE(connection.surface != nullptr);
    const phalanx::module_surface surface{*connection.surface};
    require_registered(surface, observed.on("/a"));

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(observed.reads.size() == 1);
    REQUIRE(observed.reads[0].submitter == "azaz-09:module.manager_~");
}

namespace {

// Submits a command to /answer from inside its observer, through its own module
// surface, and says when it has.
struct answering {
    phalanx::module_surface surface;
    std::atomic<bool> accepted{false};
    std::binary_semaphore answered{0};

    static void answer(const phalanx_command_surface* /*command*/, void* self) {
        auto& module = *static_cast<answering*>(self);
        module.accepted = module.surface.submit("/answer") == phalanx::submit_result::accepted;
        module.answered.release();
    }
};

} // namespace

TEST_CASE("a command an observer submits has its own id and names the observer's module",
          "[instance]") {
    phalanx::instance instance;
    reader observed;
    const auto asking = connect(instance, "asking");
    answering module{connect(instance, "answering")};
    require_registered(asking, observed.on("/"));
    require_registered(module.surface, {"/ask", PHALANX_STAGE_HANDLE, &answering::answer, &module,
                                        nullptr, nullptr, nullptr});

    REQUIRE(asking.submit("/ask") == phalanx::submit_result::accepted);
    // A stopped instance refuses commands, so the observer submits first.
    module.answered.acquire();
    instance.stop();

    REQUIRE(module.accepted);
    REQUIRE(observed.reads.size() == 2);
    REQUIRE(observed.reads[0].submitter == "example:asking");
    REQUIRE(observed.reads[1].submitter == "example:answering");
    REQUIRE(observed.reads[1].id != 0);
    REQUIRE(observed.reads[1].id != observed.reads[0].id);
}

TEST_CASE("refused commands leave the metadata of accepted ones right", "[instance]") {
    phalanx::instance instance{phalanx::instance_options{.payload_limit = 300}};
    reader observed;
    const auto& c_surface = connect_c(instance);
    require_registered(phalanx::module_surface{c_surface}, observed.on("/a"));
    const phalanx_command_decl command{"/a", nullptr, 0};
    const phalanx_command_decl malformed{"/a/", nullptr, 0};
    const std::string bytes(301, 'x');
    const std::string long_tag(PHALANX_FORMAT_LIMIT + 1, 't');
    const phalanx_payload empty{nullptr, 0, nullptr};
    const phalanx_payload no_data{nullptr, 1, nullptr};
    const phalanx_payload oversized{bytes.data(), bytes.size(), nullptr};
    const phalanx_payload long_tagged{"", 0, long_tag.c_str()};
    const auto submit = [&](const phalanx_command_decl* sent, const phalanx_payload* payload) {
        return c_surface.submit(c_surface.module, sent, payload);
    };

    REQUIRE(submit(&command, &empty) == PHALANX_SUBMIT_ACCEPTED);
    REQUIRE(submit(nullptr, nullptr) == PHALANX_SUBMIT_REFUSED);
    REQUIRE(submit(&malformed, nullptr) == PHALANX_SUBMIT_REFUSED);
    REQUIRE(submit(&command, &no_data) == PHALANX_SUBMIT_REFUSED);
    REQUIRE(submit(&command, &oversized) == PHALANX_SUBMIT_REFUSED);
    REQUIRE(submit(&command, &long_tagged) == PHALANX_SUBMIT_REFUSED);
    REQUIRE(submit(&command, &empty) == PHALANX_SUBMIT_ACCEPTED);
    instance.stop();

    REQUIRE(observed.reads.size() == 2);
    REQUIRE(observed.reads[0].id != 0);
    REQUIRE(observed.reads[1].id != 0);
    REQUIRE(observed.reads[0].id != observed.reads[1].id);
    REQUIRE(observed.reads[0].submitter == "example:c-module");
    REQUIRE(observed.reads[1].submitter == "example:c-module");
}

TEST_CASE("the submitter is copied from the strings its module declared", "[instance]") {
    phalanx::instance instance;
    reader observed;
    std::string provider{"acme"};
    std::string name{"chat"};
    const auto connection =
        instance.connect(phalanx::make_module_info(provider.c_str(), name.c_str(), "1.0.0"));
    REQUIRE(connection.surface != nullptr);
    const phalanx::module_surface surface{*connection.surface};
    require_registered(surface, observed.on("/a"));
    std::ranges::fill(provider, 'x');
    std::ranges::fill(name, 'x');

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(observed.reads.size() == 1);
    REQUIRE(observed.reads[0].submitter == "acme:chat");
}

TEST_CASE("a null payload at the C surface is an empty payload with no format", "[instance]") {
    phalanx::instance instance;
    reader observed;
    const auto& c_surface = connect_c(instance);
    require_registered(phalanx::module_surface{c_surface}, observed.on("/a"));
    const phalanx_command_decl command{"/a", nullptr, 0};

    REQUIRE(c_surface.submit(c_surface.module, &command, nullptr) == PHALANX_SUBMIT_ACCEPTED);
    instance.stop();

    REQUIRE(observed.reads.size() == 1);
    REQUIRE(observed.reads[0].payload.empty());
    REQUIRE(observed.reads[0].payload_non_null);
    REQUIRE(observed.reads[0].format.empty());
}

TEST_CASE("a command submitted with only a path has an empty payload and no format", "[instance]") {
    phalanx::instance instance;
    reader observed;
    const auto surface = connect(instance);
    require_registered(surface, observed.on("/a"));

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(observed.reads.size() == 1);
    REQUIRE(observed.reads[0].payload.empty());
    REQUIRE(observed.reads[0].payload_non_null);
    REQUIRE(observed.reads[0].format.empty());
}

TEST_CASE("a null format reads as no format", "[instance]") {
    phalanx::instance instance;
    reader observed;
    const auto& c_surface = connect_c(instance);
    require_registered(phalanx::module_surface{c_surface}, observed.on("/a"));
    const phalanx_command_decl command{"/a", nullptr, 0};
    const phalanx_payload payload{"x", 1, nullptr};

    REQUIRE(c_surface.submit(c_surface.module, &command, &payload) == PHALANX_SUBMIT_ACCEPTED);
    instance.stop();

    REQUIRE(observed.reads.size() == 1);
    REQUIRE(observed.reads[0].payload == bytes_of("x"));
    REQUIRE(observed.reads[0].format.empty());
}

TEST_CASE("a null command is refused", "[instance]") {
    phalanx::instance instance;
    counter observed;
    const auto& c_surface = connect_c(instance);
    require_registered(phalanx::module_surface{c_surface}, observed.on("/"));

    REQUIRE(c_surface.submit(c_surface.module, nullptr, nullptr) == PHALANX_SUBMIT_REFUSED);
    instance.stop();

    REQUIRE(observed.runs == 0);
}

TEST_CASE("a command submitted with a null module handle is refused and never runs", "[instance]") {
    phalanx::instance instance;
    counter observed;
    const auto& c_surface = connect_c(instance);
    require_registered(phalanx::module_surface{c_surface}, observed.on("/"));
    const phalanx_command_decl command{"/a", nullptr, 0};

    REQUIRE(c_surface.submit(nullptr, &command, nullptr) == PHALANX_SUBMIT_REFUSED);
    REQUIRE(c_surface.submit(nullptr, nullptr, nullptr) == PHALANX_SUBMIT_REFUSED);
    instance.stop();

    REQUIRE(observed.runs == 0);
}

TEST_CASE("a payload with null data and a size is refused", "[instance]") {
    phalanx::instance instance;
    counter observed;
    const auto& c_surface = connect_c(instance);
    require_registered(phalanx::module_surface{c_surface}, observed.on("/a"));
    const phalanx_command_decl command{"/a", nullptr, 0};
    const phalanx_payload payload{nullptr, 4, "text/plain"};

    REQUIRE(c_surface.submit(c_surface.module, &command, &payload) == PHALANX_SUBMIT_REFUSED);
    instance.stop();

    REQUIRE(observed.runs == 0);
}

TEST_CASE("a stopped instance refuses a command with a payload", "[instance]") {
    phalanx::instance instance;
    reader observed;
    const auto surface = connect(instance);
    require_registered(surface, observed.on("/a"));
    instance.stop();

    REQUIRE(surface.submit("/a", bytes_of("late"), "text/plain") ==
            phalanx::submit_result::refused);
    REQUIRE(observed.reads.empty());
}

namespace {

// Submits through the C surface, so a test can pass what the C++ wrapper
// never does, such as a size its buffer does not hold.
phalanx_submit_result submit_c(const phalanx_module_surface& surface, const void* data,
                               std::size_t size, const char* format) {
    const phalanx_command_decl command{"/a", nullptr, 0};
    const phalanx_payload payload{data, size, format};
    return surface.submit(surface.module, &command, &payload);
}

} // namespace

TEST_CASE("a payload at the limit is accepted and one byte over is refused", "[instance]") {
    phalanx::instance instance{phalanx::instance_options{.payload_limit = 4}};
    reader observed;
    const auto& c_surface = connect_c(instance);
    require_registered(phalanx::module_surface{c_surface}, observed.on("/a"));

    REQUIRE(submit_c(c_surface, "abcde", 5, nullptr) == PHALANX_SUBMIT_REFUSED);
    REQUIRE(submit_c(c_surface, "abcd", 4, nullptr) == PHALANX_SUBMIT_ACCEPTED);
    instance.stop();

    REQUIRE(observed.reads.size() == 1);
    REQUIRE(observed.reads[0].payload == bytes_of("abcd"));
}

TEST_CASE("the format tag counts toward the limit", "[instance]") {
    phalanx::instance instance{phalanx::instance_options{.payload_limit = 4}};
    reader observed;
    const auto& c_surface = connect_c(instance);
    require_registered(phalanx::module_surface{c_surface}, observed.on("/a"));

    REQUIRE(submit_c(c_surface, "ab", 2, "cde") == PHALANX_SUBMIT_REFUSED);
    REQUIRE(submit_c(c_surface, nullptr, 0, "abcde") == PHALANX_SUBMIT_REFUSED);
    REQUIRE(submit_c(c_surface, "ab", 2, "cd") == PHALANX_SUBMIT_ACCEPTED);
    instance.stop();

    REQUIRE(observed.reads.size() == 1);
    REQUIRE(observed.reads[0].format == "cd");
}

TEST_CASE("a limit of 0 accepts only an empty payload with no format", "[instance]") {
    phalanx::instance instance{phalanx::instance_options{.payload_limit = 0}};
    reader observed;
    const auto& c_surface = connect_c(instance);
    const phalanx_command_decl command{"/a", nullptr, 0};
    require_registered(phalanx::module_surface{c_surface}, observed.on("/a"));

    REQUIRE(c_surface.submit(c_surface.module, &command, nullptr) == PHALANX_SUBMIT_ACCEPTED);
    REQUIRE(submit_c(c_surface, nullptr, 0, nullptr) == PHALANX_SUBMIT_ACCEPTED);
    REQUIRE(submit_c(c_surface, nullptr, 0, "") == PHALANX_SUBMIT_ACCEPTED);
    REQUIRE(submit_c(c_surface, "a", 1, nullptr) == PHALANX_SUBMIT_REFUSED);
    REQUIRE(submit_c(c_surface, nullptr, 0, "a") == PHALANX_SUBMIT_REFUSED);
    instance.stop();

    REQUIRE(observed.reads.size() == 3);
}

namespace {

// Submits a command for /a with these entries through the C surface, and with no
// payload unless a test gives one.
phalanx_submit_result submit_entries(const phalanx_module_surface& surface,
                                     std::span<const phalanx_metadata_entry> entries,
                                     const phalanx_payload* payload = nullptr) {
    const phalanx_command_decl command{"/a", entries.data(), entries.size()};
    return surface.submit(surface.module, &command, payload);
}

phalanx_submit_result submit_entry(const phalanx_module_surface& surface,
                                   const phalanx_metadata_entry& entry,
                                   const phalanx_payload* payload = nullptr) {
    return submit_entries(surface, std::span{&entry, 1}, payload);
}

} // namespace

TEST_CASE("an entry whose name is not valid is refused", "[instance]") {
    phalanx::instance instance;
    counter observed;
    const auto& c_surface = connect_c(instance);
    require_registered(phalanx::module_surface{c_surface}, observed.on("/a"));

    for (const char* const name : {"", "a b", "acme:caller", "a/b", "caf\xc3\xa9", "a\x7f"}) {
        CAPTURE(name);
        CHECK(submit_entry(c_surface, {name, "x", 1}) == PHALANX_SUBMIT_REFUSED);
    }
    instance.stop();

    REQUIRE(observed.runs == 0);
}

TEST_CASE("an entry name given twice, whatever its case, is refused", "[instance]") {
    phalanx::instance instance;
    counter observed;
    const auto& c_surface = connect_c(instance);
    require_registered(phalanx::module_surface{c_surface}, observed.on("/a"));
    const phalanx_metadata_entry caller{"caller", "x", 1};
    const phalanx_metadata_entry trace{"trace", "x", 1};

    CHECK(submit_entries(c_surface, std::array{caller, trace, caller}) == PHALANX_SUBMIT_REFUSED);
    CHECK(submit_entries(c_surface, std::array{caller, phalanx_metadata_entry{"CalleR", "y", 1}}) ==
          PHALANX_SUBMIT_REFUSED);
    CHECK(
        submit_entries(c_surface, std::array{caller, phalanx_metadata_entry{"caller2", "y", 1}}) ==
        PHALANX_SUBMIT_ACCEPTED);
    instance.stop();

    REQUIRE(observed.runs == 1);
}

TEST_CASE("a command carries at most PHALANX_ENTRY_COUNT_LIMIT entries", "[instance]") {
    phalanx::instance instance;
    reader observed;
    const auto& c_surface = connect_c(instance);
    require_registered(phalanx::module_surface{c_surface}, observed.on("/a"));
    std::vector<std::string> names;
    for (int index = 0; index < 17; ++index) {
        names.push_back("entry-" + std::to_string(index));
    }
    std::vector<phalanx_metadata_entry> entries;
    for (const auto& name : names) {
        entries.push_back({name.c_str(), nullptr, 0});
    }

    CHECK(submit_entries(c_surface, entries) == PHALANX_SUBMIT_REFUSED);
    CHECK(submit_entries(c_surface, std::span{entries}.first(16)) == PHALANX_SUBMIT_ACCEPTED);
    instance.stop();

    REQUIRE(observed.reads.size() == 1);
    REQUIRE(observed.reads[0].entries.size() == 16);
}

TEST_CASE("entry names and values count toward the payload limit", "[instance]") {
    phalanx::instance instance{phalanx::instance_options{.payload_limit = 10}};
    counter observed;
    const auto& c_surface = connect_c(instance);
    require_registered(phalanx::module_surface{c_surface}, observed.on("/a"));
    const phalanx_payload payload{"ab", 2, "cd"};
    const phalanx_metadata_entry first{"k", "v", 1};
    const std::array exact{first, phalanx_metadata_entry{"abc", "12345", 5}};
    const std::array value_over{first, phalanx_metadata_entry{"abc", "123456", 6}};
    const std::array name_over{first, phalanx_metadata_entry{"abcdefghi", nullptr, 0}};

    // With no payload, the entries may fill the whole limit.
    CHECK(submit_entries(c_surface, exact) == PHALANX_SUBMIT_ACCEPTED);
    CHECK(submit_entries(c_surface, value_over) == PHALANX_SUBMIT_REFUSED);
    CHECK(submit_entries(c_surface, name_over) == PHALANX_SUBMIT_REFUSED);
    // A payload and its format leave 6 bytes.
    CHECK(submit_entry(c_surface, {"k", "12345", 5}, &payload) == PHALANX_SUBMIT_ACCEPTED);
    CHECK(submit_entry(c_surface, {"k", "123456", 6}, &payload) == PHALANX_SUBMIT_REFUSED);
    CHECK(submit_entry(c_surface, {"abcdef", nullptr, 0}, &payload) == PHALANX_SUBMIT_ACCEPTED);
    CHECK(submit_entry(c_surface, {"abcdefg", nullptr, 0}, &payload) == PHALANX_SUBMIT_REFUSED);
    instance.stop();

    REQUIRE(observed.runs == 3);
}

TEST_CASE("a limit of 0 accepts no entry", "[instance]") {
    phalanx::instance instance{phalanx::instance_options{.payload_limit = 0}};
    const auto& c_surface = connect_c(instance);

    REQUIRE(submit_entry(c_surface, {"k", nullptr, 0}) == PHALANX_SUBMIT_REFUSED);
    REQUIRE(submit_entries(c_surface, {}) == PHALANX_SUBMIT_ACCEPTED);
}

TEST_CASE("null entries, names or data are refused unless they are empty", "[instance]") {
    phalanx::instance instance;
    reader observed;
    const auto& c_surface = connect_c(instance);
    require_registered(phalanx::module_surface{c_surface}, observed.on("/a"));
    const phalanx_command_decl no_entries{"/a", nullptr, 1};
    const phalanx_metadata_entry unused{nullptr, nullptr, 1};
    const phalanx_command_decl none_counted{"/a", &unused, 0};

    CHECK(c_surface.submit(c_surface.module, &no_entries, nullptr) == PHALANX_SUBMIT_REFUSED);
    CHECK(submit_entry(c_surface, {nullptr, "x", 1}) == PHALANX_SUBMIT_REFUSED);
    CHECK(submit_entry(c_surface, {"caller", nullptr, 1}) == PHALANX_SUBMIT_REFUSED);
    CHECK(c_surface.submit(c_surface.module, &none_counted, nullptr) == PHALANX_SUBMIT_ACCEPTED);
    CHECK(submit_entry(c_surface, {"caller", nullptr, 0}) == PHALANX_SUBMIT_ACCEPTED);
    instance.stop();

    REQUIRE(observed.reads.size() == 2);
    REQUIRE(observed.reads[0].entries.empty());
    REQUIRE(observed.reads[1].entries.size() == 1);
    REQUIRE(observed.reads[1].entries[0].data.empty());
    REQUIRE(observed.reads[1].entries[0].data_non_null);
}

TEST_CASE("every observer reads the entries as submitted, in the same order", "[instance]") {
    phalanx::instance instance;
    reader observed;
    const auto& c_surface = connect_c(instance);
    const phalanx::module_surface surface{c_surface};
    for (const auto stage : {PHALANX_STAGE_GATE, PHALANX_STAGE_PREPARE, PHALANX_STAGE_HANDLE,
                             PHALANX_STAGE_CONCLUDE}) {
        require_registered(surface, observed.on("/a", stage));
    }
    const std::array bytes{std::byte{0x01}, std::byte{0x00}, std::byte{0xff}};
    const std::array entries{phalanx_metadata_entry{"zulu", bytes.data(), bytes.size()},
                             phalanx_metadata_entry{"Caller.Name_1-~", "player", 6},
                             phalanx_metadata_entry{"alpha", "", 0}};

    REQUIRE(submit_entries(c_surface, entries) == PHALANX_SUBMIT_ACCEPTED);
    instance.stop();

    REQUIRE(observed.reads.size() == 4);
    for (const auto& read : observed.reads) {
        REQUIRE(read.entries.size() == 3);
        REQUIRE(read.entries[0].name == "zulu");
        REQUIRE(read.entries[0].data == std::vector<std::byte>(bytes.begin(), bytes.end()));
        REQUIRE(read.entries[1].name == "Caller.Name_1-~");
        REQUIRE(read.entries[1].data == bytes_of("player"));
        REQUIRE(read.entries[2].name == "alpha");
        REQUIRE(read.entries[2].data.empty());
        REQUIRE(read.entries[2].data_non_null);
    }
}

TEST_CASE("each command's observers read that command's own entries", "[instance]") {
    phalanx::instance instance;
    reader observed;
    const auto& c_surface = connect_c(instance);
    require_registered(phalanx::module_surface{c_surface}, observed.on("/a"));

    REQUIRE(submit_entry(c_surface, {"caller", "one", 3}) == PHALANX_SUBMIT_ACCEPTED);
    REQUIRE(submit_entries(c_surface, {}) == PHALANX_SUBMIT_ACCEPTED);
    REQUIRE(submit_entry(c_surface, {"caller", "two", 3}) == PHALANX_SUBMIT_ACCEPTED);
    instance.stop();

    REQUIRE(observed.reads.size() == 3);
    REQUIRE(observed.reads[0].entries.size() == 1);
    REQUIRE(observed.reads[0].entries[0].data == bytes_of("one"));
    REQUIRE(observed.reads[1].entries.empty());
    REQUIRE(observed.reads[2].entries.size() == 1);
    REQUIRE(observed.reads[2].entries[0].data == bytes_of("two"));
}

TEST_CASE("entries named id and submitter leave what the framework stamps alone", "[instance]") {
    phalanx::instance instance;
    reader observed;
    const auto& c_surface = connect_c(instance);
    require_registered(phalanx::module_surface{c_surface}, observed.on("/a"));
    const std::array entries{phalanx_metadata_entry{"id", "99", 2},
                             phalanx_metadata_entry{"submitter", "acme:other", 10}};

    REQUIRE(submit_entries(c_surface, {}) == PHALANX_SUBMIT_ACCEPTED);
    REQUIRE(submit_entries(c_surface, entries) == PHALANX_SUBMIT_ACCEPTED);
    instance.stop();

    REQUIRE(observed.reads.size() == 2);
    REQUIRE(observed.reads[1].entries.size() == 2);
    REQUIRE(observed.reads[1].submitter == "example:c-module");
    REQUIRE(observed.reads[1].id != 0);
    REQUIRE(observed.reads[1].id != observed.reads[0].id);
}

// The pointer is one past the only entry, so the sanitizer builds catch any
// entry read before the count is checked.
TEST_CASE("a count over the limit is refused before any entry is read", "[instance]") {
    phalanx::instance instance;
    const auto& c_surface = connect_c(instance);
    const auto entry =
        std::make_unique<phalanx_metadata_entry>(phalanx_metadata_entry{"caller", "x", 1});
    const phalanx_command_decl command{"/a", entry.get() + 1,
                                       std::numeric_limits<std::size_t>::max()};

    REQUIRE(c_surface.submit(c_surface.module, &command, nullptr) == PHALANX_SUBMIT_REFUSED);
}

// Like a format tag over the limit: each name lives on the heap with no
// terminator, one byte longer than the room left for it, and each value claims
// far more than its buffer, so the sanitizer builds catch any read too far.
TEST_CASE("entries over the limit are read no further than one byte past it", "[instance]") {
    constexpr std::size_t limit = 8;
    phalanx::instance instance{phalanx::instance_options{.payload_limit = limit}};
    counter observed;
    const auto& c_surface = connect_c(instance);
    require_registered(phalanx::module_surface{c_surface}, observed.on("/a"));
    const auto name_alone = std::make_unique<char[]>(limit + 1);
    std::fill_n(name_alone.get(), limit + 1, 'x');
    const auto later_name = std::make_unique<char[]>(limit - 3 + 1);
    std::fill_n(later_name.get(), limit - 3 + 1, 'x');

    CHECK(submit_entry(c_surface, {name_alone.get(), "", 0}) == PHALANX_SUBMIT_REFUSED);
    CHECK(submit_entries(c_surface, std::array{phalanx_metadata_entry{"k", "ab", 2},
                                               phalanx_metadata_entry{later_name.get(), "", 0}}) ==
          PHALANX_SUBMIT_REFUSED);
    CHECK(submit_entry(c_surface, {"k", "x", std::numeric_limits<std::size_t>::max()}) ==
          PHALANX_SUBMIT_REFUSED);
    instance.stop();

    REQUIRE(observed.runs == 0);
}

// A size far beyond its buffer is the caller's mistake, but the limit is
// checked before any byte is read, so the sanitizer builds see no overread.
TEST_CASE("an oversized payload is refused before its bytes are read", "[instance]") {
    phalanx::instance instance{phalanx::instance_options{.payload_limit = 16}};
    counter observed;
    const auto& c_surface = connect_c(instance);
    require_registered(phalanx::module_surface{c_surface}, observed.on("/a"));
    const char one_byte = 'x';

    REQUIRE(submit_c(c_surface, &one_byte, std::numeric_limits<std::size_t>::max(), nullptr) ==
            PHALANX_SUBMIT_REFUSED);
    REQUIRE(submit_c(c_surface, &one_byte, 17, "text/plain") == PHALANX_SUBMIT_REFUSED);
    instance.stop();

    REQUIRE(observed.runs == 0);
}

TEST_CASE("a limit of SIZE_MAX accepts a payload with a format tag", "[instance]") {
    phalanx::instance instance{
        phalanx::instance_options{.payload_limit = std::numeric_limits<std::size_t>::max()}};
    reader observed;
    const auto& c_surface = connect_c(instance);
    require_registered(phalanx::module_surface{c_surface}, observed.on("/a"));

    REQUIRE(submit_c(c_surface, nullptr, 0, "text/plain") == PHALANX_SUBMIT_ACCEPTED);
    REQUIRE(submit_c(c_surface, "ab", 2, "text/plain") == PHALANX_SUBMIT_ACCEPTED);
    instance.stop();

    REQUIRE(observed.reads.size() == 2);
}

// A format tag with no terminator breaks the C string contract, but the
// framework reads it no further than one byte past the limit. The tag lives on
// the heap, exactly that long, so the sanitizer builds catch any read past it.
TEST_CASE("a format tag over the limit is read no further than one byte past it", "[instance]") {
    constexpr std::size_t limit = 8;
    phalanx::instance instance{phalanx::instance_options{.payload_limit = limit}};
    counter observed;
    const auto& c_surface = connect_c(instance);
    require_registered(phalanx::module_surface{c_surface}, observed.on("/a"));
    const auto tag_alone = std::make_unique<char[]>(limit + 1);
    std::fill_n(tag_alone.get(), limit + 1, 'x');
    const auto tag_after_data = std::make_unique<char[]>(limit - 3 + 1);
    std::fill_n(tag_after_data.get(), limit - 3 + 1, 'x');

    REQUIRE(submit_c(c_surface, nullptr, 0, tag_alone.get()) == PHALANX_SUBMIT_REFUSED);
    REQUIRE(submit_c(c_surface, "abc", 3, tag_after_data.get()) == PHALANX_SUBMIT_REFUSED);
    instance.stop();

    REQUIRE(observed.runs == 0);
}

TEST_CASE("a format tag at its own bound is accepted and one byte over is refused", "[instance]") {
    // The largest payload limit, so only the tag's own bound can refuse it.
    phalanx::instance instance{
        phalanx::instance_options{.payload_limit = std::numeric_limits<std::size_t>::max()}};
    reader observed;
    const auto& c_surface = connect_c(instance);
    require_registered(phalanx::module_surface{c_surface}, observed.on("/a"));
    const std::string at_bound(255, 'x');
    const std::string over(256, 'x');

    REQUIRE(submit_c(c_surface, nullptr, 0, over.c_str()) == PHALANX_SUBMIT_REFUSED);
    REQUIRE(submit_c(c_surface, "ab", 2, over.c_str()) == PHALANX_SUBMIT_REFUSED);
    REQUIRE(submit_c(c_surface, nullptr, 0, at_bound.c_str()) == PHALANX_SUBMIT_ACCEPTED);
    REQUIRE(submit_c(c_surface, "ab", 2, at_bound.c_str()) == PHALANX_SUBMIT_ACCEPTED);
    instance.stop();

    REQUIRE(observed.reads.size() == 2);
    REQUIRE(observed.reads[0].format == at_bound);
    REQUIRE(observed.reads[1].format == at_bound);
    REQUIRE(observed.reads[1].payload == bytes_of("ab"));
}

TEST_CASE("a format tag within its own bound still counts toward the payload limit", "[instance]") {
    phalanx::instance instance{phalanx::instance_options{.payload_limit = 256}};
    reader observed;
    const auto& c_surface = connect_c(instance);
    require_registered(phalanx::module_surface{c_surface}, observed.on("/a"));
    const std::string tag(255, 'x');

    REQUIRE(submit_c(c_surface, "ab", 2, tag.c_str()) == PHALANX_SUBMIT_REFUSED);
    REQUIRE(submit_c(c_surface, "a", 1, tag.c_str()) == PHALANX_SUBMIT_ACCEPTED);
    instance.stop();

    REQUIRE(observed.reads.size() == 1);
}

// As above, a tag with no terminator that lives on the heap, exactly one byte
// longer than its own bound, so the sanitizer builds catch any read past it.
TEST_CASE("a format tag over its own bound is read no further than one byte past it",
          "[instance]") {
    phalanx::instance instance;
    counter observed;
    const auto& c_surface = connect_c(instance);
    require_registered(phalanx::module_surface{c_surface}, observed.on("/a"));
    const auto tag = std::make_unique<char[]>(256);
    std::fill_n(tag.get(), 256, 'x');

    REQUIRE(submit_c(c_surface, nullptr, 0, tag.get()) == PHALANX_SUBMIT_REFUSED);
    REQUIRE(submit_c(c_surface, "abc", 3, tag.get()) == PHALANX_SUBMIT_REFUSED);
    REQUIRE(submit_c(c_surface, "abc", 3, "text/plain") == PHALANX_SUBMIT_ACCEPTED);
    instance.stop();

    REQUIRE(observed.runs == 1);
}

TEST_CASE("a payload with null data and a size over the limit is refused", "[instance]") {
    phalanx::instance instance{phalanx::instance_options{.payload_limit = 4}};
    counter observed;
    const auto& c_surface = connect_c(instance);
    require_registered(phalanx::module_surface{c_surface}, observed.on("/a"));

    REQUIRE(submit_c(c_surface, nullptr, 5, nullptr) == PHALANX_SUBMIT_REFUSED);
    instance.stop();

    REQUIRE(observed.runs == 0);
}

TEST_CASE("each instance has the limit it was created with", "[instance]") {
    phalanx::instance smaller{phalanx::instance_options{.payload_limit = 2}};
    phalanx::instance larger{phalanx::instance_options{.payload_limit = 3}};
    const auto three_bytes = bytes_of("abc");

    REQUIRE(connect(smaller).submit("/a", three_bytes) == phalanx::submit_result::refused);
    REQUIRE(connect(larger).submit("/a", three_bytes) == phalanx::submit_result::accepted);
}

TEST_CASE("after a refused payload the module's next command is accepted", "[instance]") {
    phalanx::instance instance{phalanx::instance_options{.payload_limit = 2}};
    reader observed;
    const auto surface = connect(instance);
    require_registered(surface, observed.on("/a"));

    REQUIRE(surface.submit("/a", bytes_of("abc")) == phalanx::submit_result::refused);
    REQUIRE(surface.submit("/a", bytes_of("ab")) == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(observed.reads.size() == 1);
    REQUIRE(observed.reads[0].payload == bytes_of("ab"));
}

TEST_CASE("an instance created without options has a 20 MiB limit", "[instance]") {
    STATIC_REQUIRE(phalanx::default_payload_limit == 20'971'520);
    phalanx::instance instance;
    counter observed;
    const auto surface = connect(instance);
    require_registered(surface, observed.on("/a"));
    const std::vector<std::byte> over(phalanx::default_payload_limit + 1);
    const std::span<const std::byte> bytes{over};

    REQUIRE(surface.submit("/a", bytes) == phalanx::submit_result::refused);
    REQUIRE(surface.submit("/a", bytes.first(phalanx::default_payload_limit)) ==
            phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(observed.runs == 1);
}

namespace {

// An observer that holds the worker until the test releases it, so the test
// can act between submitting a command and its observers running.
struct gate {
    std::binary_semaphore open{0};

    static void wait(const phalanx_command_surface* /*command*/, void* self) {
        static_cast<gate*>(self)->open.acquire();
    }
};

} // namespace

TEST_CASE("the framework copies the payload, so the submitter may free its buffer at once",
          "[instance]") {
    phalanx::instance instance;
    gate held;
    reader observed;
    const auto surface = connect(instance);
    require_registered(
        surface, {"/hold", PHALANX_STAGE_HANDLE, &gate::wait, &held, nullptr, nullptr, nullptr});
    require_registered(surface, observed.on("/a"));
    REQUIRE(surface.submit("/hold") == phalanx::submit_result::accepted);

    auto buffer = std::make_unique<std::string>("original");
    const auto bytes = std::as_bytes(std::span{buffer->data(), buffer->size()});
    // CHECK, not REQUIRE, until the gate opens: a REQUIRE failing here would
    // leave the worker waiting on the gate and the test hung.
    CHECK(surface.submit("/a", bytes, buffer->c_str()) == phalanx::submit_result::accepted);
    buffer->assign("changed!");
    buffer.reset();
    held.open.release();
    instance.stop();

    REQUIRE(observed.reads.size() == 1);
    REQUIRE(observed.reads[0].payload == bytes_of("original"));
    REQUIRE(observed.reads[0].format == "original");
}

TEST_CASE("the framework copies the entries, so the submitter may free them at once",
          "[instance]") {
    phalanx::instance instance;
    gate held;
    reader observed;
    const auto& c_surface = connect_c(instance);
    const phalanx::module_surface surface{c_surface};
    require_registered(
        surface, {"/hold", PHALANX_STAGE_HANDLE, &gate::wait, &held, nullptr, nullptr, nullptr});
    require_registered(surface, observed.on("/a"));
    REQUIRE(surface.submit("/hold") == phalanx::submit_result::accepted);

    auto name = std::make_unique<std::string>("caller");
    auto value = std::make_unique<std::string>("original");
    auto entry = std::make_unique<phalanx_metadata_entry>(
        phalanx_metadata_entry{name->c_str(), value->data(), value->size()});
    // CHECK until the gate opens, as above.
    CHECK(submit_entry(c_surface, *entry) == PHALANX_SUBMIT_ACCEPTED);
    name->assign("change");
    value->assign("changed!");
    *entry = {"other", "", 0};
    name.reset();
    value.reset();
    entry.reset();
    held.open.release();
    instance.stop();

    REQUIRE(observed.reads.size() == 1);
    REQUIRE(observed.reads[0].entries.size() == 1);
    REQUIRE(observed.reads[0].entries[0].name == "caller");
    REQUIRE(observed.reads[0].entries[0].data == bytes_of("original"));
}

TEST_CASE("a format of \"\" reads as no format, whatever the payload", "[instance]") {
    phalanx::instance instance;
    reader observed;
    const auto surface = connect(instance);
    require_registered(surface, observed.on("/a"));

    REQUIRE(surface.submit("/a", bytes_of("data"), "") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(observed.reads.size() == 1);
    REQUIRE(observed.reads[0].payload == bytes_of("data"));
    REQUIRE(observed.reads[0].format.empty());
}

TEST_CASE("a command to a malformed path is refused", "[instance]") {
    const char* const path = GENERATE(from_range(malformed_paths));
    phalanx::instance instance;
    counter observed;
    const auto surface = connect(instance);
    require_registered(surface, observed.on("/"));

    REQUIRE(surface.submit(path) == phalanx::submit_result::refused);
    instance.stop();

    REQUIRE(observed.runs == 0);
}

TEST_CASE("a command with a null path is refused", "[instance]") {
    phalanx::instance instance;
    counter observed;
    const auto& c_surface = connect_c(instance);
    require_registered(phalanx::module_surface{c_surface}, observed.on("/"));
    const phalanx_command_decl command{nullptr, nullptr, 0};

    REQUIRE(c_surface.submit(c_surface.module, &command, nullptr) == PHALANX_SUBMIT_REFUSED);
    instance.stop();

    REQUIRE(observed.runs == 0);
}

TEST_CASE("a well-formed path is accepted byte for byte", "[instance]") {
    phalanx::instance instance;
    counter observed;
    const auto surface = connect(instance);
    require_registered(surface, observed.on("/chat"));

    for (const char* const path : {"/", "/a", "/Chat", "/a-b_c.d~e", "/chat/.."}) {
        REQUIRE(surface.submit(path) == phalanx::submit_result::accepted);
    }
    instance.stop();

    // Only /chat/.. reaches /chat: case matters and ".." is not interpreted.
    REQUIRE(observed.runs == 1);
}

TEST_CASE("an observer on a malformed path is refused and never runs", "[instance]") {
    const char* const path = GENERATE(from_range(malformed_paths));
    phalanx::instance instance;
    counter observed;
    const auto surface = connect(instance);

    REQUIRE(surface.observe(observed.on(path)) == phalanx::register_result::refused);
    for (const char* const submitted : {"/", "/chat", "/chat/say"}) {
        REQUIRE(surface.submit(submitted) == phalanx::submit_result::accepted);
    }
    instance.stop();

    REQUIRE(observed.runs == 0);
}

TEST_CASE("an observer with a null path is refused", "[instance]") {
    phalanx::instance instance;
    counter observed;
    const auto& c_surface = connect_c(instance);
    const auto declared = observed.on(nullptr);

    REQUIRE(c_surface.register_observer(c_surface.module, &declared) == PHALANX_REGISTER_REFUSED);
    REQUIRE(phalanx::module_surface{c_surface}.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(observed.runs == 0);
}

TEST_CASE("an observer with a null declaration is refused", "[instance]") {
    phalanx::instance instance;
    counter observed;
    const auto& c_surface = connect_c(instance);
    require_registered(phalanx::module_surface{c_surface}, observed.on("/a"));

    REQUIRE(c_surface.register_observer(c_surface.module, nullptr) == PHALANX_REGISTER_REFUSED);
    REQUIRE(phalanx::module_surface{c_surface}.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(observed.runs == 1);
}

TEST_CASE("an observer with a null function is refused", "[instance]") {
    phalanx::instance instance;
    counter observed;
    counter refused;
    const auto surface = connect(instance);
    require_registered(surface, observed.on("/a"));
    auto declared = refused.on("/a");
    declared.run = nullptr;

    REQUIRE(surface.observe(declared) == phalanx::register_result::refused);
    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(observed.runs == 1);
    REQUIRE(refused.runs == 0);
}

TEST_CASE("an observer registered with a null module handle is refused and never runs",
          "[instance]") {
    phalanx::instance instance;
    counter observed;
    counter refused;
    const auto& c_surface = connect_c(instance);
    require_registered(phalanx::module_surface{c_surface}, observed.on("/a"));
    const auto declared = refused.on("/a");

    REQUIRE(c_surface.register_observer(nullptr, &declared) == PHALANX_REGISTER_REFUSED);
    REQUIRE(c_surface.register_observer(nullptr, nullptr) == PHALANX_REGISTER_REFUSED);
    REQUIRE(phalanx::module_surface{c_surface}.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(observed.runs == 1);
    REQUIRE(refused.runs == 0);
}

TEST_CASE("an observer on a well-formed path is accepted", "[instance]") {
    const char* const path = GENERATE("/", "/a", "/chat/..", "/a-b_c.d~e");
    phalanx::instance instance;
    counter observed;
    const auto surface = connect(instance);

    REQUIRE(surface.observe(observed.on(path)) == phalanx::register_result::accepted);
}

TEST_CASE("an observer in a stage outside phalanx_stage is refused and never runs", "[instance]") {
    // Just outside the stages on either side, and the extremes, written from the
    // stages themselves so they stay outside if the stages change.
    const int stage =
        GENERATE(PHALANX_STAGE_CONCLUDE + 1, PHALANX_STAGE_CONCLUDE + 2, PHALANX_STAGE_GATE - 1,
                 std::numeric_limits<int>::max(), std::numeric_limits<int>::min());
    phalanx::instance instance;
    counter refused;
    const auto& c_surface = connect_c(instance);

    REQUIRE(phalanx_test_observe_in_stage(&c_surface, "/", stage, &counter::count, &refused) ==
            PHALANX_REGISTER_REFUSED);
    REQUIRE(phalanx::module_surface{c_surface}.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(refused.runs == 0);
}

TEST_CASE("an observer in each stage is accepted and runs", "[instance]") {
    const auto stage = GENERATE(PHALANX_STAGE_GATE, PHALANX_STAGE_PREPARE, PHALANX_STAGE_HANDLE,
                                PHALANX_STAGE_CONCLUDE);
    phalanx::instance instance;
    counter observed;
    const auto& c_surface = connect_c(instance);

    REQUIRE(phalanx_test_observe_in_stage(&c_surface, "/", stage, &counter::count, &observed) ==
            PHALANX_REGISTER_ACCEPTED);
    REQUIRE(phalanx::module_surface{c_surface}.submit("/a") == phalanx::submit_result::accepted);
    instance.stop();

    REQUIRE(observed.runs == 1);
}
