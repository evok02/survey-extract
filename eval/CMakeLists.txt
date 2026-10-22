add_library(survey_extract_eval STATIC metrics.c matching.c)
target_include_directories(survey_extract_eval PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(survey_extract_eval PUBLIC survey_extract_core)
