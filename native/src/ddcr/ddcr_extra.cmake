# Hand-owned (jm includes this file and never writes it, gh-1351).
#
# ddcr_core.c is compiled with -ffp-contract=off, for the reason
# ddc_extra.cmake gives: a fused complex multiply rounds the carrier mix
# differently in a vectorized loop, in the samples left over after it and in
# the one-sample push form. On AArch64 a Ddcr's output then depended on how
# the input was cut, in the last bit (doppler#1896).
dp_gnu_compile_options(ddcr_core PRIVATE -ffp-contract=off)
if(CMAKE_C_COMPILER_ID MATCHES "Clang")
  dp_gnu_compile_options(ddcr_core PRIVATE -Wno-overriding-option)
endif()
