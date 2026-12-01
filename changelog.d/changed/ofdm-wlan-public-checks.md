- **`ofdm` and `wlan` have new checks against published sources, and `Ofdm`'s
    documentation gives the right subcarrier range at odd lengths.** `ofdm`'s
    tests add layouts from EN 300 744 and TS 101 475. `wlan`'s report adds
    measured spectra against ITU and ETSI masks, training-field flatness and
    the generator's share of the constellation error. It says what each
    covers, and none certifies a match with any standard. The library's
    output is unchanged. `add_fixed`'s error message still gives the wrong
    range ([#3533](https://github.com/doppler-dsp/doppler/issues/3533)).
