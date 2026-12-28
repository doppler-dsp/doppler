- **`dp_correlator_sidelobe_ratio()` is right on the row at the wrap of the
    Doppler axis.** A signal reported there can be at either end of the axis,
    and the ratio took it to be past one end. On a deep search several tiles
    wide it read far too high: 0.27 over a ratio of 0.07 in the new test. On a
    search one tile wide it was at most 0.01 off
    ([#3359](https://github.com/doppler-dsp/doppler/issues/3359)).
