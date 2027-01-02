# Writing a module

A module reaches the framework only through the SDK: the stable C surface in `phalanx/boundary.h` and its C++ wrapper. It never links against the framework library. That keeps a module buildable and testable on its own.

## Layout

Copy `modules/module-manager` as a starting point:

```
modules/<name>/
  CMakeLists.txt        builds on its own, or inside the framework build
  README.md             the module's own documentation page
  include/phalanx/modules/<name>.h
  src/
  tests/unit/           TEST_CASE tests
  tests/behaviour/      SCENARIO tests, written in glossary terms
```

## Declaring the module

Every module exports one C function named `phalanx_module_info_<id>`, where `<id>` is the module's folder name with each `-` replaced by `_`. It returns the declaration the module makes when it connects:

```cpp
extern "C" const phalanx_module_info* phalanx_module_info_my_module(void) {
    static constexpr auto info = phalanx::make_module_info("MyCompany", "my-module", "0.1.0");
    return &info;
}
```

The first argument is the module's provider: who supplies it, such as `Phalanx` for the modules that ship with the framework. A module is known by its provider and name together, so no two modules of one instance share both. A provider or module name is one or more of the letters, digits, `-`, `.`, `_` and `~`, and is compared byte for byte, so `Phalanx` and `phalanx` are two providers. `phalanx::valid_name` in `phalanx/names.hpp` checks a name the way the framework does. The framework refuses a module with no provider, or a provider or name that is not valid.

`make_module_info` stamps the boundary version the SDK describes. A C module fills `boundary_version` from `PHALANX_BOUNDARY_VERSION`, never a number written by hand. Every change to the C surface raises that version, and the framework refuses every version but its own, so a module built separately is rebuilt against the new SDK after each raise ([ADR 0003](../adr/0003-every-change-to-the-c-surface-raises-the-boundary-version.md)). A new reason to refuse a command, an observer or a module does not raise it, so handle every refused command and observer, even for a reason your SDK does not list. When a module itself is refused, the host is told, not the module.

## Submitting and reading a command

A module submits a command with a path, a payload, the payload's format tag and, if it needs them, metadata entries. The framework copies them all before `submit` returns, so the module may reuse or free its buffers at once:

```cpp
const std::string text = R"({"say":"hi"})";
if (surface.submit("/chat/say", std::as_bytes(std::span{text}), "application/json") ==
    phalanx::submit_result::refused) {
    // Not queued: no observer will see it.
}
```

`submit` and `observe` are `[[nodiscard]]`, so the compiler warns about a call that ignores the answer: a refused command is never queued, and a refused observer never runs. Neither ever throws: when the framework runs out of memory, the call is refused.

An accepted command can still be cut short. If memory runs out when the framework works out which observers run in one of the command's stages, it skips the rest of the command and goes on with the next one. No observer runs in that stage or a later one, so a command whose Gate observers cannot be worked out never reaches Handle, and one that has been through Handle may never reach Conclude, where logging and audit happen. Stages that already ran are not undone, and for now nothing reports the skip.

An observer reads them through the command surface it is handed. The view is read-only and valid only during the observer's call, and the framework owns the memory, so copy anything you need to keep:

```cpp
void on_say(const phalanx_command_surface* command, void* self) {
    const phalanx::command_surface surface{*command};
    const std::string kept{reinterpret_cast<const char*>(surface.payload().data()),
                           surface.payload().size()};
    // surface.format() is "" when the submitter set none.
}
```

An observer also reads the command's metadata: what the framework stamps when it accepts the command, and the entries its submitter set. The framework stamps two values, and nothing passed to `submit` can set either:

- `surface.id()` is a number no other command its instance accepts has, and never 0. Another instance, or another run, uses the same numbers again, and their order means nothing.
- `surface.submitter()` is the module that submitted the command: its provider and name in lowercase, joined by `:`, such as `phalanx:module-manager`. A command that an observer submits names that observer's module.

Compare the submitter as a whole, in lowercase, because two providers may each have a module of the same name:

