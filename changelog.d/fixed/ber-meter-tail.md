- **`BerMeter` no longer calls a good receiver wrong when its output runs past
    the last known symbol.** The EVM and the blind Es/N0 were read over the
    noise there too, and a long enough tail gave `"snr_off"`. They now cover
    the symbols the error rate does, and so do `lo` and `hi`
    ([#4110](https://github.com/doppler-dsp/doppler/issues/4110)).
