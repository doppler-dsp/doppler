- **`Ccsds415Receiver`'s 1 dB from the BPSK bound is on data symbols**, in an
    11 or 12 MSa/s capture. The published loss counted the 275 symbols that
    open each 1,000-symbol frame, which carry the code alone and read close to
    the bound. On data symbols it is 0.76 to 0.87 dB, 0.93 dB at most at 99%
    confidence, from 4 to 7 dB Es/N0. The receiver has not changed and takes
    every rate it took before; 10 MSa/s is no longer a certified rate.
    `validate_async_dsss_receiver_ber` counts `--errors` on data symbols and
    prints a `# split` row a kind
    ([#4141](https://github.com/doppler-dsp/doppler/issues/4141)).
