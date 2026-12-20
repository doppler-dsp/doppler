- **`execute_many` is faster down the columns of a grid** at the lengths
    pffft takes: 8 to 14% in CF32 and 2 to 7% in CF64 on grids from
    16 x 16 to 64 x 32, with the same output bytes
    ([#3788](https://github.com/doppler-dsp/doppler/issues/3788)).
