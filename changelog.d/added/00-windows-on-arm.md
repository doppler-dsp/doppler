- **doppler is native on Windows on Arm**, with no emulation
    ([#3820](https://github.com/doppler-dsp/doppler/issues/3820)):

    - `pip install doppler-dsp`, for Python 3.11 to 3.14.
    - The C library, as `doppler-<version>-windows-arm64.zip`
        ([Windows](docs/install/c.md#windows)).
    - A vcpkg triplet, `arm64-windows-clangcl`, in `packaging/vcpkg/`.
    - `make` now builds for ARM64 there, where v0.91.1 built for x64. Run
        `make clean` first to remove an old `build/`, and
        `jrx install-deps -Group dev-arm64` for the ARM64 libraries.
        `MSVC_ARCH=x64` on each command still builds for x64.
