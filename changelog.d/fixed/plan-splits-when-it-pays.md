- **Preparing a waveform `Plan` no longer gets slower by using threads.**
    Clean sources and background sources were handed to other threads from
    4096 samples, where the hand-off costs more than the work: two QPSK
    sources of that length took 35 us split and 17 us on one thread.
    Sources are now split from 131072 samples and a background from
    1048576, and a render through a Doppler channel is always split. Every
    sample is unchanged.
