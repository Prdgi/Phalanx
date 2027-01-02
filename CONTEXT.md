# Phalanx

A C++20 middleware framework that routes commands to observers and events to listeners. All functionality beyond routing is provided by modules plugged into it.

## Language

**Command**:
A path, a payload and metadata, passed into the framework, which routes it to the observers that handle it.
_Avoid_: Request, message

**Event**:
A path and a payload saying that something just happened, sent by a module or the framework and routed to the listeners on its path. Nothing tells its sender whether a listener received it, and it may be dropped, so whatever must be acted on is a command instead.
_Avoid_: Notification, signal, message

**Path**:
The address of a command, such as `/chat/say`, or of an event, such as `@chat/said`, which decides which observers or listeners it reaches, whatever its case. A command's starts with `/` and an event's with `@`, and each names its levels with letters, digits, `-`, `.`, `_` or `~`, so `/`, `/chat/say` and `@chat` are paths but `chat` and `/chat/` are not. The framework refuses anything whose path is malformed.
_Avoid_: Route, topic, name

**Owned path**:
A path whose first level is `_` and a provider's name, such as `/_acme/history`, and which belongs to that provider, or to one of its modules when the next level is `_` and that module's name, as in `/_acme/_chat/say`. Only the provider or module it belongs to may observe it, if it is a command's path, or send on it, if it is an event's.
_Avoid_: Protected path, reserved path, private path

**Payload**:
The data a command or event carries, with the format tag its submitter or sender set, which the framework conveys without interpreting either. An instance refuses a command or event that is over the size limit its host set, which is far lower for events. The limit counts the payload's data and format tag together and, for a command, the names and values of its metadata entries. It also refuses a payload whose format tag alone is over 255 bytes.
_Avoid_: Body, arguments, message

**Observer**:
A handler that a module registers with the framework to handle a command. It may have a name, which other observers use to run before or after it; several observers of one module may share a name.
_Avoid_: Handler, service

**Listener**:
A function that a module registers with the framework to receive events. It receives them in order, one call at a time, from a queue of its own, and events that find that queue full are dropped for that listener alone. A call may bring several events at once, up to the number the listener declares.
_Avoid_: Handler, subscriber, callback

**Qualified name**:
An observer's name with its module's provider and name in front, as `provider:module:observer`, such as `Phalanx:module-manager:check`, by which observers of other modules run before or after it. Like the name it qualifies, it stands for every observer of that module with that name, so it does not single out one observer.
_Avoid_: Full name, FQN, address

**Follow-on command**:
A command attached to another, the original, and queued once after the original's stages finish, so that a reply or result is routed on as a new command. An observer attaches one to the command it is processing, a submitter to the command it submits, and whoever attaches it chooses its path. It inherits the original's metadata, records the original's id, and carries a read-only copy of the original's context. A fixed depth limit stops runaway chains.
_Avoid_: Callback, response, reply

**Module**:
A unit of functionality that provides observers, listeners or both, and may pass commands and events into the framework. It has a provider and a name, which together are unique within its instance, whatever their case, and a version, and the framework calls its hooks when it starts, stops and reloads. Stopping waits for its running observers and listeners to finish and keeps the state it saves; reloading replaces it with a new version that gets that state back, so two versions never run at once.
_Avoid_: Plugin, component, extension, adaptor

**Provider**:
Who supplies a module, such as `Phalanx` for the modules that ship with the framework. A module names its provider when it connects, and is known by its provider and name together, so two providers may each have a module of the same name. A provider name, like a module or observer name, is made of letters, digits, `-`, `.`, `_` or `~`, and never contains `:`. Names that differ only in case are the same name.
_Avoid_: Vendor, publisher, author, owner

**Boundary version**:
The version of the stable C surface a module was built against, raised on every change to that surface, which the module declares when it connects and the framework refuses if it does not support it. Compiled-in and loaded modules alike reach the framework through this surface, by way of a C++ wrapper.
_Avoid_: ABI version, API level, plugin version

**Core module**:
A module that ships with the framework to provide its essential services, such as managing other modules.
_Avoid_: Built-in, system module

**Stage**:
A named step of command processing, ordered by the framework, in which the observers matching a command run. The four stages, in order, are Gate (permission checks), Prepare (transforming the command), Handle (the main work) and Conclude (logging and audit). The framework refuses an observer declared in any other stage.
_Avoid_: Phase, layer, step

**Context**:
The shared store, separate from the payload, that observers read and write while a command is processed, carrying results and any failure mark to follow-on commands. Its entries are named and scoped by the module that wrote them, and only that module can change them; by convention the entry `result` holds the main outcome.
_Avoid_: State, session, environment

**Failure mark**:
A record, kept with a command while it is processed, that one of its observers failed, naming that observer and why, so that later observers can check it. An observer gets one by throwing or by marking its own failure. How a failure mark names one observer, when several may share a qualified name, is still to be settled.
_Avoid_: Error, fault, exception

**Manifest**:
A module's declarative description of what it provides to the framework and what it is permitted to do, such as the highest priority it may request.
_Avoid_: Config, descriptor, metadata

**Priority**:
The level, from Very Low through Low, Normal, High and Very High to Immediate, that decides where a command waits in the queue.
_Avoid_: Urgency, weight, rank

**Instance**:
A running copy of the framework with its own set of registered modules.
_Avoid_: Server, node, host

**Metadata**:
What a command carries beside its payload: what the framework stamps on it (the submitting module, an id unique within its instance) and what its submitter sets (its priority request, and named entries that modules agree on, such as who is calling). An entry is its submitter's claim, which the framework does not check.
_Avoid_: Headers, envelope, attributes

**Serial key**:
A metadata entry that makes commands sharing the same key run one at a time.
_Avoid_: Lock, channel, session

**Host**:
Whatever creates an instance, whether an executable, an embedding application or a parent instance, and takes part in it as a module.
_Avoid_: Launcher, runtime, main

**Diagnostic**:
Information the framework gives about itself on request, such as how many events were dropped, asked for by a command to a path under `/_phalanx/_framework`. What the framework reports as it happens, such as a failure mark or a refused submission, is an event on a path under `@_phalanx/_framework` instead.
_Avoid_: Alert, log entry, status

**Startup description**:
The text a host passes as the payload of the one start command it submits to its first instance, saying which modules to start, so that the framework never reads a file itself.
_Avoid_: Config file, boot script, launch settings

**Handover**:
The commands still waiting when an instance stops, which it gives to a core module to persist or drop instead of running them, so that stopping loses no accepted command.
_Avoid_: Leftovers, backlog, dead letters
