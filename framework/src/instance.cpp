#include <phalanx/instance.hpp>
#include <phalanx/names.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstring>
#include <deque>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <mutex>
#include <new>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace phalanx {

namespace {

// How long the worker waits, when it runs out of memory, before trying again.
constexpr std::chrono::milliseconds retry_wait{100};

// What the worker needs to run an observer, without its path, so a command
// that reaches many observers copies no strings under the lock.
struct observer_call {
    phalanx_observer_fn run;
    void* user_data;
};

// Stands for a fully qualified observer name, provider:module:observer, so
// ordering compares numbers instead of copying strings under the lock.
using name_id = std::size_t;
constexpr name_id no_name = std::numeric_limits<name_id>::max();

// An observer's own name and the names it declared to run before and after.
struct ordering {
    name_id name;
    name_id before;
    name_id after;
};

// Built in place in the instance's list, its path copied from a pointer, so it
// is never moved; see queued_command.
struct observer {
    observer(const char* observed_path, phalanx_stage observed_stage, observer_call to_call,
             ordering declared_order)
        : path{observed_path}, stage{observed_stage}, call{to_call}, order{declared_order} {}

    std::string path;
    phalanx_stage stage;
    observer_call call;
    ordering order;
};

// The order stages run in, and also which stages exist: an observer declared in
// any other stage is refused.
constexpr std::array stage_order{PHALANX_STAGE_GATE, PHALANX_STAGE_PREPARE, PHALANX_STAGE_HANDLE,
                                 PHALANX_STAGE_CONCLUDE};

// An observer that covers a command's path, with how deep its own path is.
struct covering {
    std::size_t depth;
    ordering order;
    observer_call call;
};

// A submitted payload's bytes, or "" for none. Built straight into the
// caller's string from a pointer, so it is never moved; see queued_command.
std::string bytes_of(const phalanx_payload* payload) {
    if (payload == nullptr || payload->data == nullptr) {
        return std::string{""};
    }
    return {static_cast<const char*>(payload->data), payload->size};
}

// A submitted payload's format, or "" for none, built like bytes_of.
std::string format_of(const phalanx_payload* payload) {
    return std::string{payload == nullptr || payload->format == nullptr ? "" : payload->format};
}

// A command as it waits in the queue: the framework's own copy of what was
// submitted, so the submitter's buffers need not outlive the submission. The
// payload is a std::string, whose data() is never null, so an observer always
// gets a valid pointer, even for an empty payload.
struct queued_command {
    // Copies a well-formed submission. Each string is built from a pointer,
    // never default-constructed or moved: MSVC's debug library allocates even
    // in those noexcept constructors, where a failure could only end the
    // process.
    queued_command(const char* submitted_path, const phalanx_payload* submitted)
        : path{submitted_path}, payload{bytes_of(submitted)}, format{format_of(submitted)} {}

