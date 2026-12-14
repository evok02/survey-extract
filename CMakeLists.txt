cmake_minimum_required(VERSION 3.20)
project(survey_extract VERSION 1.0.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(SE_ENABLE_SANITIZERS "Enable ASan and UBSan (GCC/Clang)" OFF)
option(SE_BUILD_TESTS "Build unit and contract test suite" ON)
option(SE_BUILD_TOOLS "Build benchmark and evaluation CLI tools" ON)

add_library(se_compiler_flags INTERFACE)
if(MSVC)
    target_compile_options(se_compiler_flags INTERFACE /W4 /utf-8)
    target_compile_definitions(se_compiler_flags INTERFACE
        _CRT_SECURE_NO_WARNINGS UNICODE _UNICODE)
else()
    target_compile_options(se_compiler_flags INTERFACE -Wall -Wextra -Wpedantic)
    if(SE_ENABLE_SANITIZERS)
        target_compile_options(se_compiler_flags INTERFACE
            -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(se_compiler_flags INTERFACE
            -fsanitize=address,undefined)
    endif()
endif()

find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(MUPDF QUIET IMPORTED_TARGET mupdf)
    pkg_check_modules(TESSERACT QUIET IMPORTED_TARGET tesseract)
    pkg_check_modules(LEPT QUIET IMPORTED_TARGET lept)
    pkg_check_modules(LIBYAML QUIET IMPORTED_TARGET yaml-0.1)
endif()

include(CTest)

add_subdirectory(third_party)

set(SE_PLATFORM_SRC src/platform/platform_common.c)
if(WIN32)
    list(APPEND SE_PLATFORM_SRC src/platform/platform_win32.c)
else()
    list(APPEND SE_PLATFORM_SRC src/platform/platform_posix.c)
endif()

add_library(survey_extract_core STATIC
    src/config.c
    src/log.c
    ${SE_PLATFORM_SRC}
    src/ingest/ingest.c
    src/ingest/image_io.c
    src/ingest/born_digital.c
    src/classify/classify.c
    src/preprocess/preprocess.c
    src/preprocess/photo.c
    src/register/register.c
    src/layout/layout.c
    src/layout/grid_detect.c
    src/layout/layout_b.c
    src/omr/omr.c
    src/interpret/interpret.c
    src/ocr/ocr.c
    src/schema/template_yaml.c
    src/export/export.c
    src/export/export_xlsx.c
    src/review/review.c
    src/pipeline_scan.c
    src/cli.c
)
target_include_directories(survey_extract_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(survey_extract_core PUBLIC se_compiler_flags se_cjson se_stb)
find_package(Threads REQUIRED)
target_link_libraries(survey_extract_core PUBLIC Threads::Threads)
if(NOT MSVC)
    target_link_libraries(survey_extract_core PUBLIC m)
endif()
if(LIBYAML_FOUND)
    target_link_libraries(survey_extract_core PRIVATE PkgConfig::LIBYAML)
    target_compile_definitions(survey_extract_core PRIVATE SE_HAS_LIBYAML=1)
endif()
if(MUPDF_FOUND)
    target_link_libraries(survey_extract_core PRIVATE PkgConfig::MUPDF)
    target_compile_definitions(survey_extract_core PRIVATE SE_HAS_MUPDF=1)
endif()
if(TESSERACT_FOUND)
    target_link_libraries(survey_extract_core PRIVATE PkgConfig::TESSERACT)
    target_compile_definitions(survey_extract_core PRIVATE SE_HAS_TESSERACT=1)
endif()

add_executable(survey-extract src/main.c)
target_link_libraries(survey-extract PRIVATE survey_extract_core)
install(TARGETS survey-extract RUNTIME DESTINATION bin)
install(DIRECTORY templates/ DESTINATION templates)
install(FILES README.md docs/user_guide.md docs/building_windows.md DESTINATION .)

add_subdirectory(eval)

if(SE_BUILD_TESTS)
    add_subdirectory(tests)
endif()

if(SE_BUILD_TOOLS)
    add_subdirectory(tools)
endif()

set(CPACK_GENERATOR "ZIP")
set(CPACK_PACKAGE_NAME "survey-extract")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
include(CPack)
