- **The BER meter's marker guard is held at 8PSK, its noise and its phase
    convention both.** Each was written for any M-PSK order and pinned only
    for BPSK. Now a placement scan holds the phase difference at 8PSK, and a
    runner-up stretch holds the per-complex-symbol noise term there; each
    fails if its convention falls back to BPSK's
    ([#3387](https://github.com/doppler-dsp/doppler/issues/3387)).
