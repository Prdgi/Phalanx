/**
 * @file boundary.h
 * @brief The stable C surface that every module reaches the framework through.
 *
 * Compiled-in and loaded modules alike cross this surface. It must stay valid
 * C, so that modules built separately from the framework can use it.
 */
#ifndef PHALANX_BOUNDARY_H
#define PHALANX_BOUNDARY_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief The boundary version this SDK describes.
 *
 * A module declares the boundary version it was built against, and the
 * framework refuses every version but its own. Raised on every change to this
 * surface that a module built against the older header could notice: a field
 * added, removed, reordered or retyped, a function signature changed, an
 * enumerator's value or meaning changed, or a published limit changed, such as
 * #PHALANX_FORMAT_LIMIT or #PHALANX_ENTRY_COUNT_LIMIT. Pre-release included. A new reason to refuse
 * what could already be refused does not raise it. See
 * docs/adr/0003-every-change-to-the-c-surface-raises-the-boundary-version.md.
 *
 * Never changes, in any version, so that the framework can always read the
 * version before anything else: phalanx_module_info::boundary_version is the
 * first field of phalanx_module_info and an int32_t; a module's entry point
 * `phalanx_module_info_<id>(void)` returns `const phalanx_module_info*`; and
 * the framework checks the version before it reads any other field.
 */
#define PHALANX_BOUNDARY_VERSION 5

/**
 * @brief What a module declares about itself when it connects.
 *
 * A module is known by its provider and name together: no two modules of one
 * instance share both. A valid provider or module name is one or more of the
 * unreserved characters A-Z, a-z, 0-9, '-', '.', '_' and '~', the same set a
 * path level holds, so it never contains ':' or '/'. Names are compared byte
 * for byte: case matters, so "Phalanx" and "phalanx" are two providers. The
 * framework refuses a module whose provider or name is missing or not valid.
 *
 * Fields are only ever appended, and changing it raises
 * #PHALANX_BOUNDARY_VERSION, except that its first field never changes.
 */
typedef struct phalanx_module_info {
    /**
     * @brief The boundary version the module was built against: always
     * #PHALANX_BOUNDARY_VERSION, never a literal. Always the first field, and
     * always an int32_t, whatever the version.
     */
    int32_t boundary_version;
    /**
     * @brief The module's name, such as "module-manager". Never null or "",
     * and valid as phalanx_module_info describes.
     */
    const char* name;
    /** @brief The module's own version, such as "1.2.0". Never null or "". */
    const char* version;
    /**
     * @brief Who supplies the module, such as "Phalanx" for the modules that
     * ship with the framework. Never null or "", and valid as
     * phalanx_module_info describes.
     */
    const char* provider;
} phalanx_module_info;

/**
 * @brief The stages of command processing, in the order they run.
 *
 * Changing an enumerator raises #PHALANX_BOUNDARY_VERSION.
 */
typedef enum phalanx_stage {
    PHALANX_STAGE_GATE,     /**< @brief Permission checks. */
    PHALANX_STAGE_PREPARE,  /**< @brief Transforming the command. */
    PHALANX_STAGE_HANDLE,   /**< @brief The main work. */
    PHALANX_STAGE_CONCLUDE, /**< @brief Logging and audit. */
} phalanx_stage;

/**
 * @brief The most bytes a payload's format tag may hold, without its
 * terminating '\0'.
 *
 * A tag names a format, so it is short: 255 bytes fit the longest media type
 * without parameters, 127 for its type, 127 for its subtype and the '/'
 * between them (RFC 6838, section 4.2). The same for every instance. Changing
 * it raises #PHALANX_BOUNDARY_VERSION.
 */
#define PHALANX_FORMAT_LIMIT 255

/**
 * @brief A payload: the data a command carries, with the format tag its
 * submitter set. The framework conveys both without interpreting either.
 *
 * Fields are only ever appended, so that the struct can grow without moving
 * the ones already here, and each change raises #PHALANX_BOUNDARY_VERSION.
 */
typedef struct phalanx_payload {
    /**
     * @brief The payload's bytes. When submitting, may be null only when
     * #size is 0. As the framework hands it to an observer, never null.
     */
    const void* data;
    /** @brief How many bytes #data points to. */
    size_t size;
    /**
     * @brief The payload's format, such as "application/json". When
     * submitting, null or "" for none, and at most #PHALANX_FORMAT_LIMIT bytes
     * without the terminating '\0'. As the framework hands it to an
     * observer, never null, and "" when the submitter set none.
     */
    const char* format;
} phalanx_payload;

/**
 * @brief The most metadata entries a submitter may set on one command.
 *
 * The same for every instance. Changing it raises #PHALANX_BOUNDARY_VERSION.
 */
#define PHALANX_ENTRY_COUNT_LIMIT 16

