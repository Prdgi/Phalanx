/* Compiled as C, to prove the boundary header stays valid C. */
#include <phalanx/boundary.h>

int phalanx_sdk_compiles_as_c(void);

int phalanx_sdk_compiles_as_c(void) {
    phalanx_module_info info = {PHALANX_BOUNDARY_VERSION, "c-module", "0.0.1"};
    return info.boundary_version;
}
