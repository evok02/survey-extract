add_library(se_test_fixtures STATIC fixtures.c)
target_link_libraries(se_test_fixtures PUBLIC survey_extract_core)

function(se_add_test name label)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE survey_extract_core se_test_fixtures)
    if(NOT MSVC)
        target_link_libraries(${name} PRIVATE m)
    endif()
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES
        LABELS "${label}"
        SKIP_RETURN_CODE 77
    )
endfunction()
