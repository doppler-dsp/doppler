- **Attaching telemetry no longer changes what an object computes.** A
    watched object could differ in the last bits from an unwatched one,
    because the compiler built its loop twice: measured on `SymbolSync` (ARM64,
    GCC), `MpskReceiver` at `m=4` (ARM64, clang 21) and `Costas` (x86-64,
    GCC 15). One compiled loop now serves both. See
    [the design](docs/design/telemetry.md#instrumenting-an-object)
    ([#4164](https://github.com/doppler-dsp/doppler/issues/4164)).
