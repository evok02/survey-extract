cmake_minimum_required(VERSION 3.20)
project(survey_extract VERSION 0.1.0 LANGUAGES C)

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

set(CPACK_GENERATOR "ZIP")
set(CPACK_PACKAGE_NAME "survey-extract")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
include(CPack)
