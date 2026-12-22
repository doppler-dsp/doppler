- **`make` builds for ARM64 on Windows on Arm**: the C library and the Python
    extensions, without emulation. `install-deps -Group dev-arm64` installs
    the ARM64 libraries it links, and `MSVC_ARCH=x64` builds for x64 there.
    CI builds and tests it on every pull request that changes code
    ([#3820](https://github.com/doppler-dsp/doppler/issues/3820)).
