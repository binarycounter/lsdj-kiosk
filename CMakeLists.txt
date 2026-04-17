cmake_minimum_required(VERSION 3.16)
project(lsdj-kiosk LANGUAGES CXX C)

# Platform feature guards (applied below, after target definition)
option(ANBERNIC "Enable Anbernic-specific features (LED control, CPU governor)" OFF)

# Validate cross-compilation setup
if(CMAKE_CROSSCOMPILING)
    message(STATUS "Cross-compiling for ${CMAKE_SYSTEM_PROCESSOR}")
    
    # Check for cross-compiler
    if(CMAKE_C_COMPILER)
        execute_process(COMMAND ${CMAKE_C_COMPILER} --version RESULT_VARIABLE CC_RESULT)
        if(NOT CC_RESULT EQUAL 0)
            message(WARNING "Cross-compiler ${CMAKE_C_COMPILER} not found or not working. Install with: sudo apt-get install gcc-aarch64-linux-gnu g++-aarch64-linux-gnu")
        endif()
    endif()
    
    # Check for cross-pkg-config
    if(CMAKE_PKG_CONFIG_EXECUTABLE)
        execute_process(COMMAND ${CMAKE_PKG_CONFIG_EXECUTABLE} --version RESULT_VARIABLE PKG_RESULT)
        if(NOT PKG_RESULT EQUAL 0)
            message(WARNING "Cross-pkg-config ${CMAKE_PKG_CONFIG_EXECUTABLE} not found. Install with: sudo apt-get install pkg-config-aarch64-linux-gnu")
        endif()
    endif()
endif()

include(ExternalProject)
include(ProcessorCount)
ProcessorCount(CPU_COUNT)
if(CPU_COUNT EQUAL 0)
    set(CPU_COUNT 1)
endif()

# Determine host compiler (for build tools like rgbds)
if(CMAKE_CROSSCOMPILING)
    set(HOST_CC gcc)
    set(HOST_CXX g++)
else()
    set(HOST_CC ${CMAKE_C_COMPILER})
    set(HOST_CXX ${CMAKE_CXX_COMPILER})
endif()

# Build rgbds first (required for SameBoy boot ROMs)
# Note: rgbds is a build tool that runs on the HOST, not the target
ExternalProject_Add(
    rgbds
    SOURCE_DIR ${PROJECT_SOURCE_DIR}/extern/rgbds
    PREFIX ${PROJECT_BINARY_DIR}/rgbds
    CONFIGURE_COMMAND ""
    BUILD_COMMAND ${CMAKE_COMMAND} -E env CC=${HOST_CC} CXX=${HOST_CXX} make -C ${PROJECT_SOURCE_DIR}/extern/rgbds -j${CPU_COUNT}
    INSTALL_COMMAND ${CMAKE_COMMAND} -E env CC=${HOST_CC} CXX=${HOST_CXX} make -C ${PROJECT_SOURCE_DIR}/extern/rgbds install PREFIX=${PROJECT_BINARY_DIR}/rgbds
    BUILD_IN_SOURCE 0
)

# Architecture-specific flags for SameBoy (applied when cross-compiling for aarch64).
# References AARCH64_ARCH_FLAGS from the toolchain file — that's the single source of truth.
if(CMAKE_CROSSCOMPILING)
    set(SAMEBOY_ARCH_FLAGS "${AARCH64_ARCH_FLAGS}")
endif()

