#include <phalanx/command.hpp>
#include <phalanx/instance.hpp>
#include <phalanx/module.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <vector>

extern "C" phalanx_register_result
phalanx_test_observe_in_stage(const phalanx_module_surface* surface, const char* path, int stage,
                              phalanx_observer_fn run, void* user_data);

namespace {

// A module that counts how often its Handle observer on one path runs. It
// reaches the framework only through the module surface it is given.
struct counting_module {
    std::atomic<int> runs{0};

    static void count(const phalanx_command_surface* /*command*/, void* self) {
        ++static_cast<counting_module*>(self)->runs;
    }

    phalanx::register_result start(phalanx::module_surface surface, const char* path) {
        return surface.observe(
            {path, PHALANX_STAGE_HANDLE, &count, this, nullptr, nullptr, nullptr});
    }
};

// A module that records a label for each of its observers as it runs, so a
// test can see the order they ran in. Each observer is named by its label,
// unless it is only labelled. Each observer gets its own entry, kept in a
// deque so the address handed over as user data never moves.
struct recording_module {
    struct observed {
        recording_module* owner;
        std::string path;
        std::string label;
    };

    std::deque<observed> observers;
    std::vector<std::string> order;

    static void record(const phalanx_command_surface* /*command*/, void* entry) {
        const auto& ran = *static_cast<observed*>(entry);
        ran.owner->order.push_back(ran.label);
    }

    // An observer that records `label` and is named `name`, or has no name if
    // it is null.
    void named(phalanx::module_surface surface, const char* path, phalanx_stage stage,
               const char* label, const char* name, const char* run_before = nullptr,
               const char* run_after = nullptr) {
        auto& entry = observers.emplace_back(observed{this, path, label});
        REQUIRE(surface.observe({entry.path.c_str(), stage, &record, &entry, name, run_before,
                                 run_after}) == phalanx::register_result::accepted);
    }

    void observe(phalanx::module_surface surface, const char* path, phalanx_stage stage,
                 const char* label, const char* run_before = nullptr,
                 const char* run_after = nullptr) {
        named(surface, path, stage, label, label, run_before, run_after);
    }

    // An observer with no name, for a label that is not a valid name, such as
    // one with a space or a '/'.
    void labelled(phalanx::module_surface surface, const char* path, phalanx_stage stage,
                  const char* label) {
        named(surface, path, stage, label, nullptr);
    }

    // A Handle observer with no name, labelled with its path.
    void observe(phalanx::module_surface surface, const char* path) {
        labelled(surface, path, PHALANX_STAGE_HANDLE, path);
    }
};

// A module whose Handle observer keeps a copy of the payload and format it
// reads, since the view it is given lasts only for the call.
struct reading_module {
    std::vector<std::byte> payload;
    std::string format;

    static void read(const phalanx_command_surface* command, void* self) {
        const phalanx::command_surface surface{*command};
        auto& module = *static_cast<reading_module*>(self);
        module.payload.assign(surface.payload().begin(), surface.payload().end());
        module.format = surface.format();
    }

    void start(phalanx::module_surface surface, const char* path) {
        REQUIRE(surface.observe({path, PHALANX_STAGE_HANDLE, &read, this, nullptr, nullptr,
                                 nullptr}) == phalanx::register_result::accepted);
    }
};

// A module whose Handle observer keeps the id and the submitter of each command
// it handles.
struct auditing_module {
    struct stamped {
        std::uint64_t id;
        std::string submitter;
    };

    std::vector<stamped> commands;

    static void audit(const phalanx_command_surface* command, void* self) {
        const phalanx::command_surface surface{*command};
        static_cast<auditing_module*>(self)->commands.push_back(
            {surface.id(), std::string{surface.submitter()}});
    }

    void start(phalanx::module_surface surface, const char* path) {
        REQUIRE(surface.observe({path, PHALANX_STAGE_HANDLE, &audit, this, nullptr, nullptr,
                                 nullptr}) == phalanx::register_result::accepted);
    }
};

// A module with an observer on one path in each stage, which keeps what it
// reads of the metadata entries "caller" and "trace".
struct entry_reading_module {
    using value = std::optional<std::vector<std::byte>>;
    struct read {
        value caller;
        value trace;
    };
    struct staged {
        phalanx_stage stage;
        std::vector<read> reads{};
    };

