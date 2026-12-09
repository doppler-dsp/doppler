- **wfmgen's `ofdm` source renders LTE and NR downlinks: `--standard lte`
    or `nr`** (NR at 15 kHz with the normal prefix; the payload uncoded).
    Each data frame is one 10 ms `Downlink` radio frame, back to back as
    one carrier, its window's tail added onto the next. The standard
    picks the resource blocks from `--bandwidth` and `--fs` defaults to its
    `n_fft` times 15 kHz; `--constellation` gains `qam256`, beside
    `--cell-id` and `--control-symbols`. The 802.11 fields are refused with
    a standard ([guide](docs/guide/wfmgen/waveforms.md#cellular),
    [#3590](https://github.com/doppler-dsp/doppler/issues/3590)).
