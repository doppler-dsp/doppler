- **`AsyncDsssReceiver`'s telemetry has one axis, the code epoch.**
    `rx.epoch.n` numbers each code period and `rx.epoch.t` says where it ended,
    so records of every stage line up. The refine's despread sums are
    published too (`rx.ref_fine.i`, `.q`, `.fill`), and `rx.car.freq` goes on
    through a coast. `scripts/plot_capture.py --epoch --flags` draws it
    ([guide](docs/guide/dsss-receivers.md)).
    Closes [#4079](https://github.com/doppler-dsp/doppler/issues/4079).
