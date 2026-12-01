add_library(se_test_fixtures STATIC fixtures.c)
target_link_libraries(se_test_fixtures PUBLIC survey_extract_core)

function(se_add_test name label)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE survey_extract_core se_test_fixtures)
    target_compile_definitions(${name} PRIVATE SE_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    if(NOT MSVC)
        target_link_libraries(${name} PRIVATE m)
    endif()
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES
        LABELS "${label}"
        SKIP_RETURN_CODE 77
    )
endfunction()

se_add_test(test_schema fast test_schema.c)
se_add_test(test_ingest_classify fast test_ingest_classify.c)
se_add_test(test_born_digital fast test_born_digital.c)
se_add_test(test_preprocess_register fast test_preprocess_register.c)
se_add_test(test_photo fast test_photo.c)
se_add_test(test_layout fast test_layout.c)
se_add_test(test_omr_interpret fast test_omr_interpret.c)
se_add_test(test_ocr fast test_ocr.c)
se_add_test(test_export_review fast test_export_review.c)
se_add_test(test_cli fast test_cli.c)
se_add_test(test_eval fast test_eval.c)
target_link_libraries(test_eval PRIVATE survey_extract_eval)