    std::array<staged, 4> stages{{{PHALANX_STAGE_GATE},
                                  {PHALANX_STAGE_PREPARE},
                                  {PHALANX_STAGE_HANDLE},
                                  {PHALANX_STAGE_CONCLUDE}}};

    static value copied(std::optional<std::span<const std::byte>> entry) {
        return entry ? value{std::in_place, entry->begin(), entry->end()} : std::nullopt;
    }

    static void keep(const phalanx_command_surface* command, void* self) {
        const phalanx::command_surface surface{*command};
        static_cast<staged*>(self)->reads.push_back(
            {copied(surface.metadata_entry("caller")), copied(surface.metadata_entry("trace"))});
    }

    void start(phalanx::module_surface surface, const char* path) {
        for (auto& observer : stages) {
            REQUIRE(surface.observe({path, observer.stage, &keep, &observer, nullptr, nullptr,
                                     nullptr}) == phalanx::register_result::accepted);
        }
    }
};

phalanx::module_surface connect(phalanx::instance& instance, const char* name = "counter") {
    const auto connection = instance.connect(phalanx::make_module_info("Example", name, "1.0.0"));
    REQUIRE(connection.result == phalanx::connect_result::accepted);
    return phalanx::module_surface{*connection.surface};
}

// Connects a module and keeps its C module surface, for scenarios that pass
// what only a C module can: the C++ wrapper never passes a null declaration.
const phalanx_module_surface& connect_c(phalanx::instance& instance) {
    const auto connection =
        instance.connect(phalanx::make_module_info("Example", "c-module", "1.0.0"));
    REQUIRE(connection.result == phalanx::connect_result::accepted);
    return *connection.surface;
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

        // The later command for /a shows the unmatched one did not stop the
        // instance.
        WHEN("a command for /b is submitted, then a command for /a") {
            const auto unmatched = surface.submit("/b");
            REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
            instance.stop();

            THEN("the command for /b is accepted") {
                REQUIRE(unmatched == phalanx::submit_result::accepted);
            }
            THEN("the observer runs only for the command for /a") { REQUIRE(module.runs == 1); }
        }
    }
}

SCENARIO("ancestors run before descendants within a stage") {
    GIVEN("Handle observers on /chat/say and on /chat, the deeper one registered first") {
        recording_module module; // Before the instance, so it outlives the worker.
        phalanx::instance instance;
        const auto surface = connect(instance);
        module.observe(surface, "/chat/say");
        module.observe(surface, "/chat");

        WHEN("a command for /chat/say is submitted") {
            REQUIRE(surface.submit("/chat/say") == phalanx::submit_result::accepted);
            instance.stop();

            THEN("the /chat observer runs before the /chat/say observer") {
                REQUIRE(module.order == std::vector<std::string>{"/chat", "/chat/say"});
            }
        }
    }
}

SCENARIO("observers run stage by stage") {
    GIVEN("an observer on /a in each stage, registered Conclude, Handle, Prepare, Gate") {
        recording_module module; // Before the instance, so it outlives the worker.
        phalanx::instance instance;
        const auto surface = connect(instance);
        module.observe(surface, "/a", PHALANX_STAGE_CONCLUDE, "Conclude");
        module.observe(surface, "/a", PHALANX_STAGE_HANDLE, "Handle");
        module.observe(surface, "/a", PHALANX_STAGE_PREPARE, "Prepare");
        module.observe(surface, "/a", PHALANX_STAGE_GATE, "Gate");

        WHEN("a command for /a is submitted") {
            REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
            instance.stop();

            THEN("they run Gate, Prepare, Handle, Conclude") {
                REQUIRE(module.order ==
                        std::vector<std::string>{"Gate", "Prepare", "Handle", "Conclude"});
            }
        }
    }
}

