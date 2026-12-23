# ARM64 Windows by clang-cl: x64-windows-clangcl.cmake for another
# architecture, so everything that file says holds here too. The toolchain
# file names the target, so an x64 clang-cl should build for ARM64 as well.
include("${CMAKE_CURRENT_LIST_DIR}/x64-windows-clangcl.cmake")
set(VCPKG_TARGET_ARCHITECTURE arm64)
