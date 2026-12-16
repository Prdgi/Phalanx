# phalanx-testing: a fake framework that lets a module's tests run without a
# real instance. Depends only on the SDK, never on the framework library.
project(phalanx-testing VERSION ${phalanx_VERSION} LANGUAGES CXX)

add_library(phalanx-testing STATIC
    src/fake_framework.cpp)
add_library(phalanx::testing ALIAS phalanx-testing)
set_target_properties(phalanx-testing PROPERTIES
    EXPORT_NAME testing
    OUTPUT_NAME phalanx-testing)
target_include_directories(phalanx-testing PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_link_libraries(phalanx-testing PUBLIC phalanx::sdk)
phalanx_set_warnings(phalanx-testing)

if(PHALANX_BUILD_TESTS)
    phalanx_add_test_suite(testing KIND unit
        SOURCES tests/unit/fake_framework_test.cpp
        LINK phalanx::testing)
endif()
