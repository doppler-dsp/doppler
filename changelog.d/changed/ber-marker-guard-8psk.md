- **The BER meter's marker guard is held at 8PSK.** Its noise and phase
    convention were written for any M-PSK order and pinned only for BPSK; a
    placement scan at 8PSK now holds the guard there, and fails if its phase
    difference falls back to the BPSK convention
    ([#3387](https://github.com/doppler-dsp/doppler/issues/3387)).
