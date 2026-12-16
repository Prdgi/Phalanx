/* Compiled as C, to prove the boundary header stays valid C. */
#include <phalanx/boundary.h>

#include <stddef.h>

int phalanx_sdk_compiles_as_c(void);
int phalanx_sdk_module_surface_works_in_c(void);

int phalanx_sdk_compiles_as_c(void) {
    phalanx_module_info info = {PHALANX_BOUNDARY_VERSION, "c-module", "0.0.1"};
    return info.boundary_version;
}

static void record_stage(void* module, const phalanx_observer_decl* observer) {
    *(phalanx_stage*)module = observer->stage;
}

static phalanx_submit_result accept_all(void* module, const char* path) {
    (void)module;
    (void)path;
    return PHALANX_SUBMIT_ACCEPTED;
}

/* A module written in C reaches a stub module surface through the table. */
int phalanx_sdk_module_surface_works_in_c(void) {
    phalanx_stage registered = PHALANX_STAGE_GATE;
    phalanx_module_surface surface = {NULL, record_stage, accept_all};
    phalanx_observer_decl observer = {"/a", PHALANX_STAGE_HANDLE, NULL, NULL};
    surface.module = &registered;

    surface.register_observer(surface.module, &observer);

    return registered == PHALANX_STAGE_HANDLE &&
           surface.submit(surface.module, "/a") == PHALANX_SUBMIT_ACCEPTED;
}
