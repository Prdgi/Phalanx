#include <phalanx/instance.hpp>
#include <phalanx/module.hpp>

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <vector>

namespace {

// A module whose Handle observer on one path remembers how many bytes each
// command's payload held.
struct measuring_module {
    std::vector<std::size_t> sizes;

    static void measure(const phalanx_command_surface* command, void* self) {
        static_cast<measuring_module*>(self)->sizes.push_back(command->payload->size);
    }

    phalanx::module_surface connect_to(phalanx::instance& instance, const char* path) {
        const auto connection =
            instance.connect(phalanx::make_module_info("Example", "measuring", "1.0.0"));
        REQUIRE(connection.result == phalanx::connect_result::accepted);
        const phalanx::module_surface surface{*connection.surface};
        REQUIRE(surface.observe({path, PHALANX_STAGE_HANDLE, &measure, this, nullptr, nullptr,
                                 nullptr}) == phalanx::register_result::accepted);
        return surface;
    }
};

constexpr std::size_t limit = 8;

} // namespace

SCENARIO("a payload over the instance's size limit is refused at submission") {
    GIVEN("an instance whose limit is 8 bytes, and a module observing /a") {
        phalanx::instance instance{phalanx::instance_options{limit}};
        measuring_module module;
        const auto surface = module.connect_to(instance, "/a");

        WHEN("a payload one byte over the limit is submitted") {
            const std::vector<std::byte> over(limit + 1);
            const auto result = surface.submit("/a", over);
            instance.stop();

            THEN("it is refused") { REQUIRE(result == phalanx::submit_result::refused); }
            THEN("no observer runs") { REQUIRE(module.sizes.empty()); }
        }

        WHEN("a payload exactly at the limit is submitted") {
            const std::vector<std::byte> at(limit);
            const auto result = surface.submit("/a", at);
            instance.stop();

            THEN("it is accepted") { REQUIRE(result == phalanx::submit_result::accepted); }
            THEN("the observer reads all of its bytes") {
                REQUIRE(module.sizes == std::vector<std::size_t>{limit});
            }
        }

        WHEN("an oversize payload is refused and then one within the limit is submitted") {
            const std::vector<std::byte> over(limit + 1);
            const std::vector<std::byte> within(3);
            const auto refused = surface.submit("/a", over);
            const auto accepted = surface.submit("/a", within);
            instance.stop();

            THEN("the refusal leaves nothing behind") {
                REQUIRE(refused == phalanx::submit_result::refused);
                REQUIRE(accepted == phalanx::submit_result::accepted);
                REQUIRE(module.sizes == std::vector<std::size_t>{3});
            }
        }
    }
}

SCENARIO("each instance applies the limit it was created with") {
    GIVEN("one instance created with a limit of 8 bytes and one with a limit of 16") {
        phalanx::instance small{phalanx::instance_options{limit}};
        phalanx::instance large{phalanx::instance_options{2 * limit}};
        measuring_module small_module;
        measuring_module large_module;
        const auto small_surface = small_module.connect_to(small, "/a");
        const auto large_surface = large_module.connect_to(large, "/a");

        WHEN("a payload of 12 bytes is submitted to each") {
            const std::vector<std::byte> between(limit + 4);
            const auto to_small = small_surface.submit("/a", between);
            const auto to_large = large_surface.submit("/a", between);
            small.stop();
            large.stop();

            THEN("only the instance with the larger limit takes it") {
                REQUIRE(to_small == phalanx::submit_result::refused);
                REQUIRE(to_large == phalanx::submit_result::accepted);
            }
        }
    }

    GIVEN("an instance created without a limit") {
        phalanx::instance instance;
        measuring_module module;
        const auto surface = module.connect_to(instance, "/a");

        WHEN("a payload at the default limit and one byte over it are submitted") {
            const std::vector<std::byte> at(phalanx::default_max_payload_size);
            const std::vector<std::byte> over(phalanx::default_max_payload_size + 1);
            const auto accepted = surface.submit("/a", at);
            const auto refused = surface.submit("/a", over);
            instance.stop();

            THEN("the default limit applies") {
                REQUIRE(accepted == phalanx::submit_result::accepted);
                REQUIRE(refused == phalanx::submit_result::refused);
            }
        }
    }
}
