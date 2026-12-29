- **The async DSSS pool is about twice as fast on Windows x64.** The clang-cl
    build never got `x86-64-v2` (SSE4.2), which the Linux builds have: 38 to 45
    MSa/s on one machine, now 68 to 89
    ([#4211](https://github.com/doppler-dsp/doppler/issues/4211)). The
    resampler's output there moves by at most 7.8e-7 of its peak and is now
    bit for bit that of a clang build on Linux. **A Windows x64 build needs a
    processor with SSE4.2**, as a Linux x86_64 build does.
