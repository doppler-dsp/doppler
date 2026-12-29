- **The C++ 415 project on Windows.** `install-deps.ps1`, then `make run`,
    `make tui`, `make check` and `make plot`, from an ordinary PowerShell on x64
    or ARM64: it brings the Visual Studio Build Tools with clang-cl, the
    release's zip and Python with matplotlib where they are missing, and leaves
    alone what is there. It is the RPM project's program, from the same files
    ([The project](docs/example-projects/windows-consumer/ccsds-415.md),
    [#4245](https://github.com/doppler-dsp/doppler/issues/4245)).
