# Chainloaded by triplets/*-windows-clangcl.cmake: name the compiler, then
# defer to vcpkg's own Windows toolchain for every flag (CRT linkage, /Z7,
# charset), so this build differs from a stock x64-windows one in the
# compiler and nothing else.
#
# vcpkg builds ports in a SCRUBBED environment: PATH is rebuilt from the
# system directories plus vcvars, so a clang-cl that resolves in your shell
# is not on it. Hence a search rather than a bare name. In order: an explicit
# LLVMInstallDir (the variable Visual Studio itself honours; the triplet
# passes it through), the standalone LLVM installer's location, then the
# "C++ Clang tools for Windows" component inside Visual Studio, its native
# ARM64 build first on an ARM64 machine.
set(_llvm "x64")
if(CMAKE_HOST_SYSTEM_PROCESSOR STREQUAL "ARM64")
    set(_llvm "ARM64")
endif()
find_program(DOPPLER_CLANG_CL
    NAMES clang-cl
    HINTS
        "$ENV{LLVMInstallDir}/bin"
        "$ENV{ProgramFiles}/LLVM/bin"
        "$ENV{VCINSTALLDIR}Tools/Llvm/${_llvm}/bin"
        "$ENV{VCINSTALLDIR}Tools/Llvm/x64/bin"
    REQUIRED)
set(CMAKE_C_COMPILER "${DOPPLER_CLANG_CL}")
set(CMAKE_CXX_COMPILER "${DOPPLER_CLANG_CL}")

# A clang-cl compiles for its own architecture unless told otherwise, and any
# of those above may be of the other one: an ARM64 machine finds its ARM64
# build first for the x64 triplet too. So both triplets name their target. On
# an x64 machine that is the one clang-cl has by itself.
set(_target "x86_64-pc-windows-msvc")
if(VCPKG_TARGET_ARCHITECTURE STREQUAL "arm64")
    set(_target "arm64-pc-windows-msvc")
endif()
set(CMAKE_C_COMPILER_TARGET "${_target}")
set(CMAKE_CXX_COMPILER_TARGET "${_target}")

# vcpkg passes both as -D, which a try_compile project re-reading this file
# would not see unless they are forwarded.
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES
    _VCPKG_ROOT_DIR VCPKG_TARGET_ARCHITECTURE)
include("${_VCPKG_ROOT_DIR}/scripts/toolchains/windows.cmake")