# Build SameBoy libretro core
# SameBoy requires native tools (pb12) to build boot ROMs, so we need a two-step process:
# 1. Build native tools and boot ROMs with host compiler
# 2. Build libretro core with cross-compiler and optimization flags
ExternalProject_Add(
    sameboy
    SOURCE_DIR ${PROJECT_SOURCE_DIR}/extern/SameBoy
    PREFIX ${PROJECT_BINARY_DIR}/sameboy
    CONFIGURE_COMMAND ""
    # Build bootroms with host compiler, then libretro with cross-compiler and optimization flags
    # Set CONF=release to avoid -g flag from debug mode
    BUILD_COMMAND
        ${CMAKE_COMMAND} -E env PATH=${PROJECT_BINARY_DIR}/rgbds/bin:$ENV{PATH}
            CC=gcc CXX=g++ CONF=release
            make -C ${PROJECT_SOURCE_DIR}/extern/SameBoy bootroms -j${CPU_COUNT}
        # Clean architecture-specific .o files to prevent cross-contamination between
        # native and cross-compile builds (SameBoy hardcodes OBJ := build/obj in its Makefile).
        # Boot ROM .bin files are architecture-independent and are preserved.
        && ${CMAKE_COMMAND} -E remove_directory ${PROJECT_SOURCE_DIR}/extern/SameBoy/build/obj
        && ${CMAKE_COMMAND} -E env PATH=${PROJECT_BINARY_DIR}/rgbds/bin:$ENV{PATH}
            "CFLAGS=-Werror -Wall -Wno-unknown-warning -Wno-unknown-warning-option -Wno-missing-braces -Wno-nonnull -Wno-unused-result -Wno-multichar -Wno-int-in-bool-context -Wno-format-truncation -Wno-nullability-completeness -flto -ffast-math ${SAMEBOY_ARCH_FLAGS} -finline-functions"
            "LDFLAGS=-flto"
            make -C ${PROJECT_SOURCE_DIR}/extern/SameBoy/libretro
                CC=${CMAKE_C_COMPILER}
                BOOTROMS_DIR=${PROJECT_SOURCE_DIR}/extern/SameBoy/build/bin/BootROMs
                BIN=${PROJECT_SOURCE_DIR}/extern/SameBoy/build/bin
                -j${CPU_COUNT}
    INSTALL_COMMAND ${CMAKE_COMMAND} -E copy ${PROJECT_SOURCE_DIR}/extern/SameBoy/build/bin/sameboy_libretro.so ${PROJECT_BINARY_DIR}/
    BUILD_IN_SOURCE 0
    DEPENDS rgbds
)

find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
pkg_check_modules(SDL2_TTF REQUIRED IMPORTED_TARGET SDL2_ttf)
pkg_check_modules(SDL2_IMAGE REQUIRED IMPORTED_TARGET SDL2_image)

add_executable(lsdj-kiosk
    src/main.cpp
    src/KioskContext.cpp
    src/Screens.cpp
    src/LibretroCore.cpp
    src/SDLRenderer.cpp
    src/SDLAudio.cpp
    src/AudioResampler.cpp
    src/SessionBackup.cpp
    src/UserDatabase.cpp
)

target_compile_features(lsdj-kiosk PRIVATE cxx_std_17)
set_target_properties(lsdj-kiosk PROPERTIES
    CXX_EXTENSIONS OFF
)

target_include_directories(lsdj-kiosk PRIVATE
    ${PROJECT_SOURCE_DIR}/extern
    ${PROJECT_SOURCE_DIR}/extern/json/include
)

set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(extern/miniz)

target_link_libraries(lsdj-kiosk
    PRIVATE
        PkgConfig::SDL2
        PkgConfig::SDL2_TTF
        PkgConfig::SDL2_IMAGE
        miniz
        dl
        pthread
)

if(UNIX AND NOT APPLE)
    target_link_libraries(lsdj-kiosk PRIVATE rt)
endif()

add_dependencies(lsdj-kiosk sameboy)

if(ANBERNIC)
    target_compile_definitions(lsdj-kiosk PRIVATE ANBERNIC)
endif()

# Copy assets folder to build directory
add_custom_command(TARGET lsdj-kiosk POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${PROJECT_SOURCE_DIR}/assets
        $<TARGET_FILE_DIR:lsdj-kiosk>/assets
)

add_subdirectory(tools)