SCENARIO("stage order outranks path depth") {
    GIVEN("a Handle observer on /chat, then a Gate observer on /chat/say") {
        recording_module module; // Before the instance, so it outlives the worker.
        phalanx::instance instance;
        const auto surface = connect(instance);
        module.labelled(surface, "/chat", PHALANX_STAGE_HANDLE, "Handle /chat");
        module.labelled(surface, "/chat/say", PHALANX_STAGE_GATE, "Gate /chat/say");

        WHEN("a command for /chat/say is submitted") {
            REQUIRE(surface.submit("/chat/say") == phalanx::submit_result::accepted);
            instance.stop();

            THEN("the Gate observer on /chat/say runs before the Handle observer on /chat") {
                REQUIRE(module.order == std::vector<std::string>{"Gate /chat/say", "Handle /chat"});
            }
        }
    }
}

SCENARIO("an observer declared to run before another runs first") {
    GIVEN("Handle observers B and A on /a, registered B first, A declared to run before B") {
        recording_module module; // Before the instance, so it outlives the worker.
        phalanx::instance instance;
        const auto surface = connect(instance);
        module.observe(surface, "/a", PHALANX_STAGE_HANDLE, "B");
        module.observe(surface, "/a", PHALANX_STAGE_HANDLE, "A", "B");

        WHEN("a command for /a is submitted") {
            REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
            instance.stop();

            THEN("A runs before B") { REQUIRE(module.order == std::vector<std::string>{"A", "B"}); }
        }
    }
}

SCENARIO("an observer declared to run after another runs later") {
    GIVEN("Handle observers A and B on /a, registered A first, A declared to run after B") {
        recording_module module; // Before the instance, so it outlives the worker.
        phalanx::instance instance;
        const auto surface = connect(instance);
        module.observe(surface, "/a", PHALANX_STAGE_HANDLE, "A", nullptr, "B");
        module.observe(surface, "/a", PHALANX_STAGE_HANDLE, "B");

        WHEN("a command for /a is submitted") {
            REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
            instance.stop();

            THEN("B runs before A") { REQUIRE(module.order == std::vector<std::string>{"B", "A"}); }
        }
    }
}

SCENARIO("an observer reads the payload and its format tag unchanged") {
    GIVEN("an instance with a module whose Handle observer reads the command on /a") {
        phalanx::instance instance;
        reading_module module;
        const auto surface = connect(instance);
        module.start(surface, "/a");

        WHEN("a command for /a is submitted with binary bytes and a format tag") {
            // A 0 byte and a byte above 0x7f, so nothing treats it as text.
            const std::array submitted{std::byte{0x01}, std::byte{0x00}, std::byte{0xff},
                                       std::byte{0x7f}};
            REQUIRE(surface.submit("/a", submitted, "application/octet-stream") ==
                    phalanx::submit_result::accepted);
            instance.stop();

            THEN("the observer sees exactly those bytes") {
                REQUIRE(module.payload ==
                        std::vector<std::byte>(submitted.begin(), submitted.end()));
            }
            THEN("the observer sees the format tag") {
                REQUIRE(module.format == "application/octet-stream");
            }
        }
    }
}

SCENARIO("an observer reads a command's id and the module that submitted it") {
    GIVEN("an instance with a module that observes /a, and two modules that submit to it") {
        phalanx::instance instance;
        auditing_module audit;
        audit.start(connect(instance, "audit"), "/a");
        const auto chat = connect(instance, "chat");
        const auto clock = connect(instance, "clock");

        WHEN("each of the two submits a command") {
            REQUIRE(chat.submit("/a") == phalanx::submit_result::accepted);
            REQUIRE(clock.submit("/a") == phalanx::submit_result::accepted);
            instance.stop();

            THEN("the commands carry different ids") {
                REQUIRE(audit.commands.size() == 2);
                REQUIRE(audit.commands[0].id != audit.commands[1].id);
            }
            THEN("each names the module that submitted it, by provider and name") {
                REQUIRE(audit.commands.size() == 2);
                REQUIRE(audit.commands[0].submitter == "example:chat");
                REQUIRE(audit.commands[1].submitter == "example:clock");
            }
        }
    }
}

