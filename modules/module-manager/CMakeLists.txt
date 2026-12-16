# module-manager: the core module that loads and manages other modules.
#
# Builds two ways:
#   - inside the framework build, when phalanx::sdk already exists;
#   - on its own, by finding an installed phalanx package or downloading the
#     framework. Copy this pattern for any new module.
cmake_minimum_required(VERSION 3.25)
project(phalanx-module-manager VERSION 0.1.0 LANGUAGES CXX)

if(PROJECT_IS_TOP_LEVEL)
    set(_module_tests ON)
else()
    set(_module_tests ${PHALANX_BUILD_TESTS})
endif()

if(NOT TARGET phalanx::sdk)
    include(FetchContent)
    FetchContent_Declare(phalanx
        GIT_REPOSITORY https://github.com/Prdgi/Phalanx_test_claude_2.git
        GIT_TAG main
        GIT_SHALLOW TRUE
        FIND_PACKAGE_ARGS CONFIG)
    # Either way, this brings in phalanx::sdk, phalanx::testing and the
    # phalanx_* CMake helpers.
    FetchContent_MakeAvailable(phalanx)
endif()

add_library(phalanx-module-manager STATIC
    src/module_manager.cpp)
add_library(phalanx::module-manager ALIAS phalanx-module-manager)
target_include_directories(phalanx-module-manager PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(phalanx-module-manager PUBLIC phalanx::sdk)
target_compile_definitions(phalanx-module-manager PRIVATE
    PHALANX_MODULE_VERSION="${PROJECT_VERSION}")
phalanx_set_warnings(phalanx-module-manager)

if(_module_tests)
    if(PROJECT_IS_TOP_LEVEL)
        enable_testing()
    endif()
    phalanx_add_test_suite(module-manager KIND unit
        SOURCES tests/unit/module_info_test.cpp
        LINK phalanx::module-manager)
    phalanx_add_test_suite(module-manager KIND behaviour
        SOURCES tests/behaviour/connect_test.cpp
        LINK phalanx::module-manager phalanx::testing)
endif()

if(PROJECT_IS_TOP_LEVEL AND PHALANX_BUILD_DOCS)
    phalanx_add_docs(module-manager-docs
        TITLE "Phalanx module-manager"
        MAINPAGE ${CMAKE_CURRENT_SOURCE_DIR}/README.md
        INPUTS ${CMAKE_CURRENT_SOURCE_DIR}/include)
endif()
