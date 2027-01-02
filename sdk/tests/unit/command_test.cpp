#include <phalanx/command.hpp>
#include <phalanx/module.hpp>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>

extern "C" int phalanx_sdk_command_surface_works_in_c(void);
extern "C" int phalanx_sdk_metadata_works_in_c(void);
extern "C" int phalanx_sdk_entries_work_in_c(void);

// Observers cannot change the payload or the metadata: nothing they are handed offers a way to
// write to it. These pin the types, not what a cast could do at run time.
static_assert(std::is_same_v<phalanx_observer_fn, void (*)(const phalanx_command_surface*, void*)>);
static_assert(std::is_same_v<decltype(phalanx_command_surface::payload), const phalanx_payload*>);
static_assert(std::is_same_v<decltype(phalanx_command_surface::metadata), const phalanx_metadata*>);
static_assert(std::is_same_v<decltype(phalanx_metadata::submitter), const char*>);
static_assert(std::is_same_v<decltype(phalanx_metadata::entries), const phalanx_metadata_entry*>);
static_assert(std::is_same_v<decltype(phalanx_metadata_entry::name), const char*>);
static_assert(std::is_same_v<decltype(phalanx_metadata_entry::data), const void*>);
static_assert(std::is_same_v<decltype(phalanx_payload::data), const void*>);
static_assert(std::is_same_v<decltype(phalanx_payload::format), const char*>);
static_assert(std::is_same_v<decltype(std::declval<const phalanx::command_surface&>().payload()),
                             std::span<const std::byte>>);
static_assert(std::is_same_v<decltype(std::declval<const phalanx::command_surface&>().format()),
                             std::string_view>);

TEST_CASE("command_surface views the payload's bytes", "[command]") {
    const std::array bytes{std::byte{0x00}, std::byte{0xff}};
    const phalanx_payload payload{bytes.data(), bytes.size(), "application/octet-stream"};
    const phalanx_metadata metadata{1, "example:chat", nullptr, 0};
    const phalanx_command_surface c_surface{&payload, &metadata};

    const auto viewed = phalanx::command_surface{c_surface}.payload();

    REQUIRE(viewed.data() == bytes.data());
    REQUIRE(viewed.size() == 2);
}

TEST_CASE("command_surface views the payload's format", "[command]") {
    const phalanx_payload payload{"", 0, "application/json"};
    const phalanx_metadata metadata{1, "example:chat", nullptr, 0};
    const phalanx_command_surface c_surface{&payload, &metadata};

    REQUIRE(phalanx::command_surface{c_surface}.format() == "application/json");
}

TEST_CASE("command_surface views the command's id and submitter", "[command]") {
    const phalanx_payload payload{"", 0, ""};
    const phalanx_metadata metadata{18446744073709551615U, "example:chat", nullptr, 0};
    const phalanx_command_surface c_surface{&payload, &metadata};

    REQUIRE(phalanx::command_surface{c_surface}.id() == 18446744073709551615U);
    REQUIRE(phalanx::command_surface{c_surface}.submitter() == "example:chat");
}

TEST_CASE("command_surface finds a metadata entry by its name, in any case", "[command]") {
    const phalanx_payload payload{"", 0, ""};
    const std::array bytes{std::byte{0x00}, std::byte{0xff}};
    const std::array entries{phalanx_metadata_entry{"Caller", bytes.data(), bytes.size()},
                             phalanx_metadata_entry{"empty", "", 0}};
    const phalanx_metadata metadata{1, "example:chat", entries.data(), entries.size()};
    const phalanx_command_surface c_surface{&payload, &metadata};
    const phalanx::command_surface surface{c_surface};

    for (const auto* const name : {"Caller", "caller", "CALLER"}) {
        CAPTURE(name);
        const auto found = surface.metadata_entry(name);
        REQUIRE(found.has_value());
        REQUIRE(found->data() == bytes.data());
        REQUIRE(found->size() == 2);
    }
    REQUIRE(surface.metadata_entry("empty").has_value());
    REQUIRE(surface.metadata_entry("empty")->empty());
}

TEST_CASE("command_surface finds no metadata entry the submitter did not set", "[command]") {
    const phalanx_payload payload{"", 0, ""};
    const phalanx_metadata_entry entry{"caller", "x", 1};
    const phalanx_metadata one{1, "example:chat", &entry, 1};
    const phalanx_metadata none{1, "example:chat", nullptr, 0};
    const phalanx_command_surface with_one{&payload, &one};
    const phalanx_command_surface with_none{&payload, &none};

    for (const auto* const name : {"call", "caller2", "", "id", "submitter"}) {
        CAPTURE(name);
        REQUIRE_FALSE(phalanx::command_surface{with_one}.metadata_entry(name).has_value());
    }
    REQUIRE_FALSE(phalanx::command_surface{with_none}.metadata_entry("caller").has_value());
}

TEST_CASE("a C module sets metadata entries and a C observer reads them", "[boundary]") {
    REQUIRE(phalanx_sdk_entries_work_in_c() == 1);
}

TEST_CASE("a C observer reads the payload through the command surface", "[boundary]") {
    REQUIRE(phalanx_sdk_command_surface_works_in_c() == 1);
}

TEST_CASE("a C observer reads the id and submitter through the command surface", "[boundary]") {
    REQUIRE(phalanx_sdk_metadata_works_in_c() == 1);
}

namespace {

// A stub module surface that keeps what the wrapper submits. The declarations
// it is handed last only for the call, so it copies them.
struct submit_stub {
    std::string path;
    phalanx_payload payload{};
    std::span<const phalanx_metadata_entry> entries;
    phalanx_module_surface table{this, nullptr, &keep};

    static phalanx_submit_result keep(void* self, const phalanx_command_decl* command,
                                      const phalanx_payload* payload) {
        auto& stub = *static_cast<submit_stub*>(self);
        stub.path = command->path;
        stub.payload = *payload;
        stub.entries = {command->entries, command->entry_count};
        return PHALANX_SUBMIT_ACCEPTED;
    }
};

} // namespace

TEST_CASE("module_surface submits the payload and format through the C surface", "[module]") {
    submit_stub stub;
    const std::array bytes{std::byte{0x01}, std::byte{0x02}, std::byte{0x03}};

    REQUIRE(phalanx::module_surface{stub.table}.submit("/a", bytes, "text/plain") ==
            phalanx::submit_result::accepted);

    REQUIRE(stub.path == "/a");
    REQUIRE(stub.payload.data == bytes.data());
    REQUIRE(stub.payload.size == 3);
    REQUIRE(std::string_view{stub.payload.format} == "text/plain");
    REQUIRE(stub.entries.empty());
}

TEST_CASE("module_surface submits metadata entries through the C surface", "[module]") {
    submit_stub stub;
    const std::array entries{phalanx_metadata_entry{"caller", "x", 1},
                             phalanx_metadata_entry{"trace", "y", 1}};

    REQUIRE(phalanx::module_surface{stub.table}.submit("/a", {}, nullptr, entries) ==
            phalanx::submit_result::accepted);

    REQUIRE(stub.entries.data() == entries.data());
    REQUIRE(stub.entries.size() == 2);
}
