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
            tests/unit/names_test.cpp
            tests/unit/boundary_c_test.c
            # Compile-time pins only: it fails to build when the C surface
            # changes without a boundary version raise.
            tests/unit/boundary_layout_test.cpp
        LINK phalanx::sdk)

    # Compile-fail probes: dropping the answer of observe or submit must not
    # compile. Each test builds a probe that is never part of the normal build
    # and passes only when the compiler's own unused-result warning appears
    # (GCC and Clang name it unused-result, MSVC numbers it C4834), so an
    # unrelated build error cannot pass it. Warnings stay errors on the probe
    # whatever PHALANX_WARNINGS_AS_ERRORS says: a probe that ever built would
    # be up to date on the next run and print nothing. The lock stops the probe
    # tests of one `ctest -j` run from building in the same tree at once.
    foreach(probe observe submit)
        string(TOUPPER ${probe} probe_macro)
        set(target sdk-discard-${probe}-probe)
        add_library(${target} OBJECT EXCLUDE_FROM_ALL tests/compile/discard_result.cpp)
        target_link_libraries(${target} PRIVATE phalanx::sdk)
        target_compile_definitions(${target} PRIVATE PHALANX_PROBE_${probe_macro})
        phalanx_set_warnings(${target})
        set_property(TARGET ${target} PROPERTY COMPILE_WARNING_AS_ERROR ON)
        set(test_name "sdk.discarding ${probe}'s answer does not compile")
        add_test(NAME ${test_name}
            COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target ${target}
                --config $<CONFIG>)
        set_tests_properties(${test_name} PROPERTIES
            PASS_REGULAR_EXPRESSION "unused-result|C4834"
            RESOURCE_LOCK phalanx_build_tree
            LABELS unit)
    endforeach()
endif()
