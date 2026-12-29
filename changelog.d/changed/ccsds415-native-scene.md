- **The C++ 415.1-B-1 example makes its signal the way `wfmgen` does.** One
    composed scene and one rate converter replace the chain it joined by hand,
    `make check` measures the scene's Es/N0 in five seconds, and the error rate
    comes from one call to the meter. Two of its checks no longer fail a good
    receiver now and then: a CRC verdict is held to the fields the CRC covers,
    and every frame has to be read only from Es/N0 10 dB up
    ([#4212](https://github.com/doppler-dsp/doppler/issues/4212)).
