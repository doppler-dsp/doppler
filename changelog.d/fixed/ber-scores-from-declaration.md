- **The AsyncDsssReceiver error-rate sweep scores each burst from the
    receiver's polarity declaration.** Its start marker had been placed
    from the lock, so a burst that declared later read the corrected
    stream as a half-cycle slip: 14,516 of 14,600 symbols wrong at 2.2 GHz
    and 7 dB. The marker now sits after the declaration, as in the pull-in
    certification, and the sweep reads 30 of 30 bursts settled with none
    slipped ([#3629](https://github.com/doppler-dsp/doppler/issues/3629)).
