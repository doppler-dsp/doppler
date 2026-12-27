- **`Costas` gives the same output however its input is cut into blocks.**
    Built with GCC 16 for x86-64 at the library's own flags (`-O3   -march=x86-64-v2 -ffast-math`), a block that ended inside a symbol moved the
    output by up to 0.0003. The 0.94.0 wheel for x86-64 Linux, clang 23 there,
    and GCC 15 and clang 21 on ARM64 do not show it. The output can differ from
    before in the last bits
    ([#4164](https://github.com/doppler-dsp/doppler/issues/4164)).
