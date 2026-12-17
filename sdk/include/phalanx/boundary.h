/**
 * @file boundary.h
 * @brief The stable C surface that every module reaches the framework through.
 *
 * Compiled-in and loaded modules alike cross this surface. It must stay valid
 * C, so that modules built separately from the framework can use it.
 */
#ifndef PHALANX_BOUNDARY_H
#define PHALANX_BOUNDARY_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief The boundary version this SDK describes.
 *
 * Raised only when the C surface changes. A module declares the boundary
 * version it was built against, and the framework refuses versions it does not
 * support. While Phalanx is pre-release, the surface may still change without
 * a raise.
 */
#define PHALANX_BOUNDARY_VERSION 1

/**
 * @brief What a module declares about itself when it connects.
 */
typedef struct phalanx_module_info {
    /** @brief The boundary version the module was built against. */
    int boundary_version;
    /** @brief The module's name, unique within an instance. Never null. */
    const char* name;
    /** @brief The module's own version, such as "1.2.0". Never null. */
    const char* version;
} phalanx_module_info;

/**
 * @brief The stages of command processing, in the order they run.
 */
typedef enum phalanx_stage {
    PHALANX_STAGE_GATE,     /**< @brief Permission checks. */
    PHALANX_STAGE_PREPARE,  /**< @brief Transforming the command. */
    PHALANX_STAGE_HANDLE,   /**< @brief The main work. */
    PHALANX_STAGE_CONCLUDE, /**< @brief Logging and audit. */
} phalanx_stage;

/**
 * @brief The command surface an observer works through while it runs.
 *
 * Opaque, so that it can gain entries without changing the observer
 * signature. Valid only during the observer's call.
 */
typedef struct phalanx_command_surface phalanx_command_surface;

/**
 * @brief An observer's function, run when a command is sent to its path or
 * to any path below it.
 *
 * It runs on the instance's worker thread, not on the thread that submitted
 * the command.
 *
 * @param command The command surface for the command being processed.
 * @param user_data The value the module declared with the observer.
 */
typedef void (*phalanx_observer_fn)(const phalanx_command_surface* command, void* user_data);

/**
 * @brief An observer, declared as plain data.
 */
typedef struct phalanx_observer_decl {
    /**
     * @brief The path the observer applies to, such as "/chat". Never null.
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
     * declaration never reorders observers in different stages, nor, for
     * paths that start with '/', observers on different paths.
     */
    const char* path;
    /**
     * @brief The stage the observer runs in. Observers run stage by stage, in
     * the order of #phalanx_stage.
     */
    phalanx_stage stage;
    /** @brief The function to run. Never null. */
    phalanx_observer_fn run;
    /**
     * @brief Passed back unchanged to the observer's function. What it points
     * to must outlive the instance.
     */
    void* user_data;
    /**
     * @brief The observer's name, such as "check", or null or "" for none.
     *
     * Unique within the module that registers it; a module's other observers
     * use it to run before or after this one. A name never contains ':',
     * which is reserved for naming another module's observers. The framework
     * copies the string, so it need only stay valid during registration.
     */
    const char* observer_name;
    /**
     * @brief The name of an observer, in the same module, that this observer
     * runs before, or null or "" for none.
     *
     * It applies to every observer of the module with that name on the same
     * path in the same stage, never to this observer itself. Naming no such
     * observer has no effect. A name with ':' names no observer: it is
     * reserved for naming another module's observers. The framework copies
     * the string, so it need only stay valid during registration.
     */
    const char* run_before;
    /**
     * @brief The name of an observer, in the same module, that this observer
     * runs after, or null or "" for none.
     *
     * It follows the same rules as #run_before.
     */
    const char* run_after;
} phalanx_observer_decl;

/**
 * @brief Whether the framework took a submitted command.
 */
typedef enum phalanx_submit_result {
    PHALANX_SUBMIT_ACCEPTED, /**< @brief Queued for processing. */
    PHALANX_SUBMIT_REFUSED,  /**< @brief Not queued, for example because the instance stopped. */
} phalanx_submit_result;

/**
 * @brief The module surface: what a connected module uses to reach its
 * instance. Each connection gets its own.
 */
typedef struct phalanx_module_surface {
    /** @brief Identifies the connected module to the framework. Opaque. */
    void* module;
    /**
     * @brief Registers an observer. The framework copies @p observer.
     * @param module The surface's own module handle.
     * @param observer The observer to register.
     */
    void (*register_observer)(void* module, const phalanx_observer_decl* observer);
    /**
     * @brief Submits a command. Never blocks.
     * @param module The surface's own module handle.
     * @param path The command's path, such as "/a".
     * @return Whether the command was accepted.
     */
    phalanx_submit_result (*submit)(void* module, const char* path);
} phalanx_module_surface;

#ifdef __cplusplus
}
#endif

#endif /* PHALANX_BOUNDARY_H */