SCENARIO("an observer in each stage reads the metadata entries the submitter set") {
    GIVEN("an instance with a module that observes /a in every stage, and one that submits to it") {
        phalanx::instance instance;
        entry_reading_module observing;
        observing.start(connect(instance, "observing"), "/a");
        const auto gateway = connect(instance, "gateway");

        WHEN("a command is submitted with two entries beside its payload") {
            const std::string_view caller{"player-42"};
            const std::array trace{std::byte{0x01}, std::byte{0x00}, std::byte{0xff}};
            const std::array entries{phalanx_metadata_entry{"caller", caller.data(), caller.size()},
                                     phalanx_metadata_entry{"trace", trace.data(), trace.size()}};
            REQUIRE(gateway.submit("/a", std::as_bytes(std::span{caller}), "text/plain", entries) ==
                    phalanx::submit_result::accepted);
            instance.stop();

            THEN("the observer in each stage reads both, byte for byte") {
                const auto caller_bytes = std::as_bytes(std::span{caller});
                for (const auto& observer : observing.stages) {
                    CAPTURE(observer.stage);
                    REQUIRE(observer.reads.size() == 1);
                    REQUIRE(observer.reads[0].caller ==
                            std::vector<std::byte>(caller_bytes.begin(), caller_bytes.end()));
                    REQUIRE(observer.reads[0].trace ==
                            std::vector<std::byte>(trace.begin(), trace.end()));
                }
            }
        }
    }
}

SCENARIO("a command whose metadata entries are malformed or too large is refused") {
    GIVEN("an instance created with a payload limit of 32 bytes, with a module that observes /a") {
        phalanx::instance instance{phalanx::instance_options{.payload_limit = 32}};
        counting_module module;
        const auto surface = connect(instance);
        REQUIRE(module.start(surface, "/a") == phalanx::register_result::accepted);
        const auto submit = [&](std::span<const phalanx_metadata_entry> entries) {
            const auto result = surface.submit("/a", {}, nullptr, entries);
            instance.stop();
            return result;
        };

        WHEN("a command is submitted with an entry whose name has a space") {
            const auto result = submit(std::array{phalanx_metadata_entry{"the caller", "x", 1}});

            THEN("it is refused") { REQUIRE(result == phalanx::submit_result::refused); }
            THEN("the observer never runs") { REQUIRE(module.runs == 0); }
        }
        WHEN("a command is submitted with two entries whose names differ only in case") {
            const auto result = submit(std::array{phalanx_metadata_entry{"caller", "x", 1},
                                                  phalanx_metadata_entry{"Caller", "y", 1}});

            THEN("it is refused") { REQUIRE(result == phalanx::submit_result::refused); }
            THEN("the observer never runs") { REQUIRE(module.runs == 0); }
        }
        WHEN("a command is submitted with an entry of 33 bytes, its name included") {
            const std::string value(27, 'x');
            const auto result =
                submit(std::array{phalanx_metadata_entry{"caller", value.data(), value.size()}});

            THEN("it is refused") { REQUIRE(result == phalanx::submit_result::refused); }
            THEN("the observer never runs") { REQUIRE(module.runs == 0); }
        }
        WHEN("a command is submitted with an entry of 32 bytes, its name included") {
            const std::string value(26, 'x');
            const auto result =
                submit(std::array{phalanx_metadata_entry{"caller", value.data(), value.size()}});

            THEN("it is accepted") { REQUIRE(result == phalanx::submit_result::accepted); }
            THEN("the observer runs") { REQUIRE(module.runs == 1); }
        }
    }
}

