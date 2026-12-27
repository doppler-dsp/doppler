- **`AsyncDsssReceiver` shows more of what it hears.** New probes: the despread
    signal while tracking (`.despread.i`, `.despread.q`) and whether the sign
    of the bits is known (`.polarity_known`). They cost nothing until
    attached. See
    [the guide](docs/guide/dsss-receivers.md#looking-inside-the-telemetry-and-its-code-epoch)
    ([#4164](https://github.com/doppler-dsp/doppler/issues/4164)).
