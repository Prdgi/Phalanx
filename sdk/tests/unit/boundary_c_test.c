/* Compiled as C, to prove the boundary header stays valid C. */
#include <phalanx/boundary.h>

#include <stddef.h>
#include <string.h>

int phalanx_sdk_compiles_as_c(void);
int phalanx_sdk_module_surface_works_in_c(void);
int phalanx_sdk_command_surface_works_in_c(void);
int phalanx_sdk_metadata_works_in_c(void);
int phalanx_sdk_entries_work_in_c(void);

int phalanx_sdk_compiles_as_c(void) {
    phalanx_module_info info = {PHALANX_BOUNDARY_VERSION, "c-module", "0.0.1", "Example"};
    return info.boundary_version;
}

static phalanx_register_result record_observer(void* module,
                                               const phalanx_observer_decl* observer) {
    *(phalanx_observer_decl*)module = *observer;
    return PHALANX_REGISTER_ACCEPTED;
}

static phalanx_submit_result accept_all(void* module, const phalanx_command_decl* command,
                                        const phalanx_payload* payload) {
    (void)module;
    (void)command;
    (void)payload;
    return PHALANX_SUBMIT_ACCEPTED;
}

/* A module written in C declares an observer, ordering included, as plain data
 * and reaches a stub module surface through the table. */
int phalanx_sdk_module_surface_works_in_c(void) {
    phalanx_observer_decl registered = {NULL, PHALANX_STAGE_GATE, NULL, NULL, NULL, NULL, NULL};
    phalanx_module_surface surface = {NULL, record_observer, accept_all};
    phalanx_observer_decl observer = {"/a", PHALANX_STAGE_HANDLE, NULL, NULL, NULL, NULL, NULL};
    phalanx_command_decl command = {"/a", NULL, 0};
    observer.observer_name = "first";
    observer.run_before = "second";
    observer.run_after = "zeroth";
    surface.module = &registered;

    return surface.register_observer(surface.module, &observer) == PHALANX_REGISTER_ACCEPTED &&
           registered.stage == PHALANX_STAGE_HANDLE &&
           strcmp(registered.observer_name, "first") == 0 &&
           strcmp(registered.run_before, "second") == 0 &&
           strcmp(registered.run_after, "zeroth") == 0 &&
           surface.submit(surface.module, &command, NULL) == PHALANX_SUBMIT_ACCEPTED;
}

static phalanx_submit_result keep_command(void* module, const phalanx_command_decl* command,
                                          const phalanx_payload* payload) {
    (void)payload;
    *(phalanx_command_decl*)module = *command;
    return PHALANX_SUBMIT_ACCEPTED;
}

/* A C module sets entries on a command, and a C observer reads them through the
 * command surface. No framework is involved: this shows that C can use the
 * structs, not that entries are delivered. */
int phalanx_sdk_entries_work_in_c(void) {
    static const unsigned char bytes[] = {0x00, 0xff};
    const phalanx_metadata_entry entries[] = {{"caller", "player-42", 9},
                                              {"trace", bytes, sizeof bytes}};
    phalanx_command_decl submitted = {0};
    phalanx_module_surface module_surface = {NULL, record_observer, keep_command};
    phalanx_command_decl command = {0};
    phalanx_metadata metadata = {0};
    phalanx_command_surface surface = {NULL, NULL};
    command.path = "/a";
    command.entries = entries;
    command.entry_count = 2;
    module_surface.module = &submitted;
    if (module_surface.submit(module_surface.module, &command, NULL) != PHALANX_SUBMIT_ACCEPTED) {
        return 0;
    }
    metadata.entries = submitted.entries;
    metadata.entry_count = submitted.entry_count;
    surface.metadata = &metadata;

    return surface.metadata->entry_count == 2 &&
           strcmp(surface.metadata->entries[0].name, "caller") == 0 &&
           surface.metadata->entries[0].size == 9 &&
           memcmp(surface.metadata->entries[0].data, "player-42", 9) == 0 &&
           surface.metadata->entries[1].size == 2 &&
           memcmp(surface.metadata->entries[1].data, bytes, sizeof bytes) == 0;
}

/* A C observer reads the payload and its format through the command surface
 * the framework hands it. */
int phalanx_sdk_command_surface_works_in_c(void) {
    static const unsigned char bytes[] = {0x00, 0xff};
    phalanx_payload payload = {bytes, sizeof bytes, "application/octet-stream"};
    phalanx_command_surface surface = {NULL, NULL};
    const unsigned char* read;
    surface.payload = &payload;

    read = (const unsigned char*)surface.payload->data;

    return surface.payload->size == 2 && read[0] == 0x00 && read[1] == 0xff &&
           strcmp(surface.payload->format, "application/octet-stream") == 0;
}

/* A C observer reads the id and the submitter the framework stamped. */
int phalanx_sdk_metadata_works_in_c(void) {
    phalanx_metadata metadata = {7, "example:chat", NULL, 0};
    phalanx_command_surface surface = {NULL, NULL};
    surface.metadata = &metadata;

    return surface.metadata->id == 7 && strcmp(surface.metadata->submitter, "example:chat") == 0;
}
