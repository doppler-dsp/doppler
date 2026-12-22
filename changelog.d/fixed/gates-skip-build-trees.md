- **`make lint` no longer judges a build tree another target left behind**: the
    CMake-policy, bare-libm, GNU-flags and Markdown-table checks skip every
    `build-*` directory, where they knew only `build`
    ([#3924](https://github.com/doppler-dsp/doppler/issues/3924)).