/**
 * @brief One metadata entry a submitter sets on a command, such as who is
 * calling: a name that modules agree on, and a value. The framework conveys
 * both without interpreting either.
 *
 * Fields are only ever appended, so that the struct can grow without moving
 * the ones already here, and each change raises #PHALANX_BOUNDARY_VERSION.
 */
typedef struct phalanx_metadata_entry {
    /**
     * @brief The entry's name, such as "caller". Never null or "".
     *
     * A valid name is one or more of the unreserved characters A-Z, a-z, 0-9,
     * '-', '.', '_' and '~'. Names that differ only in case are the same name,
     * and no two entries of one command may share one. An observer reads the
     * name as the submitter spelled it, so it compares names ignoring the case
     * of A to Z.
     */
    const char* name;
    /**
     * @brief The value's bytes, with no alignment promised. When submitting,
     * may be null only when #size is 0. As the framework hands it to an
     * observer, never null.
     */
    const void* data;
    /** @brief How many bytes #data points to. */
    size_t size;
} phalanx_metadata_entry;

/**
 * @brief A command as a module submits it, apart from its payload.
 *
 * Initialise the whole struct, for example with `= {0}` in C, before setting
 * the fields you need: a field left unset when a later version appends it
 * holds garbage that the framework cannot detect.
 *
 * Fields are only ever appended, so that the struct can grow without moving
 * the ones already here, and each change raises #PHALANX_BOUNDARY_VERSION.
 */
typedef struct phalanx_command_decl {
    /**
     * @brief The command's path, such as "/chat/say".
     *
     * A valid path is never null and starts with '/'. It is either "/" alone
     * or one or more levels, each a '/' followed by one or more of the
     * unreserved characters A-Z, a-z, 0-9, '-', '.', '_' and '~'. So "/",
     * "/a" and "/chat/say" are valid, but "", "chat", "/chat/", "//" and
     * "/a b" are not. The framework refuses a command or an observer whose
     * path is not valid. Paths are compared byte for byte: case matters and
     * ".." has no special meaning.
     */
    const char* path;
    /**
     * @brief The metadata entries the submitter sets, #entry_count of them. May
     * be null only when #entry_count is 0.
     *
     * Every observer of the command reads them, in every stage, as they were
     * submitted and in the same order; see phalanx_metadata::entries.
     */
    const phalanx_metadata_entry* entries;
    /**
     * @brief How many entries #entries points to: at most
     * #PHALANX_ENTRY_COUNT_LIMIT.
     */
    size_t entry_count;
} phalanx_command_decl;

/**
 * @brief A command's metadata: the id and submitter the framework stamps when
 * it accepts the command, and the entries its submitter set.
 *
 * The submitter has no way to set the id or the submitter: nothing it passes to
 * phalanx_module_surface::submit carries either, and an entry named "id" or
 * "submitter" is an entry like any other.
 *
 * Only the framework creates it: an observer receives it by pointer and never
 * relies on its size. Fields are only ever appended, so that the struct can
 * grow without moving the ones already here, and each change raises
 * #PHALANX_BOUNDARY_VERSION.
 */
typedef struct phalanx_metadata {
    /**
     * @brief The command's id: never 0, and given to no other command its
     * instance accepts.
     *
     * Another instance, or the same host run again, gives the same ids to
     * other commands. Ids say nothing about the order commands were accepted
     * or run in.
     */
    uint64_t id;
    /**
     * @brief The module that submitted the command, as its provider and name
     * in lowercase, joined by ':', such as "phalanx:module-manager". Never
     * null.
     *
     * For a command submitted through phalanx_module_surface::submit, it is
     * the module whose handle the call was given, even when an observer
     * submits while it handles another module's command. Compare the whole
     * string: two providers may each have a module of the same name. Until
     * names ignore case (https://github.com/Prdgi/Phalanx/issues/98), two
     * modules whose provider and name differ only in case can both connect,
     * and have the same submitter here.
     *
     * It is the provider and name the module gave when it connected. The
     * framework does not check that the module really comes from that provider.
     * Nor can it detect a module that passes another module's handle, which
     * phalanx_module_surface::module forbids: the command then names that
     * other module. So the submitter is not a security boundary.
     */
    const char* submitter;
    /**
     * @brief The entries the submitter set, #entry_count of them, as it
     * submitted them and in the same order. May be null when #entry_count is 0.
     *
     * An entry is its submitter's own claim: the framework checks its form, not
     * whether it is true, and any module may set any entry. To rely on one, such
     * as a caller's identity, first check that #submitter is a module trusted to
     * make that claim. That tells cooperating modules apart; for what it does
     * not prove against a hostile one, see #submitter.
     */
    const phalanx_metadata_entry* entries;
    /** @brief How many entries #entries points to. */
    size_t entry_count;
} phalanx_metadata;

