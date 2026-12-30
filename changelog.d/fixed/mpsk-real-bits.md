- **`MpskReceiverR.bits()` returns every bit of a short call.** At `m=4` and
    `m=8` a call of a few samples lost bits with no error: fed one sample at
    a time, `m=8` gave a third of them. The output had one place per input
    sample, and a symbol has two or three bits
    ([#4272](https://github.com/doppler-dsp/doppler/issues/4272)).
