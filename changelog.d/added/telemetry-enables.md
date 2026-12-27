- **Telemetry on the input's sample clock.** In C any object can name an event
    with `dp_tlm_enable()` and place it with `dp_tlm_latch()`, so its records
    say the input sample it was at, whatever the block size. `set_cadence()`
    puts any probes on shared rows, a multiple of `N` samples each, with the
    last, least, greatest or mean value. `write_csv()` writes a capture as a
    table with samples on the left, and `read_capture()` reads a filed one back
    by name. See [the guide](docs/guide/telemetry.md#cadence)
    ([#4164](https://github.com/doppler-dsp/doppler/issues/4164)).
