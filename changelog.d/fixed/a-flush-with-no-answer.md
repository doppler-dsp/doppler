- **A `flush()` that gets no answer changes nothing for the next one.** What was
    sent before it still counts as not confirmed, and a later `flush()` or
    `close()` says so if a break has lost it. Where nothing was sent, neither
    reports a loss
    ([#4324](https://github.com/doppler-dsp/doppler/issues/4324)).
