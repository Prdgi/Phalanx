#include <phalanx/instance.hpp>
#include <phalanx/names.hpp>

#include <algorithm>
#include <array>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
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

// Submitted bytes, or "" for none. Built straight into the caller's string from
// a pointer, so it is never moved; see queued_command.
std::string bytes_of(const void* data, std::size_t size) {
    if (data == nullptr) {
        return std::string{""};
    }
    return {static_cast<const char*>(data), size};
}

// A submitted payload's bytes, or "" for none, built like bytes_of. Not written
// with ?:, whose result MSVC 2022 moves.
std::string data_of(const phalanx_payload* payload) {
    if (payload == nullptr) {
        return std::string{""};
    }
    return bytes_of(payload->data, payload->size);
}

// A submitted payload's format, or "" for none, built like bytes_of.
std::string format_of(const phalanx_payload* payload) {
    return std::string{payload == nullptr || payload->format == nullptr ? "" : payload->format};
}

// The framework's own copy of a metadata entry. Its data, like a payload's, is
// never null.
struct kept_entry {
    explicit kept_entry(const phalanx_metadata_entry& submitted)
        : name{submitted.name}, data{bytes_of(submitted.data, submitted.size)} {}

    std::string name;
    std::string data;
};

// A command as it waits in the queue: the framework's own copy of what was
// submitted, so the submitter's buffers need not outlive the submission. The
// payload is a std::string, whose data() is never null, so an observer always
// gets a valid pointer, even for an empty payload.
struct queued_command {
    // Copies a well-formed submission. Each string is built from a pointer,
    // never default-constructed or moved: MSVC's debug library allocates even
    // in those noexcept constructors, where a failure could only end the
    // process.
    // The lists of entries are built from values or a size for the same reason,
    // and a kept entry is built in place and never moved.
    queued_command(std::uint64_t given_id, const char* submitted_by,
                   const phalanx_command_decl& command, const phalanx_payload* submitted)
        : id{given_id}, submitter{submitted_by}, path{command.path}, payload{data_of(submitted)},
          format{format_of(submitted)},
          kept(command.entries, command.entries + command.entry_count),
          entries(command.entry_count) {
        std::ranges::transform(kept, entries.begin(), [](const kept_entry& entry) {
            return phalanx_metadata_entry{entry.name.c_str(), entry.data.data(), entry.data.size()};
        });
    }
    // Never copied or moved: entries points into kept.
    queued_command(const queued_command&) = delete;
    queued_command& operator=(const queued_command&) = delete;
    queued_command(queued_command&&) = delete;
    queued_command& operator=(queued_command&&) = delete;
    ~queued_command() = default;

    std::uint64_t id;
    // Points into the submitting module's record, which must outlive every
    // command it queued and never change the string, so that the worker reads
    // it without the lock.
    const char* submitter;

