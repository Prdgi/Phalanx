// Pins the layout of the C surface, so that changing it fails here until
// PHALANX_BOUNDARY_VERSION is raised and the pins below are redone for the new
// version (docs/adr/0003-every-change-to-the-c-surface-raises-the-boundary-version.md).
// Each struct is compared field by field with a mirror holding the fields it
// had at this version: a field removed fails to compile, one retyped fails its
// type pin, one reordered fails its offset pin and one added fails the size pin.
// The pins compare with the mirror, never with byte counts, so they hold on
// every platform.
#include <phalanx/boundary.h>

#include <cstddef>
#include <cstdint>
#include <type_traits>

// Never changes, whatever the version, so that the framework can always read
// the version before anything else.
static_assert(offsetof(phalanx_module_info, boundary_version) == 0);
static_assert(std::is_same_v<decltype(phalanx_module_info::boundary_version), std::int32_t>);

static_assert(PHALANX_BOUNDARY_VERSION == 2,
              "The pins below describe boundary version 2: redo them for the new version");

namespace {

struct module_info_v2 {
    std::int32_t boundary_version;
    const char* name;
    const char* version;
};
static_assert(sizeof(phalanx_module_info) == sizeof(module_info_v2));
static_assert(std::is_same_v<decltype(phalanx_module_info::name), decltype(module_info_v2::name)>);
static_assert(offsetof(phalanx_module_info, name) == offsetof(module_info_v2, name));
static_assert(
    std::is_same_v<decltype(phalanx_module_info::version), decltype(module_info_v2::version)>);
static_assert(offsetof(phalanx_module_info, version) == offsetof(module_info_v2, version));

struct payload_v2 {
    const void* data;
    std::size_t size;
    const char* format;
};
static_assert(sizeof(phalanx_payload) == sizeof(payload_v2));
static_assert(std::is_same_v<decltype(phalanx_payload::data), decltype(payload_v2::data)>);
static_assert(offsetof(phalanx_payload, data) == offsetof(payload_v2, data));
static_assert(std::is_same_v<decltype(phalanx_payload::size), decltype(payload_v2::size)>);
static_assert(offsetof(phalanx_payload, size) == offsetof(payload_v2, size));
static_assert(std::is_same_v<decltype(phalanx_payload::format), decltype(payload_v2::format)>);
static_assert(offsetof(phalanx_payload, format) == offsetof(payload_v2, format));

struct command_decl_v2 {
    const char* path;
};
static_assert(sizeof(phalanx_command_decl) == sizeof(command_decl_v2));
static_assert(
    std::is_same_v<decltype(phalanx_command_decl::path), decltype(command_decl_v2::path)>);
static_assert(offsetof(phalanx_command_decl, path) == offsetof(command_decl_v2, path));

struct command_surface_v2 {
    const phalanx_payload* payload;
};
static_assert(sizeof(phalanx_command_surface) == sizeof(command_surface_v2));
static_assert(std::is_same_v<decltype(phalanx_command_surface::payload),
                             decltype(command_surface_v2::payload)>);
static_assert(offsetof(phalanx_command_surface, payload) == offsetof(command_surface_v2, payload));

using observer_fn_v2 = void (*)(const phalanx_command_surface*, void*);
static_assert(std::is_same_v<phalanx_observer_fn, observer_fn_v2>);

struct observer_decl_v2 {
    const char* path;
    phalanx_stage stage;
    observer_fn_v2 run;
    void* user_data;
    const char* observer_name;
    const char* run_before;
    const char* run_after;
};
static_assert(sizeof(phalanx_observer_decl) == sizeof(observer_decl_v2));
static_assert(
    std::is_same_v<decltype(phalanx_observer_decl::path), decltype(observer_decl_v2::path)>);
static_assert(offsetof(phalanx_observer_decl, path) == offsetof(observer_decl_v2, path));
static_assert(
    std::is_same_v<decltype(phalanx_observer_decl::stage), decltype(observer_decl_v2::stage)>);
static_assert(offsetof(phalanx_observer_decl, stage) == offsetof(observer_decl_v2, stage));
static_assert(
    std::is_same_v<decltype(phalanx_observer_decl::run), decltype(observer_decl_v2::run)>);
static_assert(offsetof(phalanx_observer_decl, run) == offsetof(observer_decl_v2, run));
static_assert(std::is_same_v<decltype(phalanx_observer_decl::user_data),
                             decltype(observer_decl_v2::user_data)>);
static_assert(offsetof(phalanx_observer_decl, user_data) == offsetof(observer_decl_v2, user_data));
static_assert(std::is_same_v<decltype(phalanx_observer_decl::observer_name),
                             decltype(observer_decl_v2::observer_name)>);
static_assert(offsetof(phalanx_observer_decl, observer_name) ==
              offsetof(observer_decl_v2, observer_name));
static_assert(std::is_same_v<decltype(phalanx_observer_decl::run_before),
                             decltype(observer_decl_v2::run_before)>);
static_assert(offsetof(phalanx_observer_decl, run_before) ==
              offsetof(observer_decl_v2, run_before));
static_assert(std::is_same_v<decltype(phalanx_observer_decl::run_after),
                             decltype(observer_decl_v2::run_after)>);
static_assert(offsetof(phalanx_observer_decl, run_after) == offsetof(observer_decl_v2, run_after));

struct module_surface_v2 {
    void* module;
    phalanx_register_result (*register_observer)(void*, const phalanx_observer_decl*);
    phalanx_submit_result (*submit)(void*, const phalanx_command_decl*, const phalanx_payload*);
};
static_assert(sizeof(phalanx_module_surface) == sizeof(module_surface_v2));
static_assert(
    std::is_same_v<decltype(phalanx_module_surface::module), decltype(module_surface_v2::module)>);
static_assert(offsetof(phalanx_module_surface, module) == offsetof(module_surface_v2, module));
static_assert(std::is_same_v<decltype(phalanx_module_surface::register_observer),
                             decltype(module_surface_v2::register_observer)>);
static_assert(offsetof(phalanx_module_surface, register_observer) ==
              offsetof(module_surface_v2, register_observer));
static_assert(
    std::is_same_v<decltype(phalanx_module_surface::submit), decltype(module_surface_v2::submit)>);
static_assert(offsetof(phalanx_module_surface, submit) == offsetof(module_surface_v2, submit));

} // namespace

// An enumerator's value is part of the surface: a module built against an older
// header passes and compares the numbers it was compiled with.
static_assert(PHALANX_STAGE_GATE == 0);
static_assert(PHALANX_STAGE_PREPARE == 1);
static_assert(PHALANX_STAGE_HANDLE == 2);
static_assert(PHALANX_STAGE_CONCLUDE == 3);
static_assert(PHALANX_SUBMIT_ACCEPTED == 0);
static_assert(PHALANX_SUBMIT_REFUSED == 1);
static_assert(PHALANX_REGISTER_ACCEPTED == 0);
static_assert(PHALANX_REGISTER_REFUSED == 1);