/**
 * @brief The command surface an observer works through while it runs.
 *
 * Only the framework creates it: an observer receives it by pointer and never
 * relies on its size, so that fields can be appended without changing the
 * observer signature. Everything it points to is owned by the framework,
 * read-only, and valid only during the observer's call; an observer that needs
 * the data later copies it. Writing through it, for example by casting away
 * const, breaks this contract: every observer of a command reads the same
 * bytes. Changing it raises #PHALANX_BOUNDARY_VERSION all the same.
 */
typedef struct phalanx_command_surface {
    /** @brief The command's payload, exactly as it was submitted. Never null. */
    const phalanx_payload* payload;
    /** @brief The command's metadata: what the framework stamped and what the
     * submitter set. Never null. */
    const phalanx_metadata* metadata;
} phalanx_command_surface;

/**
 * @brief An observer's function, run when a command is sent to its path or
 * to any path below it.
 *
 * It runs on the instance's worker thread, not on the thread that submitted
 * the command. It must not let a C++ exception out, its own std::bad_alloc
 * included: that ends the process. When memory runs out, the framework may
 * skip it; see phalanx_module_surface::submit.
 *
 * @param command The command surface for the command being processed.
 * @param user_data The value the module declared with the observer.
 */
typedef void (*phalanx_observer_fn)(const phalanx_command_surface* command, void* user_data);

/**
 * @brief An observer, declared as plain data.
 *
 * Changing it raises #PHALANX_BOUNDARY_VERSION.
 */
typedef struct phalanx_observer_decl {
    /**
     * @brief The path the observer applies to, such as "/chat". Must be valid,
     * as phalanx_command_decl::path defines, or the observer is refused.
     *
     * The observer also applies to every path below it, so "/chat" covers
     * "/chat/say" but not "/chatroom", and "/" covers every path. Paths are
     * compared byte for byte: case matters and ".." has no special meaning.
     *
     * Within a stage, observers on shorter paths run first, so an observer on
     * "/chat" runs before one on "/chat/say". Stage order outranks path depth:
     * a Gate observer on "/chat/say" runs before a Handle observer on "/chat".
     * Observers on the same path in the same stage run in the order their
     * #run_before and #run_after declarations give; among those free to run
     * next, the earliest registered runs first. When declarations conflict,
     * the earliest registered observer in a conflict that waits on no
     * observer outside it runs first, and every declaration outside the
     * conflict still holds; no observer is dropped or run twice. A
     * declaration never reorders observers in different stages or on
     * different paths.
     */
    const char* path;
    /**
     * @brief The stage the observer runs in. Observers run stage by stage, in
     * the order of #phalanx_stage.
     *
     * A valid stage is one of the #phalanx_stage values: PHALANX_STAGE_GATE,
     * PHALANX_STAGE_PREPARE, PHALANX_STAGE_HANDLE or PHALANX_STAGE_CONCLUDE.
     * C lets this field hold any other value of the enum's integer type; the
     * framework refuses an observer whose stage is not valid.
     */
    phalanx_stage stage;
    /** @brief The function to run. Must not be null, or the observer is refused. */
    phalanx_observer_fn run;
    /**
     * @brief Passed back unchanged to the observer's function. What it points
     * to must outlive the instance.
     */
    void* user_data;
    /**
     * @brief The observer's name, such as "check", or null or "" for none.
     *
     * Other observers use it to run before or after this one. A valid name is
     * one or more of the unreserved characters A-Z, a-z, 0-9, '-', '.', '_'
     * and '~', as phalanx_module_info describes for module names, so it never
     * contains ':'; the framework refuses an observer whose name is not valid.
     * Names are compared byte for byte. Several observers of one module may
     * share a name: a declaration naming it then applies to all of them. The
     * framework copies the string, so it need only stay valid during
     * registration.
     */
    const char* observer_name;
    /**
     * @brief The observer this observer runs before, or null or "" for none.
     *
     * Either a bare name, such as "check", for observers of the same module
     * with that name, or a fully qualified name, provider:module:observer, such
     * as "Phalanx:module-manager:check". Anything else, such as
     * "module-manager:check", is refused. It applies to every observer with
     * that name on the same path in the same stage, never to this observer
     * itself. Naming no such observer has no effect. The framework copies the
     * string, so it need only stay valid during registration.
     */
    const char* run_before;
    /**
     * @brief The observer this observer runs after, or null or "" for none.
     *
     * A bare name or provider:module:observer, following the same rules as
     * phalanx_observer_decl::run_before.
     */
    const char* run_after;
} phalanx_observer_decl;

/**
 * @brief Whether the framework took a submitted command.
 *
 * Changing an enumerator raises #PHALANX_BOUNDARY_VERSION.
 */
