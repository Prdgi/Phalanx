# phalanx-sdk: the stable C surface and its C++ wrapper. Header-only; it is
# all a module needs to compile.
project(phalanx-sdk VERSION ${phalanx_VERSION} LANGUAGES C CXX)

add_library(phalanx-sdk INTERFACE)
add_library(phalanx::sdk ALIAS phalanx-sdk)
set_target_properties(phalanx-sdk PROPERTIES EXPORT_NAME sdk)
target_include_directories(phalanx-sdk INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_compile_features(phalanx-sdk INTERFACE cxx_std_20)

if(PHALANX_BUILD_TESTS)
    phalanx_add_test_suite(sdk KIND unit
        SOURCES tests/unit/module_info_test.cpp tests/unit/command_test.cpp
            tests/unit/boundary_c_test.c
        LINK phalanx::sdk)
endif()
