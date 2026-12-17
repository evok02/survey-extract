add_executable(se-benchmark benchmark_survey.c)
target_link_libraries(se-benchmark PRIVATE survey_extract_core survey_extract_eval)

add_executable(se-eval-answers eval_against_answers.c)
target_link_libraries(se-eval-answers PRIVATE survey_extract_core survey_extract_eval)

add_executable(se-ablations run_ablations.c)
target_link_libraries(se-ablations PRIVATE survey_extract_core)
