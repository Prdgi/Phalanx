# Names and paths ignore case

Provider, module and observer names are the same name whatever their case, so `Phalanx:module-manager` and `phalanx:Module-Manager` are one module, and an instance refuses the second. The framework converts names to lowercase internally. Paths are matched the same way, for commands and events alike: an observer on `/chat` receives a command sent to `/Chat`. Only `A` to `Z` are affected, since names and paths hold no other letters.

Matching never changes the path itself. Observers and listeners can read the path as it was sent, in its original spelling, so a level can carry data in which case matters, such as an identifier.

This replaces comparing names and paths byte for byte. Under that rule, a module could take a name that differs from another's only in case and be mistaken for it, and a command with a capital out of place reached no observer, with nothing to say why. We also considered accepting lowercase only, which needs no conversion, but it would refuse the provider name `Phalanx` that our own modules use and leave no room for case-sensitive data in a path.

## Consequences

Two paths that differ only in case cannot reach different observers. An observer that needs to tell them apart reads the path.

Letting observers read the path adds a field to the command surface, which raises the boundary version (ADR 0003).
