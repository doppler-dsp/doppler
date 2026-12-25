- **The payload-BER trial detects each frame's lag, or refuses the frame.**
    `validate_payload_ber_trial` took the best of 40,000 lags at lock and the
    best of nine a frame, which gives an answer whether it is right or not.
    It now detects the lag through `dp_ber_test.h`. A frame with no lag of
    its own or its neighbors' is read where the finder places it, and one
    the finder cannot place either is lost
    ([#3978](https://github.com/doppler-dsp/doppler/issues/3978)).