SCENARIO("a payload over the size limit is refused") {
    GIVEN("an instance created with a payload limit of 8 bytes, with a module whose Handle "
          "observer reads the command on /a") {
        phalanx::instance instance{phalanx::instance_options{.payload_limit = 8}};
        reading_module module;
        const auto surface = connect(instance);
        module.start(surface, "/a");
        const std::string nine_bytes{"123456789"};
        const auto bytes = std::as_bytes(std::span{nine_bytes});

        WHEN("a command for /a is submitted with 9 bytes and no format tag") {
            const auto result = surface.submit("/a", bytes);
            instance.stop();

            THEN("it is refused") { REQUIRE(result == phalanx::submit_result::refused); }
            THEN("the observer never runs") { REQUIRE(module.payload.empty()); }
        }
        WHEN("a command for /a is submitted with 8 bytes and no format tag") {
            const auto result = surface.submit("/a", bytes.first(8));
            instance.stop();

            THEN("it is accepted") { REQUIRE(result == phalanx::submit_result::accepted); }
            THEN("the observer reads those 8 bytes") {
                REQUIRE(module.payload == std::vector<std::byte>(bytes.begin(), bytes.begin() + 8));
            }
        }
        WHEN("5 bytes are submitted with a 3-byte format tag, 8 bytes in all") {
            const auto result = surface.submit("/a", bytes.first(5), "abc");
            instance.stop();

            THEN("it is accepted") { REQUIRE(result == phalanx::submit_result::accepted); }
            THEN("the observer reads the 5 bytes and the format tag") {
                REQUIRE(module.payload == std::vector<std::byte>(bytes.begin(), bytes.begin() + 5));
                REQUIRE(module.format == "abc");
            }
        }
        WHEN("5 bytes are submitted with a 4-byte format tag, 9 bytes in all") {
            const auto result = surface.submit("/a", bytes.first(5), "abcd");
            instance.stop();

            THEN("it is refused") { REQUIRE(result == phalanx::submit_result::refused); }
            THEN("the observer never runs") { REQUIRE(module.format.empty()); }
        }
    }
}

SCENARIO("a format tag over its own size bound is refused") {
    GIVEN("an instance with room for far larger payloads, with a module whose Handle observer "
          "reads the command on /a") {
        phalanx::instance instance;
        reading_module module;
        const auto surface = connect(instance);
        module.start(surface, "/a");

        WHEN("a command for /a is submitted with a format tag of 256 bytes") {
            const std::string tag(256, 'x');
            const auto result = surface.submit("/a", {}, tag.c_str());
            instance.stop();

            THEN("it is refused") { REQUIRE(result == phalanx::submit_result::refused); }
            THEN("the observer never runs") { REQUIRE(module.format.empty()); }
        }
        WHEN("a command for /a is submitted with a format tag of 255 bytes") {
            const std::string tag(255, 'x');
            const auto result = surface.submit("/a", {}, tag.c_str());
            instance.stop();

            THEN("it is accepted") { REQUIRE(result == phalanx::submit_result::accepted); }
            THEN("the observer reads the whole format tag") { REQUIRE(module.format == tag); }
        }
    }
}

SCENARIO("a command sent to a malformed path is refused") {
    GIVEN("an instance with a module whose Handle observer is on /") {
        phalanx::instance instance;
        counting_module module;
        const auto surface = connect(instance);
        module.start(surface, "/");

        WHEN("commands for /chat/ and chat are submitted") {
            const auto trailing_slash = surface.submit("/chat/");
            const auto no_leading_slash = surface.submit("chat");
            instance.stop();

            THEN("both are refused") {
                REQUIRE(trailing_slash == phalanx::submit_result::refused);
                REQUIRE(no_leading_slash == phalanx::submit_result::refused);
            }
            THEN("the observer never runs") { REQUIRE(module.runs == 0); }
        }
    }
}

SCENARIO("an observer on a malformed path is refused and never runs") {
    // The empty path is the hardest case: before paths were checked, an
    // observer on it covered every path.
    const char* const path = GENERATE("/chat/", "chat", "");
    GIVEN("an instance with a connected module") {
        phalanx::instance instance;
        counting_module module;
        const auto surface = connect(instance);

        WHEN("the module registers a Handle observer on a malformed path") {
            const auto result = module.start(surface, path);

            THEN("registering returns refused") {
                REQUIRE(result == phalanx::register_result::refused);
            }

            AND_WHEN("commands for /chat and /chat/say are submitted") {
                REQUIRE(surface.submit("/chat") == phalanx::submit_result::accepted);
                REQUIRE(surface.submit("/chat/say") == phalanx::submit_result::accepted);
                instance.stop();

                THEN("the observer never runs") { REQUIRE(module.runs == 0); }
            }
        }
    }
}

