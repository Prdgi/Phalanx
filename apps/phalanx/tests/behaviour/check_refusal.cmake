# Runs HOST, a host built with a module it must refuse, and requires exit code 1
# and exactly MESSAGE on standard error, so that no other field can slip out.
execute_process(COMMAND "${HOST}" "${DESCRIPTION}"
    RESULT_VARIABLE result
    ERROR_VARIABLE error
    OUTPUT_QUIET
    ERROR_STRIP_TRAILING_WHITESPACE)
if(NOT result STREQUAL "1")
    message(SEND_ERROR "expected exit code 1, got: ${result}")
endif()
if(NOT error STREQUAL MESSAGE)
    message(SEND_ERROR "expected on standard error:\n${MESSAGE}\ngot:\n${error}")
endif()
