- **`AsyncDsssReceiver` no longer tracks a detection nothing confirmed.**
    When neither of the refine's estimators finds a signal, the receiver
    goes back to searching (idle, in a pool) and counts it in
    `refused_hits`. It used to track it, until its release rule freed it or
    for good with none set, and missed a user on the air meanwhile.
    If you call `seed()` yourself, expect the state to return to searching.
    ([#3791](https://github.com/doppler-dsp/doppler/issues/3791))