SCENARIO("registering a null observer declaration is refused") {
    GIVEN("an instance with a C module whose Handle observer is on /a") {
        phalanx::instance instance;
        counting_module module;
        const auto& c_surface = connect_c(instance);
        module.start(phalanx::module_surface{c_surface}, "/a");

        WHEN("the module registers a null declaration") {
            const auto result = c_surface.register_observer(c_surface.module, nullptr);

            THEN("registering returns refused") { REQUIRE(result == PHALANX_REGISTER_REFUSED); }

            AND_WHEN("a command for /a is submitted") {
                REQUIRE(phalanx::module_surface{c_surface}.submit("/a") ==
                        phalanx::submit_result::accepted);
                instance.stop();

                THEN("the instance still processes it") { REQUIRE(module.runs == 1); }
            }
        }
    }
}

SCENARIO("an observer registered without its module handle is refused and never runs") {
    GIVEN("an instance with a C module whose Handle observer is on /a") {
        phalanx::instance instance;
        counting_module module;
        counting_module refused_module;
        const auto& c_surface = connect_c(instance);
        module.start(phalanx::module_surface{c_surface}, "/a");

        WHEN("the module registers an observer on /a with a null module handle") {
            const phalanx_observer_decl declared{"/a",
                                                 PHALANX_STAGE_HANDLE,
                                                 &counting_module::count,
                                                 &refused_module,
                                                 nullptr,
                                                 nullptr,
                                                 nullptr};
            const auto result = c_surface.register_observer(nullptr, &declared);

            THEN("registering returns refused") { REQUIRE(result == PHALANX_REGISTER_REFUSED); }

            AND_WHEN("a command for /a is submitted") {
                REQUIRE(phalanx::module_surface{c_surface}.submit("/a") ==
                        phalanx::submit_result::accepted);
                instance.stop();

                THEN("only the registered observer runs") {
                    REQUIRE(module.runs == 1);
                    REQUIRE(refused_module.runs == 0);
                }
            }
        }
    }
}

SCENARIO("a command submitted without its module handle is refused") {
    GIVEN("an instance with a C module whose Handle observer is on /a") {
        phalanx::instance instance;
        counting_module module;
        const auto& c_surface = connect_c(instance);
        module.start(phalanx::module_surface{c_surface}, "/a");

        WHEN("the module submits a command for /a with a null module handle") {
            const phalanx_command_decl command{"/a", nullptr, 0};
            const auto result = c_surface.submit(nullptr, &command, nullptr);
            instance.stop();

            THEN("submitting returns refused") { REQUIRE(result == PHALANX_SUBMIT_REFUSED); }
            THEN("the observer never runs") { REQUIRE(module.runs == 0); }
        }
    }
}

SCENARIO("an observer with a null function is refused and nothing is called") {
    GIVEN("an instance with a module whose Handle observer is on /a") {
        phalanx::instance instance;
        counting_module module;
        counting_module refused_module;
        const auto surface = connect(instance);
        module.start(surface, "/a");

        WHEN("the module registers an observer on /a with a null function") {
            const auto result = surface.observe(
                {"/a", PHALANX_STAGE_HANDLE, nullptr, &refused_module, nullptr, nullptr, nullptr});

            THEN("registering returns refused") {
                REQUIRE(result == phalanx::register_result::refused);
            }

            AND_WHEN("a command for /a is submitted") {
                REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
                instance.stop();

                THEN("the command is processed and nothing reaches the refused observer") {
                    REQUIRE(module.runs == 1);
                    REQUIRE(refused_module.runs == 0);
                }
            }
        }
    }
}

