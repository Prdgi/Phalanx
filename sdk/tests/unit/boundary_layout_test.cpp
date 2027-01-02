// Pins the layout of the C surface, so that changing it fails here until
// PHALANX_BOUNDARY_VERSION is raised and the pins below are redone for the new
// version (docs/adr/0003-every-change-to-the-c-surface-raises-the-boundary-version.md).
// Each struct is compared field by field with a mirror holding the fields it
// had at this version: a field removed fails to compile, one retyped fails its
// type pin, one reordered fails its offset pin and one added fails the field
// count pin, even where it fits in padding and leaves the size alone. Each enum
// is switched over without a default, so an enumerator added fails -Wswitch, and
// each enumerator's value is pinned.
// The pins compare with the mirror, never with byte counts, so they hold on
// every platform.
#include <phalanx/boundary.h>

#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

#ifdef _MSC_VER
// MSVC's own warning for a switch missing an enumerator is off by default.
#pragma warning(error : 4062)
#endif

// Never changes, whatever the version, so that the framework can always read
// the version before anything else.
static_assert(offsetof(phalanx_module_info, boundary_version) == 0);
static_assert(std::is_same_v<decltype(phalanx_module_info::boundary_version), std::int32_t>);

static_assert(PHALANX_BOUNDARY_VERSION == 5,
              "The pins below describe boundary version 5: redo them for the new version");

// Compiled into modules, so changing it raises the version too.
static_assert(PHALANX_FORMAT_LIMIT == 255);
static_assert(PHALANX_ENTRY_COUNT_LIMIT == 16);

