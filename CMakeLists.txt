cmake_minimum_required(VERSION 3.25)

project(phalanx
    VERSION 0.1.0
    DESCRIPTION "Middleware framework that routes commands to observers"
    LANGUAGES C CXX)

list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")
include(PhalanxWarnings)
include(PhalanxTesting)
include(PhalanxDocs)

option(PHALANX_BUILD_TESTS "Build the unit and behaviour tests" ${PROJECT_IS_TOP_LEVEL})
option(PHALANX_BUILD_HOST "Build the phalanx host executable" ${PROJECT_IS_TOP_LEVEL})
option(PHALANX_BUILD_DOCS "Build the Doxygen documentation" OFF)

if(PROJECT_IS_TOP_LEVEL)
    set(_phalanx_default_modules "module-manager")
else()
    # A standalone module that pulls in the framework brings its own module.
    set(_phalanx_default_modules "")
endif()
set(PHALANX_MODULES "${_phalanx_default_modules}" CACHE STRING
    "Modules compiled into this build, as a semicolon-separated list of folders in modules/")

if(PHALANX_BUILD_TESTS)
    enable_testing()
endif()

add_subdirectory(sdk)
add_subdirectory(framework)
add_subdirectory(testing)

foreach(module IN LISTS PHALANX_MODULES)
    if(NOT EXISTS "${PROJECT_SOURCE_DIR}/modules/${module}/CMakeLists.txt")
        message(FATAL_ERROR "PHALANX_MODULES names '${module}', but modules/${module} does not exist")
    endif()
    add_subdirectory(modules/${module})
endforeach()

if(PHALANX_BUILD_HOST)
    add_subdirectory(apps/phalanx)
endif()

if(PHALANX_BUILD_DOCS)
    add_subdirectory(docs)
endif()

# Package, so a standalone module can find_package(phalanx).
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

set(_phalanx_package_dir "${CMAKE_INSTALL_LIBDIR}/cmake/phalanx")

install(TARGETS phalanx-sdk phalanx-framework phalanx-testing
    EXPORT phalanxTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(DIRECTORY sdk/include/ framework/include/ testing/include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT phalanxTargets
    NAMESPACE phalanx::
    DESTINATION ${_phalanx_package_dir})

configure_package_config_file(cmake/phalanxConfig.cmake.in
    "${PROJECT_BINARY_DIR}/phalanxConfig.cmake"
    INSTALL_DESTINATION ${_phalanx_package_dir})
write_basic_package_version_file("${PROJECT_BINARY_DIR}/phalanxConfigVersion.cmake"
    COMPATIBILITY SameMinorVersion)
install(FILES
    "${PROJECT_BINARY_DIR}/phalanxConfig.cmake"
    "${PROJECT_BINARY_DIR}/phalanxConfigVersion.cmake"
    cmake/PhalanxWarnings.cmake
    cmake/PhalanxTesting.cmake
    cmake/PhalanxDocs.cmake
    DESTINATION ${_phalanx_package_dir})
