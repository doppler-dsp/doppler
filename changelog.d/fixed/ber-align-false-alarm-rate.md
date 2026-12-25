- **`BerMeter.align()` delivers the false-alarm rate it is asked for, at any
    `lag_span`.** Its threshold took the noise floor as known, when it is
    measured on the other lags: a BPSK search asked for 1e-6 gave 2.7e-4 over
    ±16 lags and 2.2e-6 over the default ±200. A narrow search now needs a
    longer marker: for 99 in 100 BPSK records at 4 dB, 171 symbols at ±16
    and 1443 at ±7
    ([#3568](https://github.com/doppler-dsp/doppler/issues/3568)).
