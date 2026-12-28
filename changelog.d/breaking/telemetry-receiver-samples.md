- **`AsyncDsssReceiver`'s telemetry is on the input sample of each event**, also
    in a pool. `.epoch.t` and `.sym.t` are gone: read the sample of the
    `.epoch.n` and the `.sym.lock` records. `.phase.car` and `.phase.code` are
    on their record's sample, not the call's first, and only while tracking.
    `.state` and the status beside it come once a code period and at each change
    of state, not once a call. A search's records come up to a push or two later
    in the stream. See
    [the guide](docs/guide/telemetry.md#instrumented-objects)
    ([#4164](https://github.com/doppler-dsp/doppler/issues/4164)).
