# AArch64 Cross-Compilation Guide

This project supports cross-compilation for AArch64 (ARM64) Linux targets.

## Prerequisites

Install the required cross-compilation tools:

```bash
# Cross-compiler
sudo apt-get install gcc-aarch64-linux-gnu g++-aarch64-linux-gnu

# Cross-pkg-config
sudo apt-get install pkg-config-aarch64-linux-gnu

# AArch64 libraries (multiarch)
sudo dpkg --add-architecture arm64
sudo apt-get update
sudo apt-get install libsdl2-dev:arm64 libsdl2-ttf-dev:arm64 libsdl2-image-dev:arm64
```

## Building for AArch64

```bash
cmake -B build-aarch64 \
    -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64-linux-gnu-toolchain.cmake \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INTERPROCEDURAL_OPTIMIZATION=ON \
    -DANBERNIC=ON

cmake --build build-aarch64 -j$(nproc)
```

**Reminder:** Pass `-DANBERNIC=ON` to enable LED control and CPU governor features for handheld targets. Omit for desktop builds.

Output will be in `build-aarch64/`.

## Using a Custom Sysroot

If your aarch64 libraries are in a custom sysroot:

```bash
cmake -B build-aarch64 \
    -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64-linux-gnu-toolchain.cmake \
    -DAARCH64_SYSROOT=/path/to/sysroot \
    -DCMAKE_BUILD_TYPE=Release
```

Or set the environment variable:

```bash
export AARCH64_SYSROOT=/path/to/sysroot
cmake -B build-aarch64 -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64-linux-gnu-toolchain.cmake
```

