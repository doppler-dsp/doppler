- **Telemetry in seconds.** `read_dict()` and `read_capture()` take
    `seconds=True` and give each record's time beside its value, and
    `write_csv()` adds a `seconds` column. The rate is the capture's clock's, or
    `fs`. The record keeps its whole input sample, so nothing is lost. See
    [the guide](docs/guide/telemetry.md#seconds)
    ([#4164](https://github.com/doppler-dsp/doppler/issues/4164)).
