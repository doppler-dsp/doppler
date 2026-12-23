- **A native build under GCC 16 on AVX-512 gave the 1-D and 2-D correlators
    different last bits at odd lengths when accumulating**: the row and the
    general frame are now one compiled body each, so every caller runs the
    same instructions
    ([#3782](https://github.com/doppler-dsp/doppler/issues/3782)).
