- **`CarrierNda` can be held through a dropout.** Mark it with `hold_here()`
    while it is on its signal, and `set_coast(True)` returns to that frequency
    and keeps the present phase until `set_coast(False)`, in Python and in C. `AsyncDsssReceiver` already does this itself
    ([guide](docs/guide/tracking-loops.md),
    [#4098](https://github.com/doppler-dsp/doppler/issues/4098)).
