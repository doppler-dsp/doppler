- **A telemetry probe that is a state or a flag has a record when it changes**,
    and not at every event: `.state`, every `.locked`, `.coast` and the like, at
    any `decim` and cadence. What you have to do: to draw a flag over its metric,
    read with `at="rx.lock"`, which gives every probe one value for each record
    of that one; to draw it alone, draw steps. `write_csv()` fills it in by
    itself. `set_decim("rx.sym.locked", 1)` brings every event back. See
    [States](https://doppler-dsp.github.io/doppler/latest/guide/telemetry/#states)
    ([#4309](https://github.com/doppler-dsp/doppler/issues/4309)).
