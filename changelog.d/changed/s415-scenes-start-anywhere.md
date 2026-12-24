- The `AsyncDsssReceiver` and `AsyncDsssPool` validators draw where in a
    symbol their 415.1-B-1 signal starts. Each opened on a symbol edge, so no
    data transition fell in the middle of the refine's first code period,
    where a good hit is refused
    ([#4044](https://github.com/doppler-dsp/doppler/issues/4044)). The library
    is unchanged
    ([#4047](https://github.com/doppler-dsp/doppler/issues/4047)).
