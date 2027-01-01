# Events run beside commands, and may be lost

Alongside commands, Phalanx routes events. A command asks for something to be done; an event says that something just happened. An event's path starts with `@`, such as `@chat/said`, where a command's starts with `/`, and modules receive events through listeners, where they receive commands through observers. Modules and the framework can both send events. The usual path rule holds: a listener on `@chat` also receives `@chat/said`, and a listener on `@` receives every event.

An event is sent and forgotten. It has no stages, context, failure marks or follow-on commands, and nothing tells its sender whether a listener received it. A listener may still submit an ordinary command. Whoever needs stages, results or better assurance uses a command instead.

Events wait apart from commands, so they are delivered at about the same time as what caused them. Each listener receives its events in order, one call at a time, from its own queue of limited length. When that queue is full, further events are dropped for that listener alone, so a slow listener holds up neither the sender nor any other listener. How threads provide this is not part of the promise. A listener declares the most events it takes in one call: 1 means one at a time, and 0 lets the framework choose, up to all that are waiting.

The host sets the event payload limit and the length of a listener's queue when it creates an instance. The payload limit is meant to be far lower than the one for commands. Events still waiting when an instance stops are delivered before the stop completes; commands still waiting are handed over instead.

The framework sends an event when it observes something, such as a failure mark, a refused submission, or a module starting or stopping. What it can be asked about is a diagnostic instead, asked for by a command to the framework's own path (ADR 0005). Dropped events are counted, and the counts are a diagnostic: the framework never reports a drop by itself, because reporting it with another event would add to the load that caused it. A listener that fails is not reported either. A module that needs to know hands each event to a queue and thread of its own, and returns at once.

We chose this over sending diagnostics as commands, as first planned. As commands they would share a queue with the work they describe, reach every observer on `/`, and could cause further diagnostics about themselves, all to carry stages, context and results that a report of something past does not use.

## Consequences

An event can be lost, so nothing may depend on one arriving. No event is private, because any module can listen on `@`.

Better assurance is not a guarantee: an accepted command can still be cut short when memory runs out.

Reading the drop counts needs follow-on commands (#18), so until those exist drops are counted but no module can read the counts.

In C, a batch size left unset is 0, which means the framework chooses. The C++ wrapper defaults to 1, and the guide has to warn C authors.
