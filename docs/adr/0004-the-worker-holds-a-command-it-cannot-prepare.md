# The worker holds a command it cannot prepare, and retries

Before it runs a stage's observers, the worker allocates to resolve which ones they are. When that fails for lack of memory, the worker keeps the command, takes no other, waits 100 ms and resolves the same stage again, for as long as it takes. None of that stage's observers has run at that point, so retrying repeats nothing. It never skips the stage: later stages would then run without its checks, Gate's permission checks among them.

The wait holds no lock, so modules can still submit and register. So that `stop` returns even if memory never comes back, a stop ends the wait, and a stage then gets one more attempt at most. A command that still cannot be resolved has failed: none of that stage's observers, and no later stage, runs for it. Each command still waiting is treated the same way, without any wait.

We chose this over failing the command at once and then pausing: that loses the command, and each failed attempt to resume would lose another. Ending the process, as before, loses every queued command.

## Consequences

A shortage of memory delays every command behind the one being prepared. Commands submitted during it are still queued, if there is memory to copy them.

Stopping during a shortage loses accepted commands, and a command that fails partway has run its earlier stages but not Conclude, so nothing audits it. Nothing yet records the failure mark or receives the failed command; the handover and failure marks (#12) are where that belongs.

Only the framework's own allocations are covered. An observer that throws still ends the process (#12).

The 100 ms wait is fixed and private to the framework.
