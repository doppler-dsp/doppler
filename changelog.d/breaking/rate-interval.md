- **`BerInterval` is now `RateInterval`**, in C `dp_ber_interval_t` is
    `dp_rate_interval_t`. It is what every error rate comes back as, a frame's
    as well as a bit's. The fields and the functions that return it are the
    same, and there is no alias
    ([#4236](https://github.com/doppler-dsp/doppler/issues/4236)).
