#include <phalanx/module.hpp>

#include <catch2/catch_test_macros.hpp>

#include <string_view>

extern "C" int phalanx_sdk_compiles_as_c(void);
extern "C" int phalanx_sdk_module_surface_works_in_c(void);

TEST_CASE("make_module_info stamps the SDK's boundary version", "[module]") {
    constexpr auto info = phalanx::make_module_info("example", "1.0.0");

    STATIC_REQUIRE(info.boundary_version == PHALANX_BOUNDARY_VERSION);
    REQUIRE(std::string_view{info.name} == "example");
    REQUIRE(std::string_view{info.version} == "1.0.0");
}

TEST_CASE("the boundary header compiles as C", "[boundary]") {
    REQUIRE(phalanx_sdk_compiles_as_c() == PHALANX_BOUNDARY_VERSION);
}

TEST_CASE("a C module reaches the module surface through its table", "[boundary]") {
    REQUIRE(phalanx_sdk_module_surface_works_in_c() == 1);
}

namespace {

// A stub module surface that records what the wrapper passes through.
struct stub_surface {
    const phalanx_observer_decl* observed = nullptr;
    const char* submitted = nullptr;
    phalanx_submit_result answer = PHALANX_SUBMIT_ACCEPTED;
    phalanx_module_surface table{this, &record_observer, &record_submit};

    static void record_observer(void* self, const phalanx_observer_decl* observer) {
        static_cast<stub_surface*>(self)->observed = observer;
    }
    static phalanx_submit_result record_submit(void* self, const phalanx_command_decl* command,
                                               const phalanx_payload* /*payload*/) {
        auto& stub = *static_cast<stub_surface*>(self);
        stub.submitted = command->path;
        return stub.answer;
    }
};

} // namespace

TEST_CASE("module_surface passes an observer to the C surface", "[module]") {
    stub_surface stub;
    const auto observer = [] {
        phalanx_observer_decl declared{};
        declared.path = "/a";
        declared.stage = PHALANX_STAGE_HANDLE;
        return declared;
    }();

    phalanx::module_surface{stub.table}.observe(observer);

    REQUIRE(stub.observed == &observer);
}

TEST_CASE("module_surface submits through the C surface and maps its answer", "[module]") {
    stub_surface stub;
    const phalanx::module_surface surface{stub.table};

    REQUIRE(surface.submit("/a") == phalanx::submit_result::accepted);
    REQUIRE(std::string_view{stub.submitted} == "/a");

    stub.answer = PHALANX_SUBMIT_REFUSED;
    REQUIRE(surface.submit("/a") == phalanx::submit_result::refused);
}
