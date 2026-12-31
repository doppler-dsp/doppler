- **The C++ 415 example is short enough to copy from, and runs on Windows
    too.** Its README goes from an empty folder to a plot in one block, and
    `./install-deps.sh` gets what is missing. `run.cpp` holds the receiver, its
    telemetry and its frames; `make run` prints one table, `make tui` draws the
    signal live ([on Linux](docs/example-projects/rpm-consumer/ccsds-415.md),
    [on Windows](docs/example-projects/windows-consumer/ccsds-415.md),
    [#4212](https://github.com/doppler-dsp/doppler/issues/4212),
    [#4245](https://github.com/doppler-dsp/doppler/issues/4245)).
