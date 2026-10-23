add_executable(se-benchmark benchmark_survey.c)
target_link_libraries(se-benchmark PRIVATE survey_extract_core survey_extract_eval)

if(SE_BUILD_TESTS)
    add_test(NAME benchmark_consistency
             COMMAND se-benchmark --examples-dir "${CMAKE_SOURCE_DIR}/examples"
                                  --out "${CMAKE_BINARY_DIR}/REPORT.md")
    set_tests_properties(benchmark_consistency PROPERTIES
        LABELS "benchmark"
        SKIP_RETURN_CODE 77
    )
endif()
