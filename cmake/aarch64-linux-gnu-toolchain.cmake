# AArch64 Cross-Compilation Toolchain File
# Usage: cmake -B build-aarch64 -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64-linux-gnu-toolchain.cmake

set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

# Cross-compilers
set(CMAKE_C_COMPILER aarch64-linux-gnu-gcc)
set(CMAKE_CXX_COMPILER aarch64-linux-gnu-g++)

# Cross-compilation pkg-config
set(CMAKE_PKG_CONFIG_EXECUTABLE aarch64-linux-gnu-pkg-config)

# Set sysroot if provided via environment or command line
if(DEFINED ENV{AARCH64_SYSROOT})
    set(CMAKE_SYSROOT $ENV{AARCH64_SYSROOT})
endif()

if(DEFINED AARCH64_SYSROOT)
    set(CMAKE_SYSROOT ${AARCH64_SYSROOT})
endif()

# Search settings for cross-compilation
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# Architecture optimization flags. CMakeLists.txt references AARCH64_ARCH_FLAGS for
# the SameBoy raw make build, so this variable is the single source of truth.
set(AARCH64_ARCH_FLAGS "-mcpu=cortex-a53 -mtune=cortex-a53" CACHE STRING "AArch64 arch flags (used by SameBoy raw make build too)")
set(CMAKE_CXX_FLAGS_INIT "${AARCH64_ARCH_FLAGS}")
set(CMAKE_C_FLAGS_INIT "${AARCH64_ARCH_FLAGS}")

# Release optimization flags (applied when CMAKE_BUILD_TYPE=Release)
set(CMAKE_CXX_FLAGS_RELEASE_INIT "-O3 -flto -ffast-math -finline-functions -fno-semantic-interposition")
set(CMAKE_C_FLAGS_RELEASE_INIT "-O3 -flto -ffast-math -finline-functions -fno-semantic-interposition")
set(CMAKE_EXE_LINKER_FLAGS_RELEASE_INIT "-flto -Wl,--gc-sections")
set(CMAKE_SHARED_LINKER_FLAGS_RELEASE_INIT "-flto -Wl,--gc-sections")
