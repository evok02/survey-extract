add_library(se_cjson STATIC cjson/cJSON.c)
target_include_directories(se_cjson SYSTEM PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/cjson")
if(MSVC)
    target_compile_definitions(se_cjson PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

add_library(se_stb INTERFACE)
target_include_directories(se_stb SYSTEM INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/stb")
