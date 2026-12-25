- **The payload-BER trial detects each frame's lag, or refuses the frame.**
    `validate_payload_ber_trial` took the best of 40,000 lags at lock and the
    best of nine a frame, which gives an answer whether it is right or not.
    It now detects the lag through `dp_ber_test.h`; a frame it refuses is
    counted as `unaligned`, 9 of 2,862 over 600 trials
    ([#3978](https://github.com/doppler-dsp/doppler/issues/3978)).
