- **The receiver harness confirms a frame's sync word where the frame is due.**
    It used to search 25 lags with the record's detector, whose gate did not
    deliver its stated rate, and reported that a Barker-13 word misses 0.836 of
    frames. Tested at its known place and polarity, with the errors allowed
    taken from `dp_syncword.h`, it misses 0.0091 (0.0033 to 0.0223), against
    0.0148 computed from the bit error rate
    ([#3568](https://github.com/doppler-dsp/doppler/issues/3568)).
