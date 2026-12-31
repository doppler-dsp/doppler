- **One handler for Ctrl+C and the other stop signals.** Every C and Python
    example, `doppler-fir` and the CCSDS 415 terminal display use doppler's own,
    and a `SIGTERM` ends `doppler-fir` at once. New: `ctrl_c_demo`, nine jobs at
    full speed to press Ctrl+C on ([guide](docs/guide/interrupt.md#try-it)).
