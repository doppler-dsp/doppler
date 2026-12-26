- **`DsssReceiver`, `AsyncDsssReceiver` and `AsyncDsssPool` take BPSK only.**
    `m = 4`, and `m = 8` on `DsssReceiver`, were accepted and did not decode;
    any `m` but 2 is now a `ValueError` that names it. QPSK and 8PSK are not
    supported yet: despread the signal and give the result to `MpskReceiver`,
    which decodes both. States saved from `DsssReceiver` by an earlier version
    are refused; save them again
    ([#4159](https://github.com/doppler-dsp/doppler/issues/4159)).
