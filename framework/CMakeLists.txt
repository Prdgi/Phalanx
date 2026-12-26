# phalanx-framework: the framework itself, built as a static library.
# include/ holds the API a host uses; src/ is private.
project(phalanx-framework VERSION ${phalanx_VERSION} LANGUAGES C CXX)

add_library(phalanx-framework STATIC
    src/framework.cpp
    src/instance.cpp)
add_library(phalanx::framework ALIAS phalanx-framework)
set_target_properties(phalanx-framework PROPERTIES
    EXPORT_NAME framework
    OUTPUT_NAME phalanx)
target_include_directories(phalanx-framework
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src)
find_package(Threads REQUIRED)
target_link_libraries(phalanx-framework PUBLIC phalanx::sdk PRIVATE Threads::Threads)
target_compile_definitions(phalanx-framework PRIVATE
    PHALANX_FRAMEWORK_VERSION="${PROJECT_VERSION}")
phalanx_set_warnings(phalanx-framework)

if(PHALANX_BUILD_TESTS)
    phalanx_add_test_suite(framework KIND unit
        SOURCES tests/unit/framework_test.cpp tests/unit/instance_test.cpp
            tests/helpers/c_module.c
        LINK phalanx::framework)
    phalanx_add_test_suite(framework KIND behaviour
        SOURCES tests/behaviour/module_connection_test.cpp tests/behaviour/command_routing_test.cpp
            tests/helpers/c_module.c
        LINK phalanx::framework)
    # The allocation suites replace the global operator new, so they get
    # executables of their own and the other suites allocate as usual.
    phalanx_add_test_suite(framework-allocation KIND unit
        SOURCES tests/unit/allocation_failure_test.cpp tests/helpers/failing_allocation.cpp
            tests/helpers/worker_allocation.cpp
        LINK phalanx::framework)
    phalanx_add_test_suite(framework-allocation KIND behaviour
        SOURCES tests/behaviour/allocation_failure_test.cpp tests/helpers/failing_allocation.cpp
            tests/helpers/worker_allocation.cpp
        LINK phalanx::framework)
endif()
