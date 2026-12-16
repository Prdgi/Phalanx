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
 * support.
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

#ifdef __cplusplus
}
#endif

#endif /* PHALANX_BOUNDARY_H */
