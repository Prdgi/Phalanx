# The framework routes commands and events and nothing else; everything else is a module

Phalanx only routes commands to observers and events to listeners (ADR 0004). It has no knowledge of any particular use case and no built-in clock, network connections, identity or permissions, and it starts no work by itself: anything that needs to reach a user or a timer-driven process does so by passing a command or an event into the framework. Each of those capabilities is provided by a module, including the management of modules themselves, which a core module provides.

The one subject the framework speaks about is itself. It sends events about what it observes, such as a failure mark, and gives diagnostics on request, such as how many events were dropped, because no module can know these things for it. It does both on its own paths (ADR 0005).

We chose this over a framework with built-in scheduling and push delivery so that Phalanx stays small, remains agnostic of its running environment, and can serve any use case rather than a single market.

## Consequences

Anyone building on Phalanx must supply or pick modules for time, connections and identity. Nothing in the framework or its documentation may assume a particular domain.
