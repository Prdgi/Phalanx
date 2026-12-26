// Makes allocations fail on purpose, for tests that check what the framework
// does when it runs out of memory. Linking failing_allocation.cpp replaces the
// global operator new of the whole test executable, so only the allocation
// test suites link it.
#pragma once

#include <cstddef>
#include <limits>

namespace phalanx_tests {

/**
 * While it lives, lets the calling thread's next allocations succeed, up to a
 * count, and makes the ones after them throw std::bad_alloc: all of them, or
 * only so many before allocations succeed again. Other threads allocate as
 * usual, so one created on an instance's worker affects only the worker. It is
 * created, asked and destroyed on one thread.
 */
class failing_allocations {
  public:
    /// @param succeeding How many allocations succeed before they start to fail.
    /// @param failing How many allocations then fail before the rest succeed;
    /// every one of them when omitted.
    explicit failing_allocations(
        std::size_t succeeding,
        std::size_t failing = std::numeric_limits<std::size_t>::max()) noexcept;
    /// Lets every allocation on the calling thread succeed again.
    ~failing_allocations();
    failing_allocations(const failing_allocations&) = delete;
    failing_allocations& operator=(const failing_allocations&) = delete;
    failing_allocations(failing_allocations&&) = delete;
    failing_allocations& operator=(failing_allocations&&) = delete;

    /// @return Whether any allocation has failed since it was created.
    [[nodiscard]] bool failed() const noexcept;
};

/// What a sweep of allocation failures saw.
struct sweep_result {
    /// Attempts in which an allocation failed and the call was refused.
    std::size_t refused = 0;
    /// Attempts in which an allocation failed and the call was still accepted.
    std::size_t accepted_despite_failure = 0;
    /// Whether the last attempt, in which no allocation failed, was accepted.
    bool accepted_in_the_end = false;
};

/**
 * Calls @p attempt with the calling thread's first 0, 1, 2, ... allocations
 * succeeding and the rest failing, until an attempt makes no allocation fail.
 * So every allocation the call makes fails once, in turn. @p attempt makes the
 * call under test and nothing else, and returns whether it was accepted.
 */
template <class Attempt> sweep_result sweep_allocation_failures(Attempt attempt) {
    sweep_result result;
    for (std::size_t succeeding = 0;; ++succeeding) {
        bool accepted = false;
        bool failed = false;
        {
            const failing_allocations failing{succeeding};
            accepted = attempt();
            failed = failing.failed();
        }
        if (!failed) {
            result.accepted_in_the_end = accepted;
            return result;
        }
        if (accepted) {
            ++result.accepted_despite_failure;
        } else {
            ++result.refused;
        }
    }
}

} // namespace phalanx_tests
