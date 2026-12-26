- **A receiver told a `doppler_rate` follows a carrier that keeps moving.**
    `AsyncDsssReceiver` with `doppler_rate` above 0 and `refine` on has a
    third-order carrier loop; pass `doppler_rate=0` for v0.94.0's. The
    hand-over searches the rate wherever the loop could not start without it
    ([#4130](https://github.com/doppler-dsp/doppler/issues/4130)).
    `AsyncDsssPool` refuses a rate its receivers cannot follow: pre-compensate,
    or run an `AsyncDsssReceiver` for each signal. In C,
    `dp_async_dsss_receiver_carrier_phase_var()` and `..._lock_n_noncoh()`
    take the order last: pass 2
    ([#982](https://github.com/doppler-dsp/doppler/issues/982)).
