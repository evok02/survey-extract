#!/usr/bin/sh

PKG_CONFIG_LIBDIR=/usr/x86_64-w64-mingw32/lib/pkgconfig \
    cmake -S . -B /tmp/win64_build \
    -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/mingw64.cmake \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_FLAGS="-U__STRICT_ANSI__ -D__USE_MINGW_ANSI_STDIO=1"

cmake --build /tmp/win64_build -j4



