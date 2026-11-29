- **Four more public headers drop an include their object never used.**
    `mpsk_receiver_core.h`, `ratesync_core.h` and `async_dsss_pool_core.h`
    no longer include `ber_core.h`, and `dsss_receiver_core.h` no longer
    includes `snr_core.h`: each was a test's link only, now `test_only`.
    Code that called `dp_ber_*` or `dp_snr_*` through one of them includes
    `doppler/ber/ber_core.h` or `doppler/snr/snr_core.h` itself
    ([#3429](https://github.com/doppler-dsp/doppler/issues/3429)).
