- **A pool that has run for a long time holds new signals again.** When an
    `AsyncDsssPool` had a receiver free for many minutes, or an
    `AsyncDsssReceiver` had searched that long, it handed a new signal over a chip
    or more off. After about 14 minutes it began to lose them, and to give one
    signal receiver after receiver. The search now keeps its place however long it
    runs ([#4179](https://github.com/doppler-dsp/doppler/issues/4179)).