    std::string path;
    std::string payload;
    std::string format;
    std::vector<kept_entry> kept;
    std::vector<phalanx_metadata_entry> entries; // As observers read them.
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

// The length of a text that holds at most `room` bytes without its terminating
// '\0', or nothing when it is longer. Read only up to the first byte past
// `room`.
std::optional<std::size_t> length_within(const char* text, std::size_t room) noexcept {
    for (std::size_t at = 0; at <= room; ++at) {
        if (text[at] == '\0') {
            return at;
        }
    }
    return std::nullopt;
}

// How much of `limit` a payload's data and format tag leave, or nothing when
// they are over it or the tag is over PHALANX_FORMAT_LIMIT. A null payload is
// empty. The size is compared before anything is read, and the tag is read only
// up to the first byte past the smaller of the two bounds, so an oversized
// payload is never read in full.
std::optional<std::size_t> room_after(const phalanx_payload* payload, std::size_t limit) noexcept {
    if (payload == nullptr) {
        return limit;
    }
    if (payload->size > limit) {
        return std::nullopt;
    }
    const std::size_t room = limit - payload->size;
    if (payload->format == nullptr) {
        return room;
    }
    const auto length =
        length_within(payload->format, std::min(room, std::size_t{PHALANX_FORMAT_LIMIT}));
    return length ? std::optional{room - *length} : std::nullopt;
}

// How much of `room` a metadata entry's name and value leave, or nothing when
// they are over it or the entry is not valid. The name's length is found before
// its bytes are checked, so it is read only up to the first byte past `room`,
// and the value is not read at all.
std::optional<std::size_t> room_after(const phalanx_metadata_entry& entry,
                                      std::size_t room) noexcept {
    if (entry.name == nullptr || (entry.data == nullptr && entry.size != 0)) {
        return std::nullopt;
    }
    const auto length = length_within(entry.name, room);
    if (!length || !valid_name(entry.name) || entry.size > room - *length) {
        return std::nullopt;
    }
    return room - *length - entry.size;
}

// Whether a command's metadata entries are few enough, each valid, no two of
// one name, and together within `room` bytes. The count is compared before any
// entry is read.
bool valid_entries(const phalanx_command_decl& command, std::size_t room) noexcept {
    if (command.entry_count > PHALANX_ENTRY_COUNT_LIMIT ||
        (command.entries == nullptr && command.entry_count != 0)) {
        return false;
    }
    const std::span entries{command.entries, command.entry_count};
    for (std::size_t index = 0; index < entries.size(); ++index) {
        const auto& entry = entries[index];
        const auto left = room_after(entry, room);
        const auto same = [&entry](const auto& earlier) {
            return same_name(earlier.name, entry.name);
        };
        if (!left || std::ranges::any_of(entries.first(index), same)) {
            return false;
        }
        room = *left;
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

// The ordering functions below and instance::state::match work out, on the
// worker, which observers run and in what order. None of them default-constructs,
// moves or returns a container: MSVC's debug library allocates even in those
// noexcept constructors, where a failure could only end the process. Built
// from a size or from values instead, every failure is a std::bad_alloc that
// run_stage catches.

// Whether either one's declarations put `first` before `second`.
bool runs_before(const ordering& first, const ordering& second) noexcept {
    return (first.before != no_name && first.before == second.name) ||
           (second.after != no_name && second.after == first.name);
}

// Marks in `seen` the observers not yet run that `from` leads to by following
// declarations: forwards to those it runs before, or backwards to those it runs
// after.
void mark_reachable(std::span<const covering> tied, const std::vector<bool>& done, std::size_t from,
                    bool forwards, std::vector<bool>& seen) {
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
}

// Whether `candidate` heads a conflict: every observer not yet run that must
// run before it also waits on it, so running it first breaks only declarations
// inside the conflict.
bool heads_conflict(std::span<const covering> tied, const std::vector<bool>& done,
                    std::size_t candidate) {
    std::vector<bool> before(tied.size(), false);
    std::vector<bool> after(tied.size(), false);
    mark_reachable(tied, done, candidate, false, before);
    mark_reachable(tied, done, candidate, true, after);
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

// Counts in `waiting` how many observers each observer waits on, by the
// declarations.
void count_waiting(std::span<const covering> tied, std::vector<std::size_t>& waiting) {
    for (std::size_t first = 0; first < tied.size(); ++first) {
        for (std::size_t second = 0; second < tied.size(); ++second) {
            if (first != second && runs_before(tied[first].order, tied[second].order)) {
                ++waiting[second];
            }
        }
    }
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
    std::vector<std::size_t> waiting(tied.size(), 0);
    count_waiting(tied, waiting);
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

// Noexcept, so that what leaves an observer is never taken for the framework's
// own lack of memory: until observers may throw
// (https://github.com/Prdgi/Phalanx/issues/12), it ends the process.
void run_all(std::span<const observer_call> calls,
             const phalanx_command_surface& command) noexcept {
    for (const auto& call : calls) {
        call.run(&command, call.user_data);
    }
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
    // their instance, the provider and name that qualify its observers' names,
    // and the submitter stamped on its commands.
    struct module_record {
        // The submitter is built in place, like the key in intern, and for the
        // same reason.
        module_record(state* instance, const phalanx_module_info& info)
            : owner{instance}, surface{this, &register_observer, &submit}, provider{info.provider},
              name{info.name}, submitter{info.provider} {
            submitter.append(1, ':').append(name);
            std::ranges::transform(submitter, submitter.begin(), detail::lowercase);
        }

        state* owner;
        phalanx_module_surface surface;
        std::string provider;
        std::string name;
        std::string submitter; // "provider:name" in lowercase, as observers read it.
    };

    bool taken(const phalanx_module_info& info) const noexcept;

    static phalanx_register_result
    register_observer(void* module, const phalanx_observer_decl* declared) noexcept;
    static phalanx_submit_result submit(void* module, const phalanx_command_decl* command,
                                        const phalanx_payload* payload) noexcept;

    void add_observer(module_record& module, const phalanx_observer_decl& declared,
                      phalanx_stage stage);
    name_id intern(const module_record& module, const char* name);
    phalanx_submit_result enqueue(const module_record& submitting,
                                  const phalanx_command_decl& command,
                                  const phalanx_payload* payload);
    std::unique_ptr<queued_command> next();
    void match(const std::string& path, phalanx_stage stage, std::vector<observer_call>& calls);
    bool run_stage(const std::string& path, phalanx_stage stage,
                   const phalanx_command_surface& command);
    void process(const queued_command& command);
    void work();

    std::mutex mutex_;
    std::condition_variable ready_;
    // By pointer, so the worker takes a command without allocating.
    std::deque<std::unique_ptr<queued_command>> commands_;
    std::deque<observer> observers_;
    std::vector<std::unique_ptr<module_record>> modules_;
    // Every fully qualified observer name seen so far, by any module, so a
    // declaration can name an observer of a module that connects later.
    std::map<std::string, name_id, std::less<>> names_;
    name_id next_name_ = 0;
    // The id of the next command accepted. Starts at 1, so that 0 is never an
    // id; 64 bits never run out in practice.
    std::uint64_t next_id_ = 1;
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
// allocate is refused instead of unwinding into the module. A payload over a
// limit, or an entry that is not valid, is refused before the lock is taken or
// anything is copied.
phalanx_submit_result instance::state::submit(void* module, const phalanx_command_decl* command,
                                              const phalanx_payload* payload) noexcept {
    if (module == nullptr || !well_formed(command, payload)) {
        return PHALANX_SUBMIT_REFUSED;
    }
    const auto& submitting = *static_cast<module_record*>(module);
    auto& owner = *submitting.owner;
    const auto room = room_after(payload, owner.payload_limit_);
    if (!room || !valid_entries(*command, *room)) {
        return PHALANX_SUBMIT_REFUSED;
    }
    try {
        return owner.enqueue(submitting, *command, payload);
    } catch (const std::bad_alloc&) {
        return PHALANX_SUBMIT_REFUSED;
        // GCOVR_EXCL_START: needs a payload or value over what a std::string holds, as no buffer is
    } catch (const std::length_error&) {
        return PHALANX_SUBMIT_REFUSED;
    }
    // GCOVR_EXCL_STOP
}

// Copies the command, stamps it and queues it under the lock, so no two commands
// get the same id. If any allocation fails, the queue is left as it was and the
// exception reaches submit.
phalanx_submit_result instance::state::enqueue(const module_record& submitting,
                                               const phalanx_command_decl& command,
                                               const phalanx_payload* payload) {
    {
        const std::scoped_lock lock{mutex_};
        if (stopping_) {
            return PHALANX_SUBMIT_REFUSED;
        }
        commands_.push_back(std::make_unique<queued_command>(next_id_, submitting.submitter.c_str(),
                                                             command, payload));
        ++next_id_;
    }
    ready_.notify_one();
    return PHALANX_SUBMIT_ACCEPTED;
}

// Waits for the next command. Null once stopping and nothing is left, so every
// command already accepted gets its turn.
std::unique_ptr<queued_command> instance::state::next() {
    std::unique_lock lock{mutex_};
    ready_.wait(lock, [this] { return stopping_ || !commands_.empty(); });
    if (commands_.empty()) {
        return nullptr;
    }
    auto command = std::move(commands_.front());
    commands_.pop_front();
    return command;
}

// Adds one stage's observers for a path to `calls`. Copied out under the lock,
// so observers run without holding it. The observers covering one path are all
// prefixes of it, so the length of an observer's path is its depth, and sorting
// by it runs ancestors first. Observers of equal depth share a path, and their
// declarations order them.
void instance::state::match(const std::string& path, phalanx_stage stage,
                            std::vector<observer_call>& calls) {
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

// False when there is no memory to work out the stage's observers, in which
// case none of them has run.
bool instance::state::run_stage(const std::string& path, phalanx_stage stage,
                                const phalanx_command_surface& command) {
    try {
        std::vector<observer_call> calls(0);
        match(path, stage, calls);
        run_all(calls, command);
        return true;
    } catch (const std::bad_alloc&) {
        return false;
        // GCOVR_EXCL_START: needs more observers than a std::vector can hold
    } catch (const std::length_error&) {
        return false;
    }
    // GCOVR_EXCL_STOP
}

// Each stage resolves its observers as it starts, so an observer registered
// mid-command can take part only in a later stage. A stage whose observers
// cannot be worked out for lack of memory ends the command: running a later
// stage could let Handle run without its Gate.
void instance::state::process(const queued_command& command) {
    const phalanx_payload payload{command.payload.data(), command.payload.size(),
                                  command.format.c_str()};
    const phalanx_metadata metadata{command.id, command.submitter, command.entries.data(),
                                    command.entries.size()};
    const phalanx_command_surface surface{&payload, &metadata};
    for (const auto stage : stage_order) {
        if (!run_stage(command.path, stage, surface)) {
            return;
        }
    }
}

// The command stays in this worker's hands until it is processed, which keeps
// every observer's view of the payload and metadata valid during its call.
void instance::state::work() {
    while (const auto command = next()) {
        process(*command);
    }
}

instance::instance(const instance_options& options)
    : state_{std::make_unique<state>(options.payload_limit)} {}

instance::~instance() { stop(); }

connection instance::connect(const phalanx_module_info& info) { return state_->connect(info); }

void instance::stop() { state_->stop(); }

} // namespace phalanx