    std::string path;
    std::string payload;
    std::string format;
};

// Whether a path is "/" or one or more '/'-led levels, none empty, as
// boundary.h defines. Nothing else is interpreted, so ".." and case pass as
// they are.
bool valid_path(const char* path) noexcept {
    if (path == nullptr || *path != '/') {
        return false;
    }
    const std::string_view text{path};
    if (text == "/") {
        return true;
    }
    for (std::size_t at = 1; at < text.size(); ++at) {
        const bool empty_level = text[at] == '/' && text[at - 1] == '/';
        if (empty_level || (text[at] != '/' && !unreserved(text[at]))) {
            return false;
        }
    }
    return text.back() != '/';
}

// A submission names a command at a valid path, and a payload with bytes says
// where they are.
bool well_formed(const phalanx_command_decl* command, const phalanx_payload* payload) noexcept {
    return command != nullptr && valid_path(command->path) &&
           (payload == nullptr || payload->data != nullptr || payload->size == 0);
}

// Whether a payload's data and format tag together hold at most `limit` bytes,
// the tag counted without its terminating '\0'. A null payload is empty. The
// size is compared before anything is read, and the tag is read only up to the
// first byte past the limit, so an oversized payload is never read in full.
bool within_limit(const phalanx_payload* payload, std::size_t limit) noexcept {
    if (payload == nullptr) {
        return true;
    }
    if (payload->size > limit) {
        return false;
    }
    if (payload->format == nullptr) {
        return true;
    }
    const std::size_t room = limit - payload->size;
    for (std::size_t at = 0; payload->format[at] != '\0'; ++at) {
        if (at == room) {
            return false;
        }
    }
    return true;
}

bool absent(const char* text) noexcept { return text == nullptr || *text == '\0'; }

// Null or "" for none, or else a valid name.
bool valid_optional_name(const char* name) noexcept { return absent(name) || valid_name(name); }

// Whether text is exactly three valid names joined by ':', as in
// "Phalanx:module-manager:start".
bool fully_qualified(std::string_view text) noexcept {
    std::size_t parts = 0;
    for (std::size_t start = 0;; ++parts) {
        const auto end = std::min(text.find(':', start), text.size());
        const auto part = text.substr(start, end - start);
        if (part.empty() || !std::ranges::all_of(part, unreserved)) {
            return false;
        }
        if (end == text.size()) {
            return parts == 2;
        }
        start = end + 1;
    }
}

// Null or "" for none, a bare name in the declaring module, or
// "provider:module:observer" for an observer of any module.
bool valid_reference(const char* reference) noexcept {
    return absent(reference) || valid_name(reference) || fully_qualified(reference);
}

// A registration declares an observer at a valid path with a function to run,
// and only valid names. The declaration is checked before it is read, so a null
// one is never dereferenced, and the worker never calls a null function; it is
// checked before anything is locked or copied, so a refusal leaves nothing.
bool well_formed(const phalanx_observer_decl* observer) noexcept {
    return observer != nullptr && observer->run != nullptr && valid_path(observer->path) &&
           valid_optional_name(observer->observer_name) && valid_reference(observer->run_before) &&
           valid_reference(observer->run_after);
}

// The declared stage, or nothing when it is none of the stages. A module built
// in C can store any value of the enum's integer type there, and loading one
// outside the enum as phalanx_stage is undefined in C++, so only its bytes are
// read, and the stage returned comes from stage_order. Assumes the C compiler
// gives the enum the same size as the C++ one, as GCC, Clang and MSVC do.
std::optional<phalanx_stage> declared_stage(const phalanx_observer_decl& observer) noexcept {
    using raw_stage = std::underlying_type_t<phalanx_stage>;
    raw_stage raw{};
    std::memcpy(&raw, &observer.stage, sizeof raw);
    for (const auto stage : stage_order) {
        if (static_cast<raw_stage>(stage) == raw) {
            return stage;
        }
    }
    return std::nullopt;
}

// Whether either one's declarations put `first` before `second`.
bool runs_before(const ordering& first, const ordering& second) noexcept {
    return (first.before != no_name && first.before == second.name) ||
           (second.after != no_name && second.after == first.name);
}

// The observers not yet run that `from` leads to by following declarations:
// forwards to those it runs before, or backwards to those it runs after.
std::vector<bool> reachable(std::span<const covering> tied, const std::vector<bool>& done,
                            std::size_t from, bool forwards) {
    std::vector<bool> seen(tied.size(), false);
    std::vector<std::size_t> pending{from};
    while (!pending.empty()) {
        const auto at = pending.back();
        pending.pop_back();
        for (std::size_t other = 0; other < tied.size(); ++other) {
            const auto& first = tied[forwards ? at : other].order;
            const auto& second = tied[forwards ? other : at].order;
            if (!done[other] && !seen[other] && other != at && runs_before(first, second)) {
                seen[other] = true;
                pending.push_back(other);
            }
        }
    }
    return seen;
}

// Whether `candidate` heads a conflict: every observer not yet run that must
// run before it also waits on it, so running it first breaks only declarations
// inside the conflict.
bool heads_conflict(std::span<const covering> tied, const std::vector<bool>& done,
                    std::size_t candidate) {
    const auto before = reachable(tied, done, candidate, false);
    const auto after = reachable(tied, done, candidate, true);
    for (std::size_t index = 0; index < tied.size(); ++index) {
        if (before[index] && !after[index]) {
            return false;
        }
    }
    return true;
}

// The next observer to run: the earliest registered whose predecessors have
// all run or, when declarations conflict, the earliest registered that heads a
// conflict, so no observer is ever dropped. `tied.size()` once all have run.
std::size_t next_to_run(std::span<const covering> tied, const std::vector<std::size_t>& waiting,
                        const std::vector<bool>& done) {
    for (std::size_t index = 0; index < tied.size(); ++index) {
        if (!done[index] && waiting[index] == 0) {
            return index;
        }
    }
    for (std::size_t index = 0; index < tied.size(); ++index) {
        if (!done[index] && heads_conflict(tied, done, index)) {
            return index;
        }
    }
    return tied.size();
}

// How many observers each observer waits on, by the declarations.
std::vector<std::size_t> count_waiting(std::span<const covering> tied) {
    std::vector<std::size_t> waiting(tied.size(), 0);
    for (std::size_t first = 0; first < tied.size(); ++first) {
        for (std::size_t second = 0; second < tied.size(); ++second) {
            if (first != second && runs_before(tied[first].order, tied[second].order)) {
                ++waiting[second];
            }
        }
    }
    return waiting;
}

// Appends observers that path depth leaves tied, in the order their
// declarations give. Among observers free to run next, the earliest registered
// runs first. When declarations conflict, the earliest registered observer
// heading the conflict runs first, and the other declarations still hold.
// Quadratic in the number of tied observers when nothing conflicts; breaking a
// conflict costs up to cubic time, once per conflict, so quartic at worst.
// With no declarations it keeps registration order at linear cost.
void append_in_declared_order(std::span<const covering> tied, std::vector<observer_call>& calls) {
    const auto declares = [](const covering& entry) {
        return entry.order.before != no_name || entry.order.after != no_name;
    };
    if (std::ranges::none_of(tied, declares)) {
        std::ranges::transform(tied, std::back_inserter(calls), &covering::call);
        return;
    }
    auto waiting = count_waiting(tied);
    std::vector<bool> done(tied.size(), false);
    for (auto next = next_to_run(tied, waiting, done); next < tied.size();
         next = next_to_run(tied, waiting, done)) {
        done[next] = true;
        calls.push_back(tied[next].call);
        for (std::size_t later = 0; later < tied.size(); ++later) {
            if (!done[later] && runs_before(tied[next].order, tied[later].order)) {
                --waiting[later];
            }
        }
    }
}

// An observer applies to its path and every path below it. Checking for '/'
// after the observer's path keeps /chat from covering /chatroom; the root path
// already ends in '/', so it needs its own case to cover everything.
bool covers(std::string_view observed, std::string_view path) noexcept {
    if (observed == "/") {
        return true;
    }
    return path.starts_with(observed) &&
           (path.size() == observed.size() || path[observed.size()] == '/');
}

} // namespace

