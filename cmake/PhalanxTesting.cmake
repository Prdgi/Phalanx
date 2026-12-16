# Catch2 test suites, labelled by kind so `ctest -L unit` or
# `ctest -L behaviour` runs just one kind.
include_guard(GLOBAL)
include(FetchContent)

# Uses an installed Catch2 3 when there is one, otherwise downloads it.
macro(_phalanx_use_catch2)
    if(NOT TARGET Catch2::Catch2WithMain)
        set(CMAKE_FIND_PACKAGE_TARGETS_GLOBAL ON)
        # A downloaded Catch2 must match our standard, or its string_view
        # support is left out of the library our C++20 tests link against.
        set(CMAKE_CXX_STANDARD 20)
        FetchContent_Declare(Catch2
            GIT_REPOSITORY https://github.com/catchorg/Catch2.git
            GIT_TAG v3.8.1
            GIT_SHALLOW TRUE
            FIND_PACKAGE_ARGS 3)
        FetchContent_MakeAvailable(Catch2)
    endif()
    if(NOT COMMAND catch_discover_tests)
        if(catch2_SOURCE_DIR)
            list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
        elseif(Catch2_DIR)
            list(APPEND CMAKE_MODULE_PATH "${Catch2_DIR}")
        endif()
        include(Catch)
    endif()
endmacro()

# phalanx_add_test_suite(<name> KIND unit|behaviour SOURCES <file>... [LINK <target>...])
#
# Builds <name>-<kind>-tests and registers each test case with CTest under
# the label <kind>.
function(phalanx_add_test_suite name)
    cmake_parse_arguments(ARG "" "KIND" "SOURCES;LINK" ${ARGN})
    if(NOT ARG_KIND MATCHES "^(unit|behaviour)$")
        message(FATAL_ERROR "phalanx_add_test_suite(${name}): KIND must be unit or behaviour")
    endif()

    _phalanx_use_catch2()

    set(target ${name}-${ARG_KIND}-tests)
    add_executable(${target} ${ARG_SOURCES})
    target_link_libraries(${target} PRIVATE Catch2::Catch2WithMain ${ARG_LINK})
    phalanx_set_warnings(${target})
    catch_discover_tests(${target}
        TEST_PREFIX "${name}."
        PROPERTIES LABELS ${ARG_KIND})
endfunction()
