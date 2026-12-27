- **Attaching telemetry no longer changes what an object computes.** On
    ARM64 a watched `SymbolSync` could differ in the last bits from an
    unwatched one, because the compiler built its loop twice. One compiled
    loop now serves both. See
    [the design](docs/design/telemetry.md#instrumenting-an-object)
    ([#4164](https://github.com/doppler-dsp/doppler/issues/4164)).
