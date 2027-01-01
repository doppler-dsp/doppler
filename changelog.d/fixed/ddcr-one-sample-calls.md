- **`Ddcr` and `MatchedDdcr` give every output when fed one sample at a
    time.** At many rates, 0.00904 for one, a sample can owe two outputs, and
    `execute()` had room for one: 46 of 54 came out of 6,000 samples
    ([#4283](https://github.com/doppler-dsp/doppler/issues/4283)).
