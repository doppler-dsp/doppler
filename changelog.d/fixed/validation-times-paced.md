- **The spot-check timing gate no longer fails a paced check on a fast
    runner** ([#4017](https://github.com/doppler-dsp/doppler/issues/4017)). A
    check that sleeps against real time is marked `PACED` in
    `scripts/.validation-time-budget` and judged on its recorded seconds.
