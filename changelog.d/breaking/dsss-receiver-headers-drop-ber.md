- **`dsss_receiver_core.h` and `async_dsss_receiver_core.h` no longer
    include `ber_core.h`.** Neither receiver uses the BER library; it was
    only their tests' link. Code that called `dp_ber_*` through one of
    these headers alone now includes `doppler/ber/ber_core.h` itself
    (`async_dsss_pool_core.h` still carries it)
    ([#3396](https://github.com/doppler-dsp/doppler/issues/3396)).
