// Makes allocations fail on an instance's worker thread while it processes a
// command, for tests that check what becomes of that command and of the ones
// after it.
#pragma once

#include <cstddef>
#include <string>

namespace phalanx_tests {

/// Which allocations fail on the worker, and for how many commands.
struct worker_failures {
    /// How many allocations succeed, once the first target command is next.
    std::size_t succeeding = 0;
    /// How many allocations then fail before the rest succeed.
    std::size_t failing = 1;
    /// How many target commands are submitted.
    std::size_t targets = 1;
};

/// What the worker did with the commands it was given.
struct worker_run {
    /// A letter for each observer of the target commands, in the order they
    /// ran. See full_run.
    std::string order;
    /// How often the observer of the command after the targets ran.
    int later_runs = 0;
    /// Whether any allocation failed on the worker.
    bool failed = false;
};

/// The order one target command's observers run in when nothing cuts it short:
/// "g" at Gate, "p" at Prepare, five at Handle and "c" at Conclude. At Handle
/// "b" is registered before "a" but declares run_after "a", and "x" and "y"
/// each declare that they run before the other, so ordering them takes every
/// step the framework has.
inline constexpr const char* full_run = "gpabxyzc";

/**
 * Creates an instance, submits the target commands and then one more, lets the
 * chosen allocations fail on its worker from the first target command until one
 * of them runs in full, and stops it.
 */
worker_run run_on_worker(const worker_failures& failures);

} // namespace phalanx_tests
