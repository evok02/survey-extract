# Building and Running SurveyExtract on Windows

SurveyExtract compiles to a standalone portable Windows x64 executable with no
Python runtime or system-wide installation required.

## Option 1: MSVC + vcpkg (Recommended)

```powershell
# Install dependencies from vcpkg.json (use x64-windows-static for a single .exe)
cmake -B build -G "Visual Studio 17 2022" -A x64 `
  -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake"
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

## Option 2: MSYS2 UCRT64 (MinGW-w64)

```sh
pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake \
          mingw-w64-ucrt-x86_64-libyaml mingw-w64-ucrt-x86_64-tesseract-ocr \
          mingw-w64-ucrt-x86_64-leptonica mingw-w64-ucrt-x86_64-mupdf
cmake -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

## Option 3: Cross-Compiling from Linux

```sh
cmake -B build-win64 -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw64.cmake \
      -DCMAKE_BUILD_TYPE=Release
cmake --build build-win64
```

## Portable Offline Bundle Layout

Run `cpack --config build/CPackConfig.cmake` and place offline Tesseract language files
beside the executable:

```text
survey-extract-win64/
├── survey-extract.exe
├── tessdata/
│   ├── deu.traineddata
│   └── eng.traineddata
└── templates/
    └── health_survey_v1.yml
```

UTF-8 file paths (including German umlauts) are handled transparently via Win32 wide APIs.