typedef enum phalanx_submit_result {
    PHALANX_SUBMIT_ACCEPTED, /**< @brief Queued for processing. */
    PHALANX_SUBMIT_REFUSED,  /**< @brief Not queued, for example because the instance stopped,
                                the module handle is null, the payload and entries are over the
                                instance's size limit, the format is over #PHALANX_FORMAT_LIMIT,
                                an entry is not valid or memory ran out. */
} phalanx_submit_result;

/**
 * @brief Whether the framework took a registered observer.
 *
 * Changing an enumerator raises #PHALANX_BOUNDARY_VERSION.
 */
typedef enum phalanx_register_result {
    PHALANX_REGISTER_ACCEPTED, /**< @brief Registered. */
    PHALANX_REGISTER_REFUSED,  /**< @brief Not registered, for example for a null module handle,
                                  a null function, an invalid path, an invalid stage, an
                                  invalid name or reference, or because memory ran out. */
} phalanx_register_result;

/**
 * @brief The module surface: what a connected module uses to reach its
 * instance. Each connection gets its own.
 *
 * Its functions never throw, so no C++ exception ever reaches the module. A
 * call the framework cannot complete for lack of memory is refused, and leaves
 * nothing registered or queued. For memory that runs out after a command is
 * accepted, see phalanx_module_surface::submit. Changing it, a function's
 * signature included, raises #PHALANX_BOUNDARY_VERSION.
 */
typedef struct phalanx_module_surface {
    /**
     * @brief Identifies the connected module to the framework. Opaque.
     *
     * Pass it unchanged as the @p module argument of this surface's own
     * functions. A null handle is refused. Any other value, such as another
     * surface's handle, is undefined behaviour: the framework cannot detect it.
     */
    void* module;
    /**
     * @brief Registers an observer. The framework copies @p observer.
     * @param module This surface's own phalanx_module_surface::module handle. Refused if null; any
     * value other than this surface's own handle is undefined behaviour.
     * @param observer The observer to register. Refused if null, if its
     * function is null, if its path is not valid (see
     * phalanx_command_decl::path), if its stage is not valid (see
     * phalanx_observer_decl::stage), if its name is not valid (see
     * phalanx_observer_decl::observer_name), or if a run-before or run-after
     * reference is neither a valid name nor provider:module:observer (see
     * phalanx_observer_decl::run_before). A refused observer never runs.
     * @return Whether the observer was registered.
     */
    phalanx_register_result (*register_observer)(void* module,
                                                 const phalanx_observer_decl* observer);
    /**
     * @brief Submits a command. Never waits for it to be processed.
     *
     * The framework copies the command, its entries and its payload before
     * returning, so the caller's buffers need stay valid only during the call, and the
     * caller still owns them. The copy is made while the instance's queue is
     * locked, so a call may wait briefly while another module's command is
     * copied.
     *
     * The framework stamps each command it accepts with a unique id and with
     * the module that submitted it, which observers read in its
     * phalanx_metadata beside the entries the submitter set.
     *
     * An accepted command may still not be processed in full. When the
     * framework has no memory to work out which observers run in one of its
     * stages, it skips the rest of the command: no observer runs in that stage
     * or a later one, Conclude included. Stages that already ran are not
     * undone, nothing reports the skip, and the instance goes on with the next
     * command.
     * @param module This surface's own phalanx_module_surface::module handle. Refused if null; any
     * value other than this surface's own handle is undefined behaviour.
     * @param command The command. Refused if null, if its path is not valid
     * (see phalanx_command_decl::path), if it has more than
     * #PHALANX_ENTRY_COUNT_LIMIT entries, if its entries are null and their
     * count is not 0, if an entry's data is null and its size is not 0, or if an
     * entry's name is null, not valid or given twice, whatever its case (see
     * phalanx_metadata_entry::name). The count is checked before any entry is
     * read.
     * @param payload The command's payload, or null for an empty payload with
     * no format. Refused if its data is null and its size is not 0, if its
     * format is longer than #PHALANX_FORMAT_LIMIT bytes, or if it is over the
     * instance's size limit: its size, the length of its format, and the name
     * and value of every entry of @p command may not together exceed the limit
     * the host set when it created the instance, even when the payload is null.
     * So the format counts toward both limits. Names and the format count
     * without their terminating '\0'. Sizes are checked before any byte they
     * count is read, the format is read at most one byte past whichever limit it
     * reaches first, and a name at most one byte past the size limit.
     * @return Whether the command was accepted.
     */
    phalanx_submit_result (*submit)(void* module, const phalanx_command_decl* command,
                                    const phalanx_payload* payload);
} phalanx_module_surface;

#ifdef __cplusplus
}
#endif

#endif /* PHALANX_BOUNDARY_H */
