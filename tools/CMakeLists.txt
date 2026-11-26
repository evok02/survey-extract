add_executable(se-benchmark benchmark_survey.c)
target_link_libraries(se-benchmark PRIVATE survey_extract_core survey_extract_eval)

add_executable(se-eval-answers eval_against_answers.c)
target_link_libraries(se-eval-answers PRIVATE survey_extract_core survey_extract_eval)

add_executable(se-ablations run_ablations.c)
target_link_libraries(se-ablations PRIVATE survey_extract_core)

if(SE_BUILD_TESTS)
    add_test(NAME benchmark_consistency
             COMMAND se-benchmark --examples-dir "${CMAKE_SOURCE_DIR}/examples"
                                  --out "${CMAKE_BINARY_DIR}/REPORT.md"
                                  --pred-csv "${CMAKE_BINARY_DIR}/pred_all.csv")
    set_tests_properties(benchmark_consistency PROPERTIES
        LABELS "benchmark"
        SKIP_RETURN_CODE 77
    )
    add_test(NAME benchmark_ground_truth
             COMMAND se-eval-answers
                     --answers "${CMAKE_SOURCE_DIR}/examples/Answers(Tabelle1).csv"
                     --predictions "${CMAKE_BINARY_DIR}/pred_all.csv"
                     --out "${CMAKE_BINARY_DIR}/ACCURACY.md"
                     --min-accuracy 0.95)
    set_tests_properties(benchmark_ground_truth PROPERTIES
        LABELS "benchmark"
        DEPENDS benchmark_consistency
        SKIP_RETURN_CODE 77
    )
endif()
