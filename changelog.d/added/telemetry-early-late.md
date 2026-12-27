- **`Dll`, `Despreader` and `AsyncDsssReceiver` report the correlation beside
    the prompt**, `.early` and `.late` under the code loop's prefix, once a code
    period. Both read 0.54 on a clean 415.1-B-1 signal at lock; an echo within a chip
    raises them. See
    [the guide](docs/guide/telemetry.md#instrumented-objects)
    ([#4164](https://github.com/doppler-dsp/doppler/issues/4164)).
