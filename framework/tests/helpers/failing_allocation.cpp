#include "failing_allocation.hpp"

#include <cstdlib>
#include <new>

namespace {

// The calling thread's allocation budget. Global mutable state, against the
// usual rule, because a replaced operator new has nowhere else to look; it is
// thread_local so only the thread under test is affected, and it lives only in
// the allocation test executables.
struct budget {
    bool limited = false;
    std::size_t remaining = 0;
    std::size_t failures = 0;
    bool failed = false;
};

thread_local budget this_thread; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables)

#ifdef _MSC_VER
// A failure that ends the process, such as std::terminate from a noexcept
// function, makes the MSVC debug runtime wait on an "abort() has been called"
// dialog, which hangs an unattended run. Report it as a plain failed test.
const unsigned int quiet_abort = _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif

} // namespace

namespace phalanx_tests {

failing_allocations::failing_allocations(std::size_t succeeding, std::size_t failures) noexcept {
    this_thread = {.limited = true, .remaining = succeeding, .failures = failures, .failed = false};
}

failing_allocations::~failing_allocations() { this_thread = {}; }

// A member, not static, so it reads as asking this guard what it saw.
// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
bool failing_allocations::failed() const noexcept { return this_thread.failed; }

} // namespace phalanx_tests

// Every unaligned form of operator new and delete is replaced, all on malloc
// and free, so allocations and frees stay paired even where a sanitizer
// runtime supplies the forms a test executable leaves out. The aligned forms
// keep their defaults, which pair with each other.
void* operator new(std::size_t size) {
    if (this_thread.limited) {
        if (this_thread.remaining > 0) {
            --this_thread.remaining;
        } else if (this_thread.failures > 0) {
            --this_thread.failures;
            this_thread.failed = true;
            throw std::bad_alloc{};
        }
    }
    // A zero-byte request still returns a unique pointer.
    // NOLINTNEXTLINE(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
    void* const block = std::malloc(size == 0 ? 1 : size);
    if (block == nullptr) {
        throw std::bad_alloc{};
    }
    return block;
}

void operator delete(void* block) noexcept {
    std::free(block); // NOLINT(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
}

void operator delete(void* block, std::size_t /*size*/) noexcept { operator delete(block); }

void* operator new(std::size_t size, const std::nothrow_t& /*tag*/) noexcept {
    try {
        return operator new(size);
    } catch (const std::bad_alloc&) {
        return nullptr;
    }
}

void operator delete(void* block, const std::nothrow_t& /*tag*/) noexcept {
    operator delete(block);
}

void* operator new[](std::size_t size) { return operator new(size); }

void* operator new[](std::size_t size, const std::nothrow_t& tag) noexcept {
    return operator new(size, tag);
}

void operator delete[](void* block) noexcept { operator delete(block); }

void operator delete[](void* block, std::size_t /*size*/) noexcept { operator delete(block); }

void operator delete[](void* block, const std::nothrow_t& /*tag*/) noexcept {
    operator delete(block);
}
