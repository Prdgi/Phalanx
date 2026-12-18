/* A module written in C, for tests that need what only C can declare. */
#include <phalanx/boundary.h>

#include <stddef.h>

phalanx_register_result phalanx_test_observe_in_stage(const phalanx_module_surface* surface,
                                                      const char* path, int stage,
                                                      phalanx_observer_fn run, void* user_data);

/* Registers an observer in any stage, including one outside phalanx_stage. C
 * lets an enum object hold any value of its compatible integer type (how a
 * negative value converts is implementation-defined), whereas creating such a
 * value in C++ is itself undefined, so the tests reach the framework from
 * here, as a module built in C would. */
phalanx_register_result phalanx_test_observe_in_stage(const phalanx_module_surface* surface,
                                                      const char* path, int stage,
                                                      phalanx_observer_fn run, void* user_data) {
    phalanx_observer_decl observer = {NULL, PHALANX_STAGE_GATE, NULL, NULL, NULL, NULL, NULL};
    observer.path = path;
    observer.stage = (phalanx_stage)stage;
    observer.run = run;
    observer.user_data = user_data;
    return surface->register_observer(surface->module, &observer);
}
