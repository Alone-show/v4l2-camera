# Cross-compilation toolchain for the cpdevice aarch64 rootfs.
#
# Usage:
#   cmake -S . -B build-aarch64 \
#         -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/cpdevice-aarch64.cmake

set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

set(CPDEVICE_CROSS_ROOT "/home/my/compling/cpdevice-cross" CACHE PATH
    "Root of the cpdevice cross toolchain")
set(CPDEVICE_SYSROOT "${CPDEVICE_CROSS_ROOT}/sysroot" CACHE PATH
    "Target sysroot")

set(CMAKE_C_COMPILER "${CPDEVICE_CROSS_ROOT}/bin/aarch64-none-linux-gnu-gcc")
set(CMAKE_CXX_COMPILER "${CPDEVICE_CROSS_ROOT}/bin/aarch64-none-linux-gnu-g++")
set(CMAKE_SYSROOT "${CPDEVICE_SYSROOT}")

set(CMAKE_FIND_ROOT_PATH "${CPDEVICE_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# Qt is only available as a qmake install in this sysroot.
set(V4L_CAM_QMAKE_HINT "${CPDEVICE_SYSROOT}/usr/lib/qt5/bin/qmake" CACHE FILEPATH
    "qmake used to locate the target Qt")

set(CMAKE_CXX_FLAGS_INIT "-O2")