```cpp
if (surface.submitter() == "mycompany:my-module") {
    // Submitted by our own module.
}
```

The submitter is the provider and name the module gave when it connected, and the framework does not check that the module really comes from that provider. Until names ignore case ([#98](https://github.com/Prdgi/Phalanx/issues/98)), two modules whose provider and name differ only in case can both connect, and have the same submitter. So use it to tell modules apart, not as proof against a hostile one.

A submitter sets entries of its own beside the payload, for facts about the command that modules agree on, such as who is calling. Each has a name and a value of any bytes, and every observer of the command, in every stage, reads them as they were submitted and in the same order:

```cpp
const std::string caller = "player-42";
const std::array entries{phalanx_metadata_entry{"caller", caller.data(), caller.size()}};
if (surface.submit("/chat/say", payload, "application/json", entries) ==
    phalanx::submit_result::refused) {
    // Not queued: no observer will see it.
}
```

An observer looks one up by name. The bytes have no promised alignment and last only for the call, like the payload's:

```cpp
if (const auto caller = surface.metadata_entry("caller")) {
    const std::string kept{reinterpret_cast<const char*>(caller->data()), caller->size()};
}
```

- A name follows the same rule as a module name. Names that differ only in case are the same name, so `metadata_entry("caller")` finds an entry set as `Caller`, and a command that carries both is refused.
- `submit` refuses a command with an entry that breaks these rules, with a name given twice, or with more than `PHALANX_ENTRY_COUNT_LIMIT` entries, 16.
- An entry named `id` or `submitter` is an entry like any other. It never changes what `surface.id()` and `surface.submitter()` return, and `metadata_entry` never returns those.

An entry is its submitter's own claim, and any module may set any entry. Before you rely on one, such as a caller's identity, check that `surface.submitter()` is the module you trust to make that claim. That check has the limits described above: it tells cooperating modules apart, but does not stop a hostile one.

A C module reads the same through `command->payload` and `command->metadata`. To submit, it fills a `phalanx_command_decl` and a `phalanx_payload` and passes both to the module surface's `submit`; a null payload means an empty one with no format. Initialise the whole `phalanx_command_decl` before setting its fields, because a field left unset holds garbage that the framework cannot detect:

```c
const phalanx_metadata_entry entries[] = {{"caller", "player-42", 9}};
phalanx_command_decl command = {0};
command.path = "/chat/say";
command.entries = entries;
command.entry_count = 1;
```

A C observer reads `command->metadata->entries`, `entry_count` of them, and compares their names ignoring the case of `A` to `Z`.

`submit` refuses a command whose path is malformed. A path starts with `/` and names each level below it with letters, digits, `-`, `.`, `_` or `~`, so `/chat/say` is accepted but `chat`, `/chat/` and `/chat say` are refused; `phalanx_command_decl::path` in `boundary.h` has the full rule.

`submit` also refuses a payload over its instance's size limit. The limit counts the payload's bytes, its format tag and the names and values of the command's entries together, and a command exactly at the limit is accepted. The framework checks each size before it reads any byte, reads the format tag at most one byte past whichever limit the tag reaches first, and reads an entry's name at most one byte past the payload limit. The host sets the payload limit when it creates the instance, in `phalanx::instance_options::payload_limit`; it is `phalanx::default_payload_limit`, 20 MiB, unless the host sets another. Pass larger data by reference instead.

The format tag also has a bound of its own: `submit` refuses a tag longer than `PHALANX_FORMAT_LIMIT`, 255 bytes, without its terminating `'\0'`. The bound is the same for every instance and applies as well as the payload limit, toward which the tag still counts. It fits any media type without parameters, such as `application/json`.

## Declaring an observer

A module declares an observer by filling a `phalanx_observer_decl` and passing it to `module_surface::observe`, or, in C, to the module surface's `register_observer`. The framework copies the declaration and its strings, so they need stay valid only during the call. Its fields are:

- `path`: the path the observer applies to, valid by the same rule as a command's path. The observer also applies to every path below it, so `/chat` covers `/chat/say` but not `/chatroom`, and `/` covers every path.
- `stage`: the stage the observer runs in: `PHALANX_STAGE_GATE`, `PHALANX_STAGE_PREPARE`, `PHALANX_STAGE_HANDLE` or `PHALANX_STAGE_CONCLUDE`.
- `run`: the function to run. It runs on the instance's worker thread, not on the thread that submitted the command. It must not let a C++ exception out, not even `std::bad_alloc` when it runs out of memory itself: for now that ends the process.
- `user_data`: passed back unchanged to `run`. What it points to must outlive the instance.
- `observer_name`: the observer's name, or null or `""` for none. It follows the same rule as a module name, so it never contains `:`. Several observers of one module may share a name; a declaration that names it then applies to all of them.
- `run_before` and `run_after`: the observer this one runs before or after, or null or `""` for none. A bare name, such as `store`, means observers of the same module with that name; a fully qualified name, `provider:module:observer` such as `Phalanx:module-manager:check`, means observers of that module. Anything else, such as `module-manager:check`, is refused. A declaration applies only to observers on the same path in the same stage, and naming no such observer has no effect.

For each command, the observers it reaches run in this order:

1. Stage by stage: every Gate observer runs before any Prepare observer, and so on to Conclude.
2. Within a stage, observers on shorter paths first, so an observer on `/chat` runs before one on `/chat/say`.
3. On one path in one stage, in the order the `run_before` and `run_after` declarations give, and otherwise in the order the observers registered.

Stage order outranks path depth, and a declaration never reorders observers in different stages or on different paths. When declarations conflict, no observer is dropped or run twice; `phalanx_observer_decl::path` in `boundary.h` has the full rule.

The example names every field, because GCC's `-Wextra` warns about any left out of a designated initializer:

```cpp
// "log" registers first but declares run_after, so "store" runs before it.
const auto log_answer = surface.observe({.path = "/chat", .stage = PHALANX_STAGE_HANDLE,
                                         .run = log_chat, .user_data = nullptr,
                                         .observer_name = "log", .run_before = nullptr,
                                         .run_after = "store"});
const auto store_answer = surface.observe({.path = "/chat", .stage = PHALANX_STAGE_HANDLE,
                                           .run = store_chat, .user_data = nullptr,
                                           .observer_name = "store", .run_before = nullptr,
                                           .run_after = nullptr});
const auto check_answer = surface.observe({.path = "/chat/say", .stage = PHALANX_STAGE_GATE,
                                           .run = check_say, .user_data = nullptr,
                                           .observer_name = "check", .run_before = nullptr,
                                           .run_after = nullptr});
if (log_answer == phalanx::register_result::refused ||
    store_answer == phalanx::register_result::refused ||
    check_answer == phalanx::register_result::refused) {
    // A refused observer never runs: the module cannot work as declared.
}
```

A command sent to `/chat/say` runs `check` (Gate), then `store`, then `log` (both Handle).

`observe` returns `register_result::refused`, and `register_observer` returns `PHALANX_REGISTER_REFUSED`, when the observer's function is null, its path is not valid, its stage is not one of the four, its name is not valid, or a `run_before` or `run_after` reference is neither a name nor `provider:module:observer`. From C, a null declaration is refused too. A refused observer never runs.

## Building

Inside the framework build, add the folder name to `PHALANX_MODULES`:

```powershell
cmake --preset msvc -DPHALANX_MODULES="module-manager;my-module"
```

On its own, the module's `CMakeLists.txt` first looks for an installed `phalanx` package, and downloads the framework if there is none:

```powershell
cmake -S modules/my-module -B build/my-module
cmake --build build/my-module --config Debug
ctest --test-dir build/my-module -C Debug
```

## Testing

Link `phalanx::testing` and connect the module to a `phalanx::testing::fake_framework`, which applies the same checks a real instance does. Register suites with `phalanx_add_test_suite(<name> KIND unit|behaviour SOURCES ... LINK ...)`, so that `ctest -L unit` and `ctest -L behaviour` select them.