SCENARIO("an observer with an out-of-range stage is refused and never runs") {
    // Just outside the stages on either side, and the extremes, written from the
    // stages themselves so they stay outside if the stages change.
    const int stage =
        GENERATE(PHALANX_STAGE_CONCLUDE + 1, PHALANX_STAGE_CONCLUDE + 2, PHALANX_STAGE_GATE - 1,
                 std::numeric_limits<int>::max(), std::numeric_limits<int>::min());
    GIVEN("an instance with a C module whose Handle observer is on /a") {
        phalanx::instance instance;
        counting_module module;
        counting_module refused_module;
        const auto& c_surface = connect_c(instance);
        module.start(phalanx::module_surface{c_surface}, "/a");

        WHEN("the module registers an observer on / in a stage that does not exist") {
            const auto result = phalanx_test_observe_in_stage(
                &c_surface, "/", stage, &counting_module::count, &refused_module);

            THEN("registering returns refused") { REQUIRE(result == PHALANX_REGISTER_REFUSED); }

            AND_WHEN("a command for /a is submitted") {
                REQUIRE(phalanx::module_surface{c_surface}.submit("/a") ==
                        phalanx::submit_result::accepted);
                instance.stop();

                THEN("the command is processed and the refused observer never runs") {
                    REQUIRE(module.runs == 1);
                    REQUIRE(refused_module.runs == 0);
                }
            }
        }
    }
}

SCENARIO("an observer whose name contains ':' is refused and never runs") {
    GIVEN("an instance with a module") {
        phalanx::instance instance;
        counting_module module;
        const auto surface = connect(instance);

        WHEN("the module registers an observer on /a named \"chat:say\"") {
            const auto result =
                surface.observe({"/a", PHALANX_STAGE_HANDLE, &counting_module::count, &module,
                                 "chat:say", nullptr, nullptr});

            THEN("the framework refuses it, and a command for /a never reaches it") {
                REQUIRE(result == phalanx::register_result::refused);
                REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
                instance.stop();
                REQUIRE(module.runs == 0);
            }
        }

        WHEN("the module registers an observer that runs after \"chat:log\"") {
            const auto result =
                surface.observe({"/a", PHALANX_STAGE_HANDLE, &counting_module::count, &module,
                                 nullptr, nullptr, "chat:log"});

            THEN("the framework refuses it, because a reference is a bare name or "
                 "provider:module:observer") {
                REQUIRE(result == phalanx::register_result::refused);
                REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
                instance.stop();
                REQUIRE(module.runs == 0);
            }
        }
    }
}

SCENARIO("an observer is reached by its fully qualified name from another module") {
    GIVEN("modules Acme:audit and Example:audit, each with an observer named \"log\" on /a") {
        recording_module recording; // Before the instance, so it outlives the worker.
        phalanx::instance instance;
        const auto connect_as = [&instance](const char* provider, const char* name) {
            const auto connection =
                instance.connect(phalanx::make_module_info(provider, name, "1.0.0"));
            REQUIRE(connection.result == phalanx::connect_result::accepted);
            return phalanx::module_surface{*connection.surface};
        };
        const auto acme_audit = connect_as("Acme", "audit");
        const auto example_audit = connect_as("Example", "audit");
        const auto chat = connect_as("Acme", "chat");
        recording.observe(acme_audit, "/a", PHALANX_STAGE_HANDLE, "log");
        recording.named(example_audit, "/a", PHALANX_STAGE_HANDLE, "other-log", "log");

        WHEN("Acme:chat registers \"say\" to run before \"Acme:audit:log\"") {
            recording.observe(chat, "/a", PHALANX_STAGE_HANDLE, "say", "Acme:audit:log");
            REQUIRE(chat.submit("/a") == phalanx::submit_result::accepted);
            instance.stop();

            THEN("\"say\" runs before Acme:audit's \"log\", and Example:audit's keeps its turn") {
                REQUIRE(recording.order == std::vector<std::string>{"other-log", "say", "log"});
            }
        }
    }
}
