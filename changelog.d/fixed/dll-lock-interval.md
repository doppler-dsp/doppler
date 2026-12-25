- **`AsyncDsssReceiver` times its code lock's checks correctly.** It took the
    time between two checks to be shorter than it is, 5.25 ms for 7.33 ms on
    the CCSDS 415.1 link at 2.2 GHz, so on some designs the lock waited for
    one more miss than its budget for false drops asks. At 2,700 symbols a
    second and 4 dB it now drops after 5 misses, not 6: a lost code shows
    after about 43 ms instead of 51, and the false drops expected in 600 s go
    from 4.4e-6 to 2.2e-4, inside their share of 2.5e-4 (computed, not
    counted). The 415.1 receivers do not change: the same threshold, 3 checks
    to declare, 6 to drop. The loops say how often their locks decide:
    `lock_interval` on `Dll`, `CarrierNda` and `RateSync`
    ([#4098](https://github.com/doppler-dsp/doppler/issues/4098)).