class instance::state {
  public:
    explicit state(std::size_t payload_limit)
        : payload_limit_{payload_limit}, worker_{[this] { work(); }} {}

    connection connect(const phalanx_module_info& info);
    void stop();

  private:
    // What a module's opaque handle points to, so the C entry points find
    // their instance, and the provider and name that qualify its observers'
    // names.
    struct module_record {
        module_record(state* instance, const phalanx_module_info& info)
            : owner{instance}, surface{this, &register_observer, &submit}, provider{info.provider},
              name{info.name} {}

        state* owner;
        phalanx_module_surface surface;
        std::string provider;
        std::string name;
    };

    bool taken(const phalanx_module_info& info) const noexcept;

    static phalanx_register_result
    register_observer(void* module, const phalanx_observer_decl* declared) noexcept;
    static phalanx_submit_result submit(void* module, const phalanx_command_decl* command,
                                        const phalanx_payload* payload) noexcept;

    void add_observer(module_record& module, const phalanx_observer_decl& declared,
                      phalanx_stage stage);
    name_id intern(const module_record& module, const char* name);
    phalanx_submit_result enqueue(const char* path, const phalanx_payload* payload);
    const queued_command* next();
    void finish();
    void pause();
    bool stopping();
    void matching(const std::string& path, phalanx_stage stage, std::vector<observer_call>& calls);
    [[nodiscard]] bool run_stage(const std::string& path, phalanx_stage stage,
                                 const phalanx_command_surface& command);
    void work();

    std::mutex mutex_;
    std::condition_variable ready_;
    std::deque<queued_command> commands_;
    std::deque<observer> observers_;
    std::vector<std::unique_ptr<module_record>> modules_;
    // Every fully qualified observer name seen so far, by any module, so a
    // declaration can name an observer of a module that connects later.
    std::map<std::string, name_id, std::less<>> names_;
    name_id next_name_ = 0;
    bool stopping_ = false;
    // Set before the worker starts and never changed, so submit reads it
    // from any thread without the lock. Const keeps it that way; the check
    // guards copy and move assignment, which a type holding a mutex never has.
    // NOLINTNEXTLINE(cppcoreguidelines-avoid-const-or-ref-data-members)
    const std::size_t payload_limit_;
    std::thread worker_; // Last, so it starts only once everything it uses exists.
};

