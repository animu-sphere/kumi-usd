# Adds a test that needs no window or GPU: kumiusd_add_headless_test(<name> <command> [<argument>...])
function(kumiusd_add_headless_test name)
    add_test(NAME ${name} COMMAND ${ARGN})
    set_tests_properties(${name} PROPERTIES
        ENVIRONMENT_MODIFICATION "${KUMIUSD_RUNTIME_ENVIRONMENT}"
        LABELS headless
        TIMEOUT 60)
endfunction()
