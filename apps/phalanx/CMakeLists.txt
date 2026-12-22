# The phalanx executable: a host that runs the framework with the modules
# compiled into this build.
project(phalanx-host VERSION ${phalanx_VERSION} LANGUAGES CXX)

# Generate the list of compiled-in modules from PHALANX_MODULES.
set(PHALANX_MODULE_DECLARATIONS "")
set(PHALANX_MODULE_ENTRIES "")
set(_module_targets "")
foreach(module IN LISTS PHALANX_MODULES)
    string(MAKE_C_IDENTIFIER "${module}" id)
    string(APPEND PHALANX_MODULE_DECLARATIONS
        "extern \"C\" const phalanx_module_info* phalanx_module_info_${id}(void);\n")
    string(APPEND PHALANX_MODULE_ENTRIES "phalanx_module_info_${id}(), ")
    list(APPEND _module_targets phalanx::${module})
endforeach()
configure_file(src/compiled_modules.cpp.in
    "${CMAKE_CURRENT_BINARY_DIR}/compiled_modules.cpp" @ONLY)

add_executable(phalanx-host
    src/main.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/compiled_modules.cpp")
set_target_properties(phalanx-host PROPERTIES OUTPUT_NAME phalanx)
target_include_directories(phalanx-host PRIVATE src)
target_link_libraries(phalanx-host PRIVATE phalanx::framework ${_module_targets})
phalanx_set_warnings(phalanx-host)

install(TARGETS phalanx-host RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

# Builds the host with the one refused module that tests/behaviour/refused_modules.cpp
# calls <module>, and checks what it says about it.
function(_phalanx_add_refusal_test module message)
    set(target phalanx-host-refusing-${module})
    add_executable(${target} src/main.cpp tests/behaviour/refused_modules.cpp)
    target_compile_definitions(${target} PRIVATE PHALANX_REFUSED_MODULE=${module})
    target_include_directories(${target} PRIVATE src)
    target_link_libraries(${target} PRIVATE phalanx::framework)
    phalanx_set_warnings(${target})

    add_test(NAME host.refuses-a-module-with-${module}
        COMMAND "${CMAKE_COMMAND}" "-DHOST=$<TARGET_FILE:${target}>"
            "-DDESCRIPTION=${CMAKE_CURRENT_SOURCE_DIR}/tests/behaviour/startup.txt"
            "-DMESSAGE=${message}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/behaviour/check_refusal.cmake")
    set_tests_properties(host.refuses-a-module-with-${module} PROPERTIES LABELS behaviour)
endfunction()

if(PHALANX_BUILD_TESTS)
    add_test(NAME host.starts-from-a-startup-description
        COMMAND phalanx-host "${CMAKE_CURRENT_SOURCE_DIR}/tests/behaviour/startup.txt")
    add_test(NAME host.refuses-a-missing-startup-description
        COMMAND phalanx-host "${CMAKE_CURRENT_SOURCE_DIR}/tests/behaviour/no-such-file.txt")
    set_tests_properties(host.starts-from-a-startup-description PROPERTIES LABELS behaviour)
    set_tests_properties(host.refuses-a-missing-startup-description PROPERTIES
        LABELS behaviour WILL_FAIL TRUE)

    _phalanx_add_refusal_test(null_name
        "phalanx: module refused: missing_name_or_version")
    _phalanx_add_refusal_test(unsupported_boundary
        "phalanx: module refused: unsupported_boundary")
    _phalanx_add_refusal_test(no_provider
        "phalanx: module 'orphan' 1.0.0 refused: missing_provider")
    _phalanx_add_refusal_test(colon_in_name
        "phalanx: module 'bad:name' 1.0.0 from 'Example' refused: invalid_name")
endif()
