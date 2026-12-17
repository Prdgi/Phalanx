/* Compiled as C, to prove the boundary header stays valid C. */
#include <phalanx/boundary.h>

#include <stddef.h>
#include <string.h>

int phalanx_sdk_compiles_as_c(void);
int phalanx_sdk_module_surface_works_in_c(void);

int phalanx_sdk_compiles_as_c(void) {
    phalanx_module_info info = {PHALANX_BOUNDARY_VERSION, "c-module", "0.0.1"};
    return info.boundary_version;
}

static void record_observer(void* module, const phalanx_observer_decl* observer) {
    *(phalanx_observer_decl*)module = *observer;
}

static phalanx_submit_result accept_all(void* module, const char* path) {
    (void)module;
    (void)path;
    return PHALANX_SUBMIT_ACCEPTED;
}

/* A module written in C declares an observer, ordering included, as plain data
 * and reaches a stub module surface through the table. */
int phalanx_sdk_module_surface_works_in_c(void) {
    phalanx_observer_decl registered = {NULL, PHALANX_STAGE_GATE, NULL, NULL, NULL, NULL, NULL};
    phalanx_module_surface surface = {NULL, record_observer, accept_all};
    phalanx_observer_decl observer = {"/a", PHALANX_STAGE_HANDLE, NULL, NULL, NULL, NULL, NULL};
    observer.observer_name = "first";
    observer.run_before = "second";
    observer.run_after = "zeroth";
    surface.module = &registered;

    surface.register_observer(surface.module, &observer);

    return registered.stage == PHALANX_STAGE_HANDLE &&
           strcmp(registered.observer_name, "first") == 0 &&
           strcmp(registered.run_before, "second") == 0 &&
           strcmp(registered.run_after, "zeroth") == 0 &&
           surface.submit(surface.module, "/a") == PHALANX_SUBMIT_ACCEPTED;
}
