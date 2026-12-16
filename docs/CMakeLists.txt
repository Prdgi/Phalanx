# One documentation site for the framework build: the glossary, the ADRs,
# the guides, and the public headers of the SDK, framework, test support and
# every compiled-in module.
set(_inputs
    "${PROJECT_SOURCE_DIR}/CONTEXT.md"
    "${PROJECT_SOURCE_DIR}/docs/adr"
    "${PROJECT_SOURCE_DIR}/docs/guides"
    "${PROJECT_SOURCE_DIR}/sdk/include"
    "${PROJECT_SOURCE_DIR}/framework/include"
    "${PROJECT_SOURCE_DIR}/testing/include")
foreach(module IN LISTS PHALANX_MODULES)
    list(APPEND _inputs "${PROJECT_SOURCE_DIR}/modules/${module}/include")
endforeach()

phalanx_add_docs(docs
    TITLE "Phalanx"
    MAINPAGE "${CMAKE_CURRENT_SOURCE_DIR}/mainpage.md"
    INPUTS ${_inputs})