connection instance::state::connect(const phalanx_module_info& info) {
    const auto result = check_module(info);
    if (result != connect_result::accepted) {
        return {result, nullptr};
    }
    // Built before the lock, so a failed allocation leaves nothing behind. The
    // check and the insert share one lock, so two modules connecting with the
    // same provider and name at once can never both be accepted.
    auto record = std::make_unique<module_record>(this, info);
    const std::scoped_lock lock{mutex_};
    if (taken(info)) {
        return {connect_result::name_taken, nullptr};
    }
    const auto& kept = modules_.emplace_back(std::move(record));
    return {result, &kept->surface};
}

// Whether a connected module already has this provider and name. Called with
// the lock held.
bool instance::state::taken(const phalanx_module_info& info) const noexcept {
    return std::ranges::any_of(modules_, [&info](const auto& module) {
        return module->provider == info.provider && module->name == info.name;
    });
}

void instance::state::stop() {
    {
        const std::scoped_lock lock{mutex_};
        stopping_ = true;
    }
    ready_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

// Noexcept because it is called from C: an observer the framework cannot
// allocate is refused instead of unwinding into the module. The declaration is
// checked before anything is copied, so a refused observer is never stored and
// never runs, and its stage is read only through declared_stage.
phalanx_register_result
instance::state::register_observer(void* module, const phalanx_observer_decl* declared) noexcept {
    if (module == nullptr || !well_formed(declared)) {
        return PHALANX_REGISTER_REFUSED;
    }
    const auto stage = declared_stage(*declared);
    if (!stage) {
        return PHALANX_REGISTER_REFUSED;
    }
    auto& record = *static_cast<module_record*>(module);
    try {
        record.owner->add_observer(record, *declared, *stage);
        return PHALANX_REGISTER_ACCEPTED;
    } catch (const std::bad_alloc&) {
        return PHALANX_REGISTER_REFUSED;
        // GCOVR_EXCL_START: needs more names or observers than a std::map or std::deque can hold
    } catch (const std::length_error&) {
        return PHALANX_REGISTER_REFUSED;
    }
    // GCOVR_EXCL_STOP
}

// Builds the observer in place in the list, under the lock, so that nothing is
// moved after it is copied. If an allocation fails, the list is left as it
// was; names already interned stay, naming no observer, which has no effect.
void instance::state::add_observer(module_record& module, const phalanx_observer_decl& declared,
                                   phalanx_stage stage) {
    const std::scoped_lock lock{mutex_};
    const ordering order{intern(module, declared.observer_name),
                         intern(module, declared.run_before), intern(module, declared.run_after)};
    observers_.emplace_back(declared.path, stage, observer_call{declared.run, declared.user_data},
                            order);
}

// The id of a fully qualified observer name, allocated on first use so a
// declaration can name an observer registered later, in any module. Null and
// "" mean no name. A bare name is qualified with the declaring module's
// provider and name; a name with ':' is already fully qualified, since
// well_formed allows no other form. The key is built in one string, from its
// first part, and copied into the table, never default-constructed or moved:
// MSVC's debug library allocates even in those noexcept constructors, where a
// failure could only end the process. Called with the lock held.
name_id instance::state::intern(const module_record& module, const char* name) {
    const std::string_view text = name == nullptr ? std::string_view{} : std::string_view{name};
    if (text.empty()) {
        return no_name;
    }
    const bool bare = text.find(':') == std::string_view::npos;
    std::string qualified{bare ? std::string_view{module.provider} : text};
    if (bare) {
        qualified.append(1, ':').append(module.name).append(1, ':').append(text);
    }
    const auto [entry, added] = names_.try_emplace(qualified, next_name_);
    if (added) {
        ++next_name_;
    }
    return entry->second;
}

// Noexcept because it is called from C: a submission the framework cannot
// allocate is refused instead of unwinding into the module. A payload over the
// limit is refused before the lock is taken or anything is copied.
phalanx_submit_result instance::state::submit(void* module, const phalanx_command_decl* command,
                                              const phalanx_payload* payload) noexcept {
    if (module == nullptr || !well_formed(command, payload)) {
        return PHALANX_SUBMIT_REFUSED;
    }
    auto& owner = *static_cast<module_record*>(module)->owner;
    if (!within_limit(payload, owner.payload_limit_)) {
        return PHALANX_SUBMIT_REFUSED;
    }
    try {
        return owner.enqueue(command->path, payload);
    } catch (const std::bad_alloc&) {
        return PHALANX_SUBMIT_REFUSED;
        // GCOVR_EXCL_START: needs a payload larger than a std::string can hold, which no buffer is
    } catch (const std::length_error&) {
        return PHALANX_SUBMIT_REFUSED;
    }
    // GCOVR_EXCL_STOP
}

// Builds the command in place in the queue, under the lock, so that nothing is
// moved after it is copied. If any allocation fails, the queue is left as it
// was and the exception reaches submit.
phalanx_submit_result instance::state::enqueue(const char* path, const phalanx_payload* payload) {
    {
        const std::scoped_lock lock{mutex_};
        if (stopping_) {
            return PHALANX_SUBMIT_REFUSED;
        }
        commands_.emplace_back(path, payload);
    }
    ready_.notify_one();
    return PHALANX_SUBMIT_ACCEPTED;
}

// Waits for the next command and returns it where it is queued, or null once
// stopping and nothing is left, so every command already accepted reaches the
// worker. It is never moved or copied out; see queued_command. Submissions only
// add at the back, which leaves a reference to the front valid, and only the
// worker removes it, so it is read without the lock.
const queued_command* instance::state::next() {
    std::unique_lock lock{mutex_};
    ready_.wait(lock, [this] { return stopping_ || !commands_.empty(); });
    return commands_.empty() ? nullptr : &commands_.front();
}

// Removes the command next returned, once the worker is done with it.
void instance::state::finish() {
    const std::scoped_lock lock{mutex_};
    commands_.pop_front();
}

// Waits before the worker tries again, without holding the lock, so modules
// can still submit and register. A stop ends the wait early. Allocates nothing.
void instance::state::pause() {
    std::unique_lock lock{mutex_};
    ready_.wait_for(lock, retry_wait, [this] { return stopping_; });
}

bool instance::state::stopping() {
    const std::scoped_lock lock{mutex_};
    return stopping_;
}

// Resolves one stage's observers for a path. Copied out under the lock, so
// observers run without holding it. The observers covering one path are all
// prefixes of it, so the length of an observer's path is its depth, and sorting
// by it runs ancestors first. Observers of equal depth share a path, and their
// declarations order them.
void instance::state::matching(const std::string& path, phalanx_stage stage,
                               std::vector<observer_call>& calls) {
    // Sized, here and in run_stage, because MSVC's debug library allocates even
    // in a vector's noexcept default constructor, where a failure could only end
    // the process.
    std::vector<covering> found(0);
    {
        const std::scoped_lock lock{mutex_};
        for (const auto& candidate : observers_) {
            if (candidate.stage == stage && covers(candidate.path, path)) {
                found.push_back({candidate.path.size(), candidate.order, candidate.call});
            }
        }
    }
    std::ranges::stable_sort(found, {}, &covering::depth);
    calls.reserve(found.size());
    for (auto group = found.begin(); group != found.end();) {
        const auto depth = group->depth;
        const auto end = std::find_if(
            group, found.end(), [depth](const covering& entry) { return entry.depth != depth; });
        append_in_declared_order({group, end}, calls);
        group = end;
    }
}

// Running out of memory while resolving a stage's observers is not passed on:
// none of them has run yet, so the worker pauses, takes no other command, and
// resolves the stage again until it succeeds.
// Skipping it instead would run later stages without its checks. Only the
// resolving is retried, never an observer.
// Once the instance is stopping, a stage gets one more attempt at most, so that
// stop returns even if memory never comes back: false means the stage could not
// be resolved and none of its observers ran.
bool instance::state::run_stage(const std::string& path, phalanx_stage stage,
                                const phalanx_command_surface& command) {
    std::optional<std::vector<observer_call>> calls;
    for (;;) {
        const bool last_attempt = stopping();
        try {
            matching(path, stage, calls.emplace(0));
            break;
        } catch (const std::bad_alloc&) {
            if (last_attempt) {
                return false;
            }
            pause();
        }
    }
    for (const auto& found : *calls) {
        found.run(&command, found.user_data);
    }
    return true;
}

// Each stage resolves its observers as it starts, so an observer registered
// mid-command can take part only in a later stage. The command stays queued
// until its last stage ends, which keeps every observer's view of the payload
// valid during its call.
void instance::state::work() {
    while (const auto* command = next()) {
        const phalanx_payload payload{command->payload.data(), command->payload.size(),
                                      command->format.c_str()};
        const phalanx_command_surface surface{&payload};
        for (const auto stage : stage_order) {
            // A command whose stage cannot be resolved has failed: no later
            // stage runs, as it would run without that stage's checks.
            if (!run_stage(command->path, stage, surface)) {
                break;
            }
        }
        finish();
    }
}

instance::instance(const instance_options& options)
    : state_{std::make_unique<state>(options.payload_limit)} {}

instance::~instance() { stop(); }

connection instance::connect(const phalanx_module_info& info) { return state_->connect(info); }

void instance::stop() { state_->stop(); }

} // namespace phalanx
