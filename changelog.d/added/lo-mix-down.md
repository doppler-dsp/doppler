- **`LO.mix_down(x, ctrl)` brings a block to zero frequency**
    (`dp_lo_mix_down()` in C): the block times the oscillator's conjugate, at
    one frequency control, phase kept from call to call. The async DSSS
    receiver wipes its carrier with it, so tracking takes less time a sample.
    See [Shift without decimating](docs/guide/down-conversion.md#shift-without-decimating)
    ([#3971](https://github.com/doppler-dsp/doppler/issues/3971)).
