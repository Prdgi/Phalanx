# Doxygen documentation. Missing documentation on any input is an error, so
# pass public headers and pages only, never sources or tests.
include_guard(GLOBAL)

# phalanx_add_docs(<target> TITLE <title> MAINPAGE <file> INPUTS <file-or-dir>...)
function(phalanx_add_docs target)
    cmake_parse_arguments(ARG "" "TITLE;MAINPAGE" "INPUTS" ${ARGN})
    find_package(Doxygen REQUIRED)

    set(DOXYGEN_PROJECT_NAME "${ARG_TITLE}")
    set(DOXYGEN_PROJECT_NUMBER "${PROJECT_VERSION}")
    set(DOXYGEN_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/${target}")
    set(DOXYGEN_USE_MDFILE_AS_MAINPAGE "${ARG_MAINPAGE}")
    set(DOXYGEN_EXTRACT_ALL NO)
    set(DOXYGEN_WARN_IF_UNDOCUMENTED YES)
    set(DOXYGEN_WARN_NO_PARAMDOC YES)
    set(DOXYGEN_WARN_AS_ERROR FAIL_ON_WARNINGS)
    set(DOXYGEN_GENERATE_TREEVIEW YES)
    set(DOXYGEN_FULL_PATH_NAMES NO)

    doxygen_add_docs(${target} ${ARG_MAINPAGE} ${ARG_INPUTS}
        COMMENT "Building ${ARG_TITLE} documentation")
endfunction()
