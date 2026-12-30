- **The C++ 415 example is short enough to copy from.** It shows the receiver,
    its frames and its telemetry in about 190 lines, where it had 1,070, and
    leaves the signal, the frames and the noise to doppler. A run fails only
    when the receiver never locks, no frame passes its CRC, or the capture
    lost a record. The error rate, `make check`, `--verbose`, `--errors`,
    `--chunk`, `--drop-symbol` and `--repeat-symbol` are gone from it: the
    library's own tests hold what they showed
    ([The project](docs/example-projects/rpm-consumer/ccsds-415.md),
    [#4212](https://github.com/doppler-dsp/doppler/issues/4212)).
