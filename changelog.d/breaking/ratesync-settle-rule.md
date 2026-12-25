- **`dp_async_dsss_receiver_settle_rule()` is `dp_ratesync_settle_rule()`.**
    Same arguments, same answer: it is the timing loop's rule, so it lives
    with that loop, and any owner of one can ask it when its rate has settled
    (`dp_ratesync_loop_configure_settle()`, `dp_ratesync_loop_settle()`).
    State blobs of `RateSync`, `MpskReceiver` and the async DSSS receivers
    have a new version, so one saved before is refused, and so is one of an
    `AsyncDsssPool`, which holds its receivers' blobs. Python is otherwise
    unchanged
    ([#4098](https://github.com/doppler-dsp/doppler/issues/4098)).
