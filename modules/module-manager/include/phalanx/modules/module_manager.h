/**
 * @file module_manager.h
 * @brief Entry point of the module-manager core module.
 */
#ifndef PHALANX_MODULES_MODULE_MANAGER_H
#define PHALANX_MODULES_MODULE_MANAGER_H

#include <phalanx/boundary.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief The declaration module-manager makes when it connects.
 * @return A declaration that lives as long as the program.
 */
const phalanx_module_info* phalanx_module_info_module_manager(void);

#ifdef __cplusplus
}
#endif

#endif /* PHALANX_MODULES_MODULE_MANAGER_H */
