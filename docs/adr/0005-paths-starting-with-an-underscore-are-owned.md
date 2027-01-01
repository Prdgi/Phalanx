# Paths starting with an underscore belong to a provider or module

A path whose first level starts with `_` is owned by the provider that level names, and when the next level also starts with `_`, by that provider's module of that name. So `/_acme` and `/_acme/history` belong to the provider `acme`, and `/_acme/_chat/say` belongs to its module `chat`. Ownership restricts one end of the path and leaves the other open:

| Path | Who may send | Who may receive |
|---|---|---|
| `/_acme/_chat/say` | any module | only `acme:chat` |
| `/_acme/history` | any module | any module of `acme` |
| `@_acme/_chat/said` | only `acme:chat` | any module |
| `@_acme/joined` | any module of `acme` | any module |

The restricted end is the one there is normally one of. A command usually has many submitters and one module meant to handle it, so its receiver is protected; an event has one sender and many listeners, so its sender is. The framework refuses an observer, or an event, from any other module. `_` has no special meaning in any other level, so `/chat/_x` is an ordinary path.

The usual path rule holds within owned paths: an observer on `/_acme` also receives commands to `/_acme/_chat/say`. The root is the exception for commands: an observer on `/` does not receive a command whose path is owned, or any module could register there and read it. A listener on `@` does receive owned events, because listening to them is open to every module.

The provider and name `phalanx:framework` are reserved, so a module that uses them is refused, and `/_phalanx/_framework` and `@_phalanx/_framework` belong to the framework itself. It gives diagnostics on request at the first and sends its own events on the second.

We considered protecting the sender on command paths too, so that one rule covered both. Events already serve a module that announces something, which left that rule few uses, and it could not offer what an ordinary path lacks: a command that only the intended module receives, such as one carrying a password, or a request that no second module should also act on. We also considered one reserved prefix for the framework alone, but modules need the same protection.

## Consequences

Other modules cannot check, log or audit the commands on an owned path, so its Gate and Conclude observers must come from the module or provider it names. That includes a permissions or audit module that observes `/`.

Any module can submit to an owned path, so one that must know who is calling checks the submitting module the framework stamps on the command (#9).

Modules of one provider are not protected from each other: any of them can observe `/_acme` and receive what is sent to `/_acme/_chat`.

Ownership rests on the provider and name a module gives when it connects, and the framework accepts the modules it is given. It prevents mistakes and casual interference, and like all isolation inside one process it is logical, not a security boundary. Checking that a module really comes from its provider is left to `module-manager`.
