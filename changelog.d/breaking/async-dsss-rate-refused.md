- **A `doppler_rate` the carrier loop cannot hold is refused.** Without a
    refine, and in an `AsyncDsssPool`, that loop is second order: at the
    415.1-B-1 floor it holds 67 Hz/s at 2.2 GHz and 62 at 2.8 GHz, and half that
    with no refine to start it. v0.94.0
    built steeper designs, which could lose their lock. Turn `refine` on,
    pre-compensate the signals, or run an `AsyncDsssReceiver` for each in the
    pool's place. The error gives the most the design can hold,
    and in C so does `dp_async_dsss_receiver_max_doppler_rate()`
    ([#982](https://github.com/doppler-dsp/doppler/issues/982)).
