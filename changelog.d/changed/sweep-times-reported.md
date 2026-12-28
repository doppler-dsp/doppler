- **A validator's spot check no longer fails CI for the time it took.** The
    seconds in `scripts/.validation-time-budget` are an estimate for a reader:
    `make test-sweep` reports a check that is far from its row, with the row to
    paste. A check with no row, or a malformed one, still fails.
    `SWEEP_STRICT` is gone
    ([#1328](https://github.com/doppler-dsp/doppler/issues/1328)).
