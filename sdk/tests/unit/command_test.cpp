#include <phalanx/command.hpp>
#include <phalanx/module.hpp>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <type_traits>

extern "C" int phalanx_sdk_command_surface_works_in_c(void);

// Observers cannot change the payload: nothing they are handed offers a way to
// write to it. These pin the types, not what a cast could do at run time.
static_assert(std::is_same_v<phalanx_observer_fn, void (*)(const phalanx_command_surface*, void*)>);
static_assert(std::is_same_v<decltype(phalanx_command_surface::payload), const phalanx_payload*>);
static_assert(std::is_same_v<decltype(phalanx_payload::data), const void*>);
static_assert(std::is_same_v<decltype(phalanx_payload::format), const char*>);
static_assert(std::is_same_v<decltype(std::declval<const phalanx::command_surface&>().payload()),
                             std::span<const std::byte>>);
static_assert(std::is_same_v<decltype(std::declval<const phalanx::command_surface&>().format()),
                             std::string_view>);

TEST_CASE("command_surface views the payload's bytes", "[command]") {
    const std::array bytes{std::byte{0x00}, std::byte{0xff}};
    const phalanx_payload payload{bytes.data(), bytes.size(), "application/octet-stream"};
    const phalanx_command_surface c_surface{&payload};

    const auto viewed = phalanx::command_surface{c_surface}.payload();

    REQUIRE(viewed.data() == bytes.data());
    REQUIRE(viewed.size() == 2);
}

TEST_CASE("command_surface views the payload's format", "[command]") {
    const phalanx_payload payload{"", 0, "application/json"};
    const phalanx_command_surface c_surface{&payload};

    REQUIRE(phalanx::command_surface{c_surface}.format() == "application/json");
}

TEST_CASE("a C observer reads the payload through the command surface", "[boundary]") {
    REQUIRE(phalanx_sdk_command_surface_works_in_c() == 1);
}

namespace {

// A stub module surface that keeps what the wrapper submits. The declarations
// it is handed last only for the call, so it copies them.
struct submit_stub {
    std::string path;
    phalanx_payload payload{};
    phalanx_module_surface table{this, nullptr, &keep};

    static phalanx_submit_result keep(void* self, const phalanx_command_decl* command,
                                      const phalanx_payload* payload) {
        auto& stub = *static_cast<submit_stub*>(self);
        stub.path = command->path;
        stub.payload = *payload;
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
}
