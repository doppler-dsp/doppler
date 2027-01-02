- **The CCSDS 415 C++ project shows its screen with the library's console.**
    `make tui` is now `ccsds415 --console`, and FTXUI and the second program
    `ccsds415-tui` are gone. A run writes its telemetry only with `--telemetry`,
    which `make plot` gives by itself, and `--continuous` runs until you stop it
    ([#4303](https://github.com/doppler-dsp/doppler/issues/4303)).