namespace {

// Converts to any field type, so that brace-initialising a struct with N of
// them compiles exactly when it has at least N fields.
struct any_field {
    template <typename T> operator T() const; // NOLINT(google-explicit-constructor)
};

template <typename T, std::size_t... I>
constexpr bool accepts(std::index_sequence<I...> /*unused*/) {
    return requires { T{(static_cast<void>(I), any_field{})...}; };
}

// Whether the struct T has exactly N fields.
template <typename T, std::size_t N>
constexpr bool has_fields =
    accepts<T>(std::make_index_sequence<N>{}) && !accepts<T>(std::make_index_sequence<N + 1>{});

struct module_info_v5 {
    std::int32_t boundary_version;
    const char* name;
    const char* version;
    const char* provider;
};
static_assert(sizeof(phalanx_module_info) == sizeof(module_info_v5));
static_assert(has_fields<phalanx_module_info, 4> && has_fields<module_info_v5, 4>);
static_assert(std::is_same_v<decltype(phalanx_module_info::name), decltype(module_info_v5::name)>);
static_assert(offsetof(phalanx_module_info, name) == offsetof(module_info_v5, name));
static_assert(
    std::is_same_v<decltype(phalanx_module_info::version), decltype(module_info_v5::version)>);
static_assert(offsetof(phalanx_module_info, version) == offsetof(module_info_v5, version));
static_assert(
    std::is_same_v<decltype(phalanx_module_info::provider), decltype(module_info_v5::provider)>);
static_assert(offsetof(phalanx_module_info, provider) == offsetof(module_info_v5, provider));

struct payload_v5 {
    const void* data;
    std::size_t size;
    const char* format;
};
static_assert(sizeof(phalanx_payload) == sizeof(payload_v5));
static_assert(has_fields<phalanx_payload, 3> && has_fields<payload_v5, 3>);
static_assert(std::is_same_v<decltype(phalanx_payload::data), decltype(payload_v5::data)>);
static_assert(offsetof(phalanx_payload, data) == offsetof(payload_v5, data));
static_assert(std::is_same_v<decltype(phalanx_payload::size), decltype(payload_v5::size)>);
static_assert(offsetof(phalanx_payload, size) == offsetof(payload_v5, size));
static_assert(std::is_same_v<decltype(phalanx_payload::format), decltype(payload_v5::format)>);
static_assert(offsetof(phalanx_payload, format) == offsetof(payload_v5, format));

struct metadata_entry_v5 {
    const char* name;
    const void* data;
    std::size_t size;
};
static_assert(sizeof(phalanx_metadata_entry) == sizeof(metadata_entry_v5));
static_assert(has_fields<phalanx_metadata_entry, 3> && has_fields<metadata_entry_v5, 3>);
static_assert(
    std::is_same_v<decltype(phalanx_metadata_entry::name), decltype(metadata_entry_v5::name)>);
static_assert(offsetof(phalanx_metadata_entry, name) == offsetof(metadata_entry_v5, name));
static_assert(
    std::is_same_v<decltype(phalanx_metadata_entry::data), decltype(metadata_entry_v5::data)>);
static_assert(offsetof(phalanx_metadata_entry, data) == offsetof(metadata_entry_v5, data));
static_assert(
    std::is_same_v<decltype(phalanx_metadata_entry::size), decltype(metadata_entry_v5::size)>);
static_assert(offsetof(phalanx_metadata_entry, size) == offsetof(metadata_entry_v5, size));

struct command_decl_v5 {
    const char* path;
    const phalanx_metadata_entry* entries;
    std::size_t entry_count;
};
static_assert(sizeof(phalanx_command_decl) == sizeof(command_decl_v5));
static_assert(has_fields<phalanx_command_decl, 3> && has_fields<command_decl_v5, 3>);
static_assert(
    std::is_same_v<decltype(phalanx_command_decl::path), decltype(command_decl_v5::path)>);
static_assert(offsetof(phalanx_command_decl, path) == offsetof(command_decl_v5, path));
static_assert(
    std::is_same_v<decltype(phalanx_command_decl::entries), decltype(command_decl_v5::entries)>);
static_assert(offsetof(phalanx_command_decl, entries) == offsetof(command_decl_v5, entries));
static_assert(std::is_same_v<decltype(phalanx_command_decl::entry_count),
                             decltype(command_decl_v5::entry_count)>);
static_assert(offsetof(phalanx_command_decl, entry_count) ==
              offsetof(command_decl_v5, entry_count));

struct metadata_v5 {
    std::uint64_t id;
    const char* submitter;
    const phalanx_metadata_entry* entries;
    std::size_t entry_count;
};
static_assert(sizeof(phalanx_metadata) == sizeof(metadata_v5));
static_assert(has_fields<phalanx_metadata, 4> && has_fields<metadata_v5, 4>);
static_assert(std::is_same_v<decltype(phalanx_metadata::id), decltype(metadata_v5::id)>);
static_assert(offsetof(phalanx_metadata, id) == offsetof(metadata_v5, id));
static_assert(
    std::is_same_v<decltype(phalanx_metadata::submitter), decltype(metadata_v5::submitter)>);
static_assert(offsetof(phalanx_metadata, submitter) == offsetof(metadata_v5, submitter));
static_assert(std::is_same_v<decltype(phalanx_metadata::entries), decltype(metadata_v5::entries)>);
static_assert(offsetof(phalanx_metadata, entries) == offsetof(metadata_v5, entries));
static_assert(
    std::is_same_v<decltype(phalanx_metadata::entry_count), decltype(metadata_v5::entry_count)>);
static_assert(offsetof(phalanx_metadata, entry_count) == offsetof(metadata_v5, entry_count));

struct command_surface_v5 {
    const phalanx_payload* payload;
    const phalanx_metadata* metadata;
};
static_assert(sizeof(phalanx_command_surface) == sizeof(command_surface_v5));
static_assert(has_fields<phalanx_command_surface, 2> && has_fields<command_surface_v5, 2>);
static_assert(std::is_same_v<decltype(phalanx_command_surface::payload),
                             decltype(command_surface_v5::payload)>);
static_assert(offsetof(phalanx_command_surface, payload) == offsetof(command_surface_v5, payload));
static_assert(std::is_same_v<decltype(phalanx_command_surface::metadata),
                             decltype(command_surface_v5::metadata)>);
static_assert(offsetof(phalanx_command_surface, metadata) ==
              offsetof(command_surface_v5, metadata));

using observer_fn_v5 = void (*)(const phalanx_command_surface*, void*);
static_assert(std::is_same_v<phalanx_observer_fn, observer_fn_v5>);

struct observer_decl_v5 {
    const char* path;
    phalanx_stage stage;
    observer_fn_v5 run;
    void* user_data;
    const char* observer_name;
    const char* run_before;
    const char* run_after;
};
static_assert(sizeof(phalanx_observer_decl) == sizeof(observer_decl_v5));
static_assert(has_fields<phalanx_observer_decl, 7> && has_fields<observer_decl_v5, 7>);
static_assert(
    std::is_same_v<decltype(phalanx_observer_decl::path), decltype(observer_decl_v5::path)>);
static_assert(offsetof(phalanx_observer_decl, path) == offsetof(observer_decl_v5, path));
static_assert(
    std::is_same_v<decltype(phalanx_observer_decl::stage), decltype(observer_decl_v5::stage)>);
static_assert(offsetof(phalanx_observer_decl, stage) == offsetof(observer_decl_v5, stage));
static_assert(
    std::is_same_v<decltype(phalanx_observer_decl::run), decltype(observer_decl_v5::run)>);
static_assert(offsetof(phalanx_observer_decl, run) == offsetof(observer_decl_v5, run));
static_assert(std::is_same_v<decltype(phalanx_observer_decl::user_data),
                             decltype(observer_decl_v5::user_data)>);
static_assert(offsetof(phalanx_observer_decl, user_data) == offsetof(observer_decl_v5, user_data));
static_assert(std::is_same_v<decltype(phalanx_observer_decl::observer_name),
                             decltype(observer_decl_v5::observer_name)>);
static_assert(offsetof(phalanx_observer_decl, observer_name) ==
              offsetof(observer_decl_v5, observer_name));
static_assert(std::is_same_v<decltype(phalanx_observer_decl::run_before),
                             decltype(observer_decl_v5::run_before)>);
static_assert(offsetof(phalanx_observer_decl, run_before) ==
              offsetof(observer_decl_v5, run_before));
static_assert(std::is_same_v<decltype(phalanx_observer_decl::run_after),
                             decltype(observer_decl_v5::run_after)>);
static_assert(offsetof(phalanx_observer_decl, run_after) == offsetof(observer_decl_v5, run_after));

struct module_surface_v5 {
    void* module;
    phalanx_register_result (*register_observer)(void*, const phalanx_observer_decl*);
    phalanx_submit_result (*submit)(void*, const phalanx_command_decl*, const phalanx_payload*);
};
static_assert(sizeof(phalanx_module_surface) == sizeof(module_surface_v5));
static_assert(has_fields<phalanx_module_surface, 3> && has_fields<module_surface_v5, 3>);
static_assert(
    std::is_same_v<decltype(phalanx_module_surface::module), decltype(module_surface_v5::module)>);
static_assert(offsetof(phalanx_module_surface, module) == offsetof(module_surface_v5, module));
static_assert(std::is_same_v<decltype(phalanx_module_surface::register_observer),
                             decltype(module_surface_v5::register_observer)>);
static_assert(offsetof(phalanx_module_surface, register_observer) ==
              offsetof(module_surface_v5, register_observer));
static_assert(
    std::is_same_v<decltype(phalanx_module_surface::submit), decltype(module_surface_v5::submit)>);
static_assert(offsetof(phalanx_module_surface, submit) == offsetof(module_surface_v5, submit));

} // namespace

