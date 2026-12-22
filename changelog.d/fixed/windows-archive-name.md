- **A Windows C archive is named for what was built.** The name came from the
    shell's own architecture, so an ARM64 build on Windows on Arm could be
    called `windows-x86_64`. It now follows `MSVC_ARCH`, and a binary for
    another machine stops `make package-c-tarball`.
    ([#3820](https://github.com/doppler-dsp/doppler/issues/3820))
