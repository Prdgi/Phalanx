#include <phalanx/instance.hpp>

#include <algorithm>
#include <array>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

// Defined so that observers get a real object; it gains entries as the command
// surface grows.
struct phalanx_command_surface {};

namespace phalanx {

namespace {

// What the worker needs to run an observer, without its path, so a command
// that reaches many observers copies no strings under the lock.
struct observer_call {
    phalanx_observer_fn run;
    void* user_data;
};

struct observer {
    std::string path;
    phalanx_stage stage;
    observer_call call;
};

constexpr std::array stage_order{PHALANX_STAGE_GATE, PHALANX_STAGE_PREPARE, PHALANX_STAGE_HANDLE,
                                 PHALANX_STAGE_CONCLUDE};

// An observer that covers a command's path, with how deep its own path is.
struct covering {
    std::size_t depth;
    observer_call call;
};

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
    state() : worker_{[this] { work(); }} {}

    connection connect(const phalanx_module_info& info);
    void stop();

  private:
    // What a module's opaque handle points to, so the C entry points find
    // their instance.
    struct module_record {
        state* owner;
        phalanx_module_surface surface;
    };

    static void register_observer(void* module, const phalanx_observer_decl* declared);
    static phalanx_submit_result submit(void* module, const char* path);

    phalanx_submit_result enqueue(const char* path);
    bool next(std::string& path);
    std::vector<observer_call> matching(const std::string& path, phalanx_stage stage);
    void run_stage(const std::string& path, phalanx_stage stage,
                   const phalanx_command_surface& command);
    void work();

    std::mutex mutex_;
    std::condition_variable ready_;
    std::deque<std::string> commands_;
    std::vector<observer> observers_;
    std::vector<std::unique_ptr<module_record>> modules_;
    bool stopping_ = false;
    std::thread worker_; // Last, so it starts only once everything it uses exists.
};

connection instance::state::connect(const phalanx_module_info& info) {
    const auto result = check_module(info);
    if (result != connect_result::accepted) {
        return {result, nullptr};
    }
    const std::scoped_lock lock{mutex_};
    auto& record = modules_.emplace_back(std::make_unique<module_record>());
    record->owner = this;
    record->surface = {record.get(), &register_observer, &submit};
    return {result, &record->surface};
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

void instance::state::register_observer(void* module, const phalanx_observer_decl* declared) {
    auto& owner = *static_cast<module_record*>(module)->owner;
    observer added{declared->path, declared->stage, {declared->run, declared->user_data}};
    const std::scoped_lock lock{owner.mutex_};
    owner.observers_.push_back(std::move(added));
}

phalanx_submit_result instance::state::submit(void* module, const char* path) {
    return static_cast<module_record*>(module)->owner->enqueue(path);
}

phalanx_submit_result instance::state::enqueue(const char* path) {
    {
        const std::scoped_lock lock{mutex_};
        if (stopping_) {
            return PHALANX_SUBMIT_REFUSED;
        }
        commands_.emplace_back(path);
    }
    ready_.notify_one();
    return PHALANX_SUBMIT_ACCEPTED;
}

// Waits for the next command. False once stopping and nothing is left, so
// commands already accepted are always processed.
bool instance::state::next(std::string& path) {
    std::unique_lock lock{mutex_};
    ready_.wait(lock, [this] { return stopping_ || !commands_.empty(); });
    if (commands_.empty()) {
        return false;
    }
    path = std::move(commands_.front());
    commands_.pop_front();
    return true;
}

// Resolves one stage's observers for a path. Copied out under the lock, so
// observers run without holding it. The observers covering one path are all
// prefixes of it, so the length of an observer's path is its depth, and sorting
// by it runs ancestors first.
std::vector<observer_call> instance::state::matching(const std::string& path, phalanx_stage stage) {
    std::vector<covering> found;
    {
        const std::scoped_lock lock{mutex_};
        for (const auto& candidate : observers_) {
            if (candidate.stage == stage && covers(candidate.path, path)) {
                found.push_back({candidate.path.size(), candidate.call});
            }
        }
    }
    std::ranges::stable_sort(found, {}, &covering::depth);
    std::vector<observer_call> calls;
    calls.reserve(found.size());
    for (const auto& entry : found) {
        calls.push_back(entry.call);
    }
    return calls;
}

void instance::state::run_stage(const std::string& path, phalanx_stage stage,
                                const phalanx_command_surface& command) {
    for (const auto& found : matching(path, stage)) {
        found.run(&command, found.user_data);
    }
}

// Each stage resolves its observers as it starts, so an observer registered
// mid-command can take part only in a later stage.
void instance::state::work() {
    std::string path;
    while (next(path)) {
        const phalanx_command_surface command{};
        for (const auto stage : stage_order) {
            run_stage(path, stage, command);
        }
    }
}

instance::instance() : state_{std::make_unique<state>()} {}

instance::~instance() { stop(); }

connection instance::connect(const phalanx_module_info& info) { return state_->connect(info); }

void instance::stop() { state_->stop(); }

} // namespace phalanx