// An enumerator's value is part of the surface: a module built against an older
// header passes and compares the numbers it was compiled with. Each switch names
// every enumerator of version 5 and has no default, so an added one fails it.
namespace {

constexpr bool is_v5(phalanx_stage stage) {
    switch (stage) {
    case PHALANX_STAGE_GATE:
    case PHALANX_STAGE_PREPARE:
    case PHALANX_STAGE_HANDLE:
    case PHALANX_STAGE_CONCLUDE:
        return true;
    }
    return false;
}

constexpr bool is_v5(phalanx_submit_result result) {
    switch (result) {
    case PHALANX_SUBMIT_ACCEPTED:
    case PHALANX_SUBMIT_REFUSED:
        return true;
    }
    return false;
}

constexpr bool is_v5(phalanx_register_result result) {
    switch (result) {
    case PHALANX_REGISTER_ACCEPTED:
    case PHALANX_REGISTER_REFUSED:
        return true;
    }
    return false;
}

} // namespace

static_assert(is_v5(PHALANX_STAGE_GATE) && is_v5(PHALANX_SUBMIT_ACCEPTED) &&
              is_v5(PHALANX_REGISTER_ACCEPTED));
static_assert(PHALANX_STAGE_GATE == 0);
static_assert(PHALANX_STAGE_PREPARE == 1);
static_assert(PHALANX_STAGE_HANDLE == 2);
static_assert(PHALANX_STAGE_CONCLUDE == 3);
static_assert(PHALANX_SUBMIT_ACCEPTED == 0);
static_assert(PHALANX_SUBMIT_REFUSED == 1);
static_assert(PHALANX_REGISTER_ACCEPTED == 0);
static_assert(PHALANX_REGISTER_REFUSED == 1);
