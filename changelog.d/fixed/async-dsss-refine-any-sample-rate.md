- **`AsyncDsssReceiver` and `AsyncDsssPool` take a new signal at any sample
    rate without stalling**
    ([#3785](https://github.com/doppler-dsp/doppler/issues/3785)). At 10
    MSa/s over 3.2 Mcps one push took seconds, and at 9.5 create ran out of
    memory. The refine now cuts a code period into 10 parts at every rate
    (`refine_max_error_db` 0.5). 11 MSa/s is unchanged, bit for bit; at 2
    samples a chip the refine is 0.14 s shorter and its Doppler error 0.12
    Hz rms, from 0.07 (the carrier loop pulls in from 15.6 Hz).
