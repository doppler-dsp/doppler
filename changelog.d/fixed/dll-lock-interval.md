- **`AsyncDsssReceiver` times its code lock's checks correctly.** It took them
    to come more often than they do, 5.25 ms apart for 7.33 at 2.2 GHz. The
    CCSDS 415.1 receivers do not change: the same threshold, 3 checks to
    declare, 6 to drop. At 2,700 symbols a second and 4 dB a lost code shows
    after 5 misses, not 6, about 43 ms for 51, and the false drops expected in
    600 s go from 4.4e-6 to 2.2e-4, inside their share of 2.5e-4 (computed, not
    counted). `lock_interval` on `Dll`, `CarrierNda` and `RateSync` says how
    often a lock decides
    ([#4098](https://github.com/doppler-dsp/doppler/issues/4098)).
