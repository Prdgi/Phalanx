# Shared compiler warnings for every Phalanx target, in the framework build
# and in standalone module builds alike.
include_guard(GLOBAL)

option(PHALANX_WARNINGS_AS_ERRORS "Treat compiler warnings as errors (on in CI)" OFF)

# phalanx_set_warnings(<target>)
function(phalanx_set_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
    endif()
    if(PHALANX_WARNINGS_AS_ERRORS)
        set_property(TARGET ${target} PROPERTY COMPILE_WARNING_AS_ERROR ON)
    endif()
endfunction()
