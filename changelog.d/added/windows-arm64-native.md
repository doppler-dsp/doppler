- **A native ARM64 build on Windows on Arm.** `MSVC_ARCH=arm64` on `make`
    builds and tests the C library and the Python extensions without
    emulation, and `install-deps -Group dev-arm64` installs the ARM64
    libraries it links. CI builds and tests it on every pull request that
    changes code; nothing is published for it yet
    ([#3820](https://github.com/doppler-dsp/doppler/issues/3820)).
