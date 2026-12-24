- **The worker pool's check no longer fails when the machine's clock moves.**
    `validate_dp_parallel_rod --check` flags a cell whose work did not hold,
    where it failed the run. That a wrong fit is redone and that a timed cell
    did its work are now checked by themselves
    ([#4027](https://github.com/doppler-dsp/doppler/issues/4027)).